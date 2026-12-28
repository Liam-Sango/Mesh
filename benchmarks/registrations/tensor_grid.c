#include <mesh/formats/discrete.h>
#include <mesh/formats/tensor.h>
#include "harness/timing.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { AXES = 11, RANK = 4, POINTS = 1 << AXES, COEFFICIENTS = AXES * 2 * RANK * RANK };
typedef enum { EVAL, SUM, SUM_FIXED, CONTRACT, EXPECT, UNIT_EXPECT, NORMALIZE, FIX, ADD, MUL, PULLBACK, CONVERT } Job;
typedef struct {
    uint64_t axes[AXES], arities[AXES], ranks[AXES + 1];
    int64_t coef[COEFFICIENTS];
    size_t dimensions, rank, size;
    bool tt;
} Function;
typedef struct {
    Function function[2];
    size_t dimensions, points, query, fixed_mask, fixed_value, controls;
    uint64_t control[2], masks[4];
    uint64_t known_mass;
    Job job;
} Grid;
typedef struct {
    uint64_t value[POINTS], divisor;
    size_t size;
} Result;

static char pin[80];
static const char *scale;

static void require(bool pass, const char *message)
{
    if (!pass) {
        fprintf(stderr, "%s %s: %s\n", pin, scale, message);
        exit(EXIT_FAILURE);
    }
}
static void check(MeshContext *ctx, MeshApiStatus status)
{
    if (status != MESH_OK) {
        const MeshDiagnostic diagnostic = mesh_context_diagnostic(ctx);
        fprintf(stderr, "%s %s: Mesh status %d (%s)\n", pin, scale, status,
                diagnostic.message ? diagnostic.message : "");
        exit(EXIT_FAILURE);
    }
}
static void fixture(Function *function, bool tt, size_t dimensions, size_t rank, size_t side)
{
    function->tt = tt;
    function->dimensions = dimensions;
    function->rank = rank;
    for (size_t axis = 0; axis < dimensions; ++axis) {
        function->axes[axis] = 5 + 3 * axis;
        function->arities[axis] = 2;
        function->ranks[axis] = axis ? rank : 1;
    }
    function->ranks[dimensions] = 1;
    if (tt) {
        for (size_t axis = 0; axis < dimensions; ++axis)
            for (size_t left = 0; left < function->ranks[axis]; ++left)
                for (size_t x = 0; x < 2; ++x)
                    for (size_t right = 0; right < function->ranks[axis + 1]; ++right) {
                        const bool diagonal = right == (left + x + side) % function->ranks[axis + 1];
                        const bool linked = (axis + x + left + 2 * right + side) % 4 != 0;
                        function->coef[function->size++] = diagonal ? 2 : linked;
                    }
    } else {
        for (size_t term = 0; term < rank; ++term)
            for (size_t axis = 0; axis < dimensions; ++axis)
                for (size_t x = 0; x < 2; ++x)
                    function->coef[function->size++] = 1 + ((7 * term + axis + x + side) % 3 == 0);
    }
}

static MeshValue *import_function(MeshContext *ctx, const Function *function)
{
    MeshValue *value = NULL;
    if (function->tt) {
        const MeshTtI64Input desc = {function->axes, function->arities, function->ranks,
            function->dimensions, function->coef, function->size};
        check(ctx, mesh_value_import(ctx, "function.tt@1", &desc, sizeof desc, &value));
    } else {
        const MeshCpI64Input desc = {function->axes, function->arities, function->dimensions,
            function->rank, function->coef, function->size};
        check(ctx, mesh_value_import(ctx, "function.cp@1", &desc, sizeof desc, &value));
    }
    return value;
}

/* Grid points are row-major, with the final labelled axis varying fastest.
 * Each point is evaluated from the input coefficients before any reduction. */
static uint64_t grid_point(const Function *function, size_t coordinates)
{
    const size_t n = function->dimensions;
    if (!function->tt) {
        uint64_t sum = 0;
        for (size_t term = 0; term < function->rank; ++term) {
            uint64_t product = 1;
            for (size_t axis = 0; axis < n; ++axis) {
                const size_t x = (coordinates >> (n - 1 - axis)) & 1;
                product *= function->coef[2 * (term * n + axis) + x];
            }
            sum += product;
        }
        return sum;
    }
    uint64_t left[RANK] = {1}, right[RANK];
    size_t offset = 0;
    for (size_t axis = 0; axis < n; ++axis) {
        const size_t x = (coordinates >> (n - 1 - axis)) & 1;
        const size_t from = function->ranks[axis], to = function->ranks[axis + 1];
        for (size_t j = 0; j < to; ++j) {
            right[j] = 0;
            for (size_t i = 0; i < from; ++i)
                right[j] += left[i] * function->coef[offset + (2 * i + x) * to + j];
        }
        memcpy(left, right, to * sizeof *right);
        offset += 2 * from * to;
    }
    return left[0];
}

static size_t reverse_bits(size_t bits, size_t n)
{
    size_t result = 0;
    for (size_t i = 0; i < n; ++i) {
        result = (result << 1) | (bits & 1);
        bits >>= 1;
    }
    return result;
}
static size_t pulled_point(const Grid *grid, size_t point)
{
    const size_t bits = reverse_bits(point, grid->dimensions);
    size_t selector = 0;
    for (size_t row = 0; row < grid->controls; ++row) {
        size_t parity = 0;
        for (size_t i = 0; i < grid->dimensions; ++i)
            if ((grid->control[row] >> i) & 1)
                parity ^= (bits >> i) & 1;
        selector |= parity << row;
    }
    return reverse_bits(bits ^ grid->masks[selector], grid->dimensions);
}
static bool binary_job(Job job)
{
    return job == CONTRACT || job == EXPECT || job == UNIT_EXPECT ||
           job == ADD || job == MUL || job == PULLBACK;
}
static bool tensor_result(Job job)
{
    return job >= NORMALIZE;
}
static void reference(const Grid *grid, Result *result)
{
    const Job job = grid->job;
    result->divisor = 1;
    result->size = 1;
    if (job == EVAL) {
        result->value[0] = grid_point(&grid->function[0], grid->query);
        return;
    }
    uint64_t mass = grid->known_mass, total = 0;
    size_t produced = 0;
    for (size_t point = 0; point < grid->points; ++point) {
        if ((job == FIX || job == SUM_FIXED) && (point & grid->fixed_mask) != grid->fixed_value)
            continue;
        const uint64_t left = grid_point(&grid->function[0], job == PULLBACK ? pulled_point(grid, point) : point);
        const uint64_t right = binary_job(job) && job != PULLBACK ? grid_point(&grid->function[1], point) : 0;
        if (job == EXPECT || job == NORMALIZE) mass += left;
        if (tensor_result(job))
            result->value[produced++] = job == ADD ? left + right : job == MUL ? left * right : left;
        else
            total += binary_job(job) ? left * right : left;
    }
    if (tensor_result(job))
        result->size = produced;
    else
        result->value[0] = total;
    if (job == EXPECT || job == UNIT_EXPECT || job == NORMALIZE)
        result->divisor = mass;
}

static uint64_t gcd(uint64_t a, uint64_t b)
{
    while (b) {
        const uint64_t remainder = a % b;
        a = b;
        b = remainder;
    }
    return a;
}
static void equal_scalar(MeshContext *ctx, const MeshValue *value, uint64_t numerator, uint64_t divisor)
{
    if (divisor == 1) {
        int64_t actual;
        check(ctx, mesh_value_get_i64(ctx, value, &actual));
        require(actual >= 0 && (uint64_t)actual == numerator, "integer grid result differs");
        return;
    }
    const uint64_t factor = gcd(numerator, divisor);
    numerator /= factor;
    divisor /= factor;
    MeshBlob blob = {0};
    check(ctx, mesh_value_export(ctx, value, "text/canonical", NULL, 0, &blob));
    char text[96];
    const int used = divisor == 1 ? snprintf(text, sizeof text, "%" PRIu64, numerator)
                                 : snprintf(text, sizeof text, "%" PRIu64 "/%" PRIu64, numerator, divisor);
    require(used > 0 && blob.size == (size_t)used && !memcmp(text, blob.data, blob.size),
            "rational grid result differs");
    mesh_blob_release(ctx, &blob);
}
static void coords_at(uint64_t *coords, size_t point, size_t axes)
{
    for (size_t axis = 0; axis < axes; ++axis)
        coords[axis] = (point >> (axes - 1 - axis)) & 1;
}
static void check_grid(MeshContext *ctx, MeshValue *out, const Grid *grid, const Result *result, bool output_tt)
{
    MeshValueInfo info;
    check(ctx, mesh_value_describe(out, &info));
    require(info.guarantee == MESH_PRECISION_EXACT, "result is not exact");
    if (!tensor_result(grid->job)) {
        equal_scalar(ctx, out, result->value[0], result->divisor);
        return;
    }

    const size_t out_axes = grid->dimensions - (grid->job == FIX ? 2 : 0);
    const char *format = output_tt ? "function.tt@1" : "function.cp@1";
    require(!strcmp(info.format_id, format) && info.logical_axis_count_known &&
            info.logical_axis_count == out_axes, "wrong result tensor format or shape");
    for (size_t axis = 0; axis < out_axes; ++axis) {
        MeshAxisGroup group;
        check(ctx, mesh_value_axis_group(out, "domain", axis, &group));
        const size_t source = axis + (grid->job == FIX);
        require(group.id_base == grid->function[0].axes[source] && group.count == 1 && group.arity == 2,
                "wrong tensor axis label or arity");
    }
    uint64_t coords[AXES];
    const MeshAttr indices = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {coords, out_axes}}};
    const MeshRequest eval = {"function.evaluate", &indices, 1}, sum = {"function.sum", NULL, 0};
    const MeshValue *args[] = {out};
    const size_t checks = result->size < 33 ? result->size : 33;
    for (size_t i = 0; i < checks; ++i) {
        const size_t point = i * (result->size - 1) / (checks - 1);
        coords_at(coords, point, out_axes);
        MeshValue *scalar = NULL;
        check(ctx, mesh_call(ctx, &eval, args, 1, NULL, &scalar));
        equal_scalar(ctx, scalar, result->value[point], result->divisor);
        mesh_value_release(scalar);
    }
    uint64_t total = 0;
    for (size_t point = 0; point < result->size; ++point)
        total += result->value[point];
    MeshValue *scalar = NULL;
    check(ctx, mesh_call(ctx, &sum, args, 1, NULL, &scalar));
    equal_scalar(ctx, scalar, total, result->divisor);
    mesh_value_release(scalar);
}

static void report(const Grid *grid, const Result *expected)
{
    uint64_t elapsed[BENCH_TIMING_REPS];
    BenchWindow windows[BENCH_TIMING_REPS];
    size_t batch = 1;
    for (int rep = -1; rep < BENCH_TIMING_REPS;) {
        Result result;
        const uint64_t start = bench_time_ns();
        for (size_t i = 0; i < batch; ++i) {
            reference(grid, &result);
            BENCH_KEEP(result);
        }
        const uint64_t end = bench_time_ns();
        const uint64_t duration = end - start;
        require(result.size == expected->size && result.divisor == expected->divisor &&
                !memcmp(result.value, expected->value, result.size * sizeof *result.value),
                "unstable grid reference");
        if (rep < 0) {
            const size_t next = bench_timing_batch(batch, duration);
            if (next != batch) {
                batch = next;
                continue;
            }
        } else {
            elapsed[rep] = duration;
            windows[rep] = (BenchWindow){start, end};
        }
        ++rep;
    }
    grid_timing_windows(pin, windows);
    const size_t bytes = expected->size * sizeof *expected->value + sizeof expected->size +
        sizeof expected->divisor + (grid->function[0].tt ? 2 * grid->function[0].rank * sizeof(uint64_t) : 0);
    GRID_CAPACITY(pin, scale, bytes, {
        Result result;
        reference(grid, &result);
        BENCH_KEEP(result);
    });
    printf("mesh_reference {\"pin\":\"%s\",\"scale\":\"%s\",\"axis\":\"binary_axes_and_rank\","
           "\"size\":%zu,\"rank\":%zu,\"grid_points\":%zu,\"coefficients\":%zu,"
           "\"method\":\"row_major_grid\",\"scope\":\"typed coefficients to mathematical result\",\"reference_bytes\":%zu,\"elapsed_ns\":[",
           pin, scale, grid->dimensions, grid->function[0].rank, grid->points, grid->function[0].size,
           bytes);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%" PRIu64, i ? "," : "", elapsed[i]);
    printf("],\"iterations\":[");
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%zu", i ? "," : "", batch);
    printf("]}\n");
}
static void run(bool tt, Job job, size_t index)
{
    const char *scales[] = {"small", "medium", "large"};
    const char *suffix[] = {"evaluate", "sum", "sum_conditioned", "contract", "expectation",
        "expectation_unit_mass", "normalize", "condition", "add", "multiply", "control_pullback", "unused"};
    const char *operation[] = {"function.evaluate", "function.sum", "function.sum_conditioned",
        "function.contract", "distribution.expectation", "distribution.expectation_unit_mass",
        "distribution.normalize", "function.condition", "function.add", "function.multiply",
        "function.pullback", "convert.tt"};
    const size_t dimensions[] = {5, 8, 11};
    const size_t axes = dimensions[index], rank = index + 2;
    scale = scales[index];
    if (job == CONVERT)
        snprintf(pin, sizeof pin, "B05.cp_to_tt.v1");
    else
        snprintf(pin, sizeof pin, "%s.%s.%s.v1", tt ? "S18" : "S15", tt ? "tt" : "cp", suffix[job]);
    if (!grid_selected_case(pin, scale)) return;
    grid_variant(scale);
    Grid grid = {.dimensions = axes, .points = (size_t)1 << axes, .job = job,
                 .fixed_mask = ((size_t)1 << (axes - 1)) | 1, .fixed_value = 1,
                 .controls = index ? 2 : 1};
    grid.query = (grid.points - 1) & 0x529u;
    grid.control[0] = 1 | ((uint64_t)1 << (axes - 1));
    grid.control[1] = 2 | ((uint64_t)1 << (axes - 2));
    grid.masks[1] = (uint64_t)1 << (axes - 2);
    grid.masks[2] = (uint64_t)1 << (axes - 1);
    grid.masks[3] = grid.masks[1] | grid.masks[2] | 4;
    fixture(&grid.function[0], tt, axes, rank, 0);
    fixture(&grid.function[1], tt, axes, rank, 1);
    if (job == UNIT_EXPECT) {
        for (size_t point = 0; point < grid.points; ++point)
            grid.known_mass += grid_point(&grid.function[0], point);
        require(grid.known_mass > 0, "zero normalization mass");
    }
    Result expected;
    reference(&grid, &expected);

    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 4;
    config.budget.output_bytes = SIZE_MAX / 4;
    MeshContext *ctx = NULL;
    check(ctx, mesh_context_create(&config, &ctx));
    MeshValue *left = import_function(ctx, &grid.function[0]);
    MeshValue *right = NULL, *normalized = NULL, *out = NULL;
    if (job == PULLBACK) {
        const MeshControlXorInput map = {axes, grid.controls, grid.function[0].axes, grid.control, grid.masks};
        check(ctx, mesh_value_import(ctx, "bool.control_xor@1", &map, sizeof map, &right));
    } else if (binary_job(job)) {
        right = import_function(ctx, &grid.function[1]);
    }
    if (job == UNIT_EXPECT) {
        const MeshRequest normalize = {"distribution.normalize", NULL, 0};
        const MeshValue *input[] = {left};
        /* The next call is pinned. Keep preparation in its input format
         * even when another representation has a cheaper normalization. */
        MeshPolicy preparation = mesh_policy_default();
        preparation.result_format = tt ? "function.tt@1" : "function.cp@1";
        check(ctx, mesh_call(ctx, &normalize, input, 1, &preparation, &normalized));
    }

    uint64_t coordinates[AXES];
    coords_at(coordinates, grid.query, axes);
    const uint64_t fixed_axes[] = {grid.function[0].axes[0], grid.function[0].axes[axes - 1]};
    const uint64_t fixed_values[] = {0, 1};
    const MeshAttr evaluation = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {coordinates, axes}}};
    const MeshAttr fixing[] = {
        {"axes", MESH_ATTR_U64_LIST, {.u64_list = {fixed_axes, 2}}},
        {"indices", MESH_ATTR_U64_LIST, {.u64_list = {fixed_values, 2}}},
    };
    const bool fixed = job == FIX || job == SUM_FIXED;
    const MeshRequest request = {operation[job], fixed ? fixing : job == EVAL ? &evaluation : NULL,
                                 fixed ? 2 : job == EVAL ? 1 : 0};
    const MeshValue *inputs[] = {normalized ? normalized : left, right};
#ifdef MESH_BENCH_PROBE
    mesh_bench_variant(scale);
#endif
    check(ctx, mesh_call_specialist(ctx, pin, &request, inputs, binary_job(job) ? 2 : 1, NULL, &out));
    check_grid(ctx, out, &grid, &expected, tt || job == CONVERT);
    report(&grid, &expected);
    mesh_value_release(out);
    mesh_value_release(normalized);
    mesh_value_release(right);
    mesh_value_release(left);
    check(ctx, mesh_context_destroy(ctx));
}
int main(void)
{
    for (size_t i = 0; i < 3; ++i) {
        for (Job job = EVAL; job <= CONVERT; ++job)
            run(false, job, i);
        for (Job job = EVAL; job <= MUL; ++job)
            run(true, job, i);
    }
    return EXIT_SUCCESS;
}
