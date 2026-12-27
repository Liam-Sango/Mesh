#include <mesh/formats/grid.h>
#include <mesh/formats/structured_fields.h>
#include <mesh/formats/tensor.h>
#include <mesh/adapters/fields.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshValue *import(MeshContext *ctx, const char *id, const void *data, size_t size)
{
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, id, data, size, &value) == MESH_OK);
    return value;
}

static MeshValue *call(MeshContext *ctx, const char *id, const MeshAttr *attr, const MeshValue *left,
                       const MeshValue *right)
{
    MeshValue *value = NULL;
    const MeshRequest request = {id, attr, attr ? 1u : 0u};
    const MeshValue *args[] = {left, right};
    MeshApiStatus status = mesh_call(ctx, &request, args, right ? 2 : 1, NULL, &value);
    if (status != MESH_OK) {
        MeshValueInfo info;
        assert(mesh_value_describe(left, &info) == MESH_OK);
        fprintf(stderr, "%s on %s (bits=%zu rank=%zu): %s (%s)\n", id, info.format_id,
                info.coefficient_bits_upper, info.rank_upper, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    }
    assert(status == MESH_OK);
    return value;
}

static void check(MeshContext *ctx, MeshValue *value, int64_t expected)
{
    int64_t result;
    assert(mesh_value_get_i64(ctx, value, &result) == MESH_OK && result == expected);
    mesh_value_release(value);
}

static bool grid_upward_call(MeshContext *ctx, const char *pin, const MeshRequest *request,
                             const MeshValue *const *inputs, size_t count, const MeshPolicy *policy,
                             MeshApiStatus expected, MeshValue **output)
{
    const int saved = fegetround();
    if (saved == -1 || fesetround(FE_UPWARD) != 0) return false;
    MeshValue *marker = *output;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_call_specialist(ctx, pin, request, inputs, count, policy, output);
    const int after_rounding = fegetround();
    assert(fesetround(saved) == 0);
    assert(after_rounding == FE_UPWARD);
    if (status != expected)
        fprintf(stderr, "%s under FE_UPWARD returned %s (%s)\n", pin, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    assert(status == expected);
    if (expected != MESH_OK) {
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(*output == marker && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        assert(after.charged_work >= before.charged_work);
    }
    printf("FE_UPWARD %s %s\n", pin, expected == MESH_OK ? "exact arithmetic succeeded" : "interval arithmetic refused");
    return true;
}

enum { GRID_AXES = 2, GRID_TAPS = 6, GRID_CELLS = 6 };
static const uint64_t grid_ids[] = {91, 17}, grid_dims[] = {2, 3};
static const int64_t grid_offsets[GRID_AXES][GRID_TAPS] = {
    {INT64_MIN, -2, -1, 0, 0, INT64_MAX},
    {INT64_MIN, -4, -1, 0, 2, INT64_MAX},
};
static const int32_t grid_weights[GRID_AXES][GRID_TAPS] = {{-2, 3, 1, 4, -8, 5}, {4, -5, 8, 2, -2, 3}};
static const uint32_t one = 1, two = 2, three = 3, four = 4;

typedef struct {
    MeshGridKernelAxis axes[GRID_AXES];
    int64_t offsets[GRID_AXES][GRID_TAPS];
    uint32_t magnitude[GRID_AXES][GRID_TAPS];
    MeshNumberInput weights[GRID_AXES][GRID_TAPS];
} StencilStorage;

static void stencil_storage(StencilStorage *storage)
{
    memcpy(storage->offsets, grid_offsets, sizeof grid_offsets);
    const MeshNumberInput spacing[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &three}},
    };
    for (size_t axis = 0; axis < GRID_AXES; ++axis) {
        storage->axes[axis] = (MeshGridKernelAxis){grid_ids[axis], grid_dims[axis], GRID_TAPS,
                                                 storage->offsets[axis], storage->weights[axis], spacing[axis]};
        for (size_t i = 0; i < GRID_TAPS; ++i) {
            const int32_t weight = grid_weights[axis][i];
            storage->magnitude[axis][i] = (uint32_t)(weight < 0 ? -weight : weight);
            storage->weights[axis][i] = (MeshNumberInput){
                .numerator = {weight < 0 ? -1 : 1, 1, &storage->magnitude[axis][i]},
                .denominator = {1, 1, &four},
            };
        }
    }
}

static int64_t stencil_weight(MeshGridBoundary boundary, size_t row, size_t column)
{
    const int64_t r[] = {(int64_t)(row / 3), (int64_t)(row % 3)};
    const int64_t c[] = {(int64_t)(column / 3), (int64_t)(column % 3)};
    int64_t sum = 0;
    for (size_t axis = 0; axis < GRID_AXES; ++axis) {
        if (r[1 - axis] != c[1 - axis]) continue;
        const int64_t modulus = (int64_t)grid_dims[axis], difference = c[axis] - r[axis];
        for (size_t tap = 0; tap < GRID_TAPS; ++tap) {
            const int64_t offset = grid_offsets[axis][tap];
            const bool matches = boundary == MESH_BOUNDARY_ZERO ? offset == difference
                : (offset % modulus + modulus) % modulus == (difference + modulus) % modulus;
            if (matches) sum += grid_weights[axis][tap];
        }
    }
    return sum;
}

static void check_rational(MeshContext *ctx, const MeshValue *value, int64_t numerator, unsigned denominator)
{
    unsigned a = denominator, b = (unsigned)(numerator < 0 ? -numerator : numerator) % denominator;
    while (b) {
        const unsigned remainder = a % b;
        a = b;
        b = remainder;
    }
    numerator /= a;
    denominator /= a;
    char expected[40];
    if (denominator == 1) snprintf(expected, sizeof expected, "%" PRId64, numerator);
    else snprintf(expected, sizeof expected, "%" PRId64 "/%u", numerator, denominator);
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
}

static void check_dyadic(MeshContext *ctx, const MeshValue *value, int64_t numerator)
{
    check_rational(ctx, value, numerator, 4);
}

static void rational_inputs(const int *source, size_t count, uint32_t *magnitude, MeshNumberInput *target)
{
    for (size_t i = 0; i < count; ++i) {
        const int n = source[i];
        magnitude[i] = (uint32_t)(n < 0 ? -n : n);
        target[i] = (MeshNumberInput){.numerator = {n < 0 ? -1 : n > 0, n ? 1u : 0u, n ? &magnitude[i] : NULL}};
    }
}

static void check_operator_action(MeshContext *ctx, const MeshValue *operator, const MeshValue *basis,
                                  const char *apply_id, const char *evaluate_id, MeshGridBoundary boundary,
                                  size_t column)
{
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const MeshValue *operands[] = {operator, basis};
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, apply_id, &apply, operands, 2, NULL, &result) == MESH_OK);
    uint64_t coordinate[2];
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinate, 2}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    const MeshValue *in[] = {result};
    for (size_t row = 0; row < GRID_CELLS; ++row) {
        coordinate[0] = row / 3;
        coordinate[1] = row % 3;
        MeshValue *entry = NULL;
        assert(mesh_call_specialist(ctx, evaluate_id, &evaluate, in, 1, NULL, &entry) == MESH_OK);
        check_dyadic(ctx, entry, stencil_weight(boundary, row, column));
        mesh_value_release(entry);
    }
    mesh_value_release(result);
}

static void check_stencil_bridge(MeshGridBoundary boundary)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL, *other = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(mesh_context_create(&cfg, &other) == MESH_OK);
    StencilStorage storage;
    stencil_storage(&storage);
    const MeshGridKernelInput spec = {MESH_DOMAIN_Q, boundary, GRID_AXES, storage.axes};
    MeshValue *grid = import(ctx, "linear.grid_stencil@1", &spec, sizeof spec);
    /* The admitted stencil retains copied tap indices, weights and dimensions. */
    storage.offsets[0][3] = 99;
    storage.magnitude[1][4] = 11;
    storage.axes[0].axis_id = 8;
    const MeshValue *in[] = {grid};
    const MeshRequest convert = {.operation_id = "linear.to_kronecker"};
    MeshValue *kron = NULL;
    assert(mesh_call_specialist(ctx, "B11.grid.kronecker.v1", &convert, in, 1, NULL, &kron) == MESH_OK);
    MeshValueInfo description;
    assert(mesh_value_describe(kron, &description) == MESH_OK && description.rank_upper == 2);
    assert(!strcmp(description.format_id, "linear.kronecker_sum@1"));
    for (size_t axis = 0; axis < GRID_AXES; ++axis) {
        MeshAxisGroup input, output;
        assert(mesh_value_axis_group(kron, "input", axis, &input) == MESH_OK);
        assert(mesh_value_axis_group(kron, "output", axis, &output) == MESH_OK);
        assert(input.id_base == grid_ids[axis] && input.arity == grid_dims[axis]);
        assert(output.id_base == input.id_base && output.arity == input.arity);
    }
    MeshValue *unchanged = grid;
    assert(mesh_call_specialist(other, "S47", &convert, in, 1, NULL, &unchanged) == MESH_INVALID && unchanged == grid);
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const uint64_t ranks[] = {1, 1, 1};
    for (size_t column = 0; column < GRID_CELLS; ++column) {
        MeshNumberInput factors[5] = {0};
        factors[column / 3] = unit;
        factors[2 + column % 3] = unit;
        const MeshCpInput cp_input = {MESH_DOMAIN_Q, grid_ids, grid_dims, GRID_AXES, 1, factors, 5};
        const MeshTtInput tt_input = {MESH_DOMAIN_Q, grid_ids, grid_dims, ranks, GRID_AXES, factors, 5};
        MeshValue *cp = import(ctx, "function.cp@1", &cp_input, sizeof cp_input);
        MeshValue *tt = import(ctx, "function.tt@1", &tt_input, sizeof tt_input);
        check_operator_action(ctx, grid, cp, "S47.grid.cp.v1", "S15", boundary, column);
        check_operator_action(ctx, kron, cp, "S17", "S15", boundary, column);
        check_operator_action(ctx, grid, tt, "S47.grid.tt.v1", "S18", boundary, column);
        mesh_value_release(tt);
        mesh_value_release(cp);
    }
    const uint64_t reversed[] = {17, 91};
    const MeshNumberInput factors[] = {unit, unit, unit, unit, unit};
    const MeshCpInput wrong_order = {MESH_DOMAIN_Q, reversed, grid_dims, GRID_AXES, 1, factors, 5};
    MeshValue *incompatible = import(ctx, "function.cp@1", &wrong_order, sizeof wrong_order);
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const MeshValue *grid_bad[] = {grid, incompatible}, *kron_bad[] = {kron, incompatible};
    assert(mesh_call_specialist(ctx, "S47", &apply, grid_bad, 2, NULL, &unchanged) == MESH_INVALID && unchanged == grid);
    assert(mesh_call_specialist(ctx, "S17", &apply, kron_bad, 2, NULL, &unchanged) == MESH_INVALID && unchanged == grid);
    mesh_value_release(incompatible);
    int64_t trace = 0;
    for (size_t i = 0; i < GRID_CELLS; ++i) trace += stencil_weight(boundary, i, i);
    MeshGraph *graph = NULL;
    MeshNodeId source, answer;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &source) == MESH_OK);
    const MeshRequest trace_request = {.operation_id = "linear.trace"};
    assert(mesh_graph_add(graph, &trace_request, &source, 1, &answer) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &answer, 1) == MESH_OK);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, in, 1, NULL, &plan) == MESH_OK);
    MeshBlob explain = {0};
    assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
    assert(strstr(explain.data, "conversion=B11.grid.kronecker.v1"));
    MeshValue *result = NULL;
    assert(mesh_plan_run(ctx, plan, in, 1, &result, 1) == MESH_OK);
    check_dyadic(ctx, result, trace);
    mesh_value_release(result);
    mesh_blob_release(ctx, &explain);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(kron);
    mesh_value_release(grid);
    assert(mesh_context_destroy(other) == MESH_OK);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshApiStatus bounded_stencil_conversion(const MeshConfig *cfg, MeshAccounting *usage)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(cfg, &ctx);
    if (status != MESH_OK) return status;
    StencilStorage storage;
    stencil_storage(&storage);
    const MeshGridKernelInput spec = {MESH_DOMAIN_Q, MESH_BOUNDARY_PERIODIC, GRID_AXES, storage.axes};
    MeshValue *grid = NULL;
    status = mesh_value_import(ctx, "linear.grid_stencil@1", &spec, sizeof spec, &grid);
    if (status == MESH_OK) {
        const MeshValue *in[] = {grid};
        const MeshRequest request = {.operation_id = "linear.to_kronecker"};
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *result = grid;
        status = mesh_call_specialist(ctx, "S47", &request, in, 1, NULL, &result);
        if (status == MESH_OK) mesh_value_release(result);
        else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(status == MESH_BUDGET && result == grid);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        }
    }
    if (usage) *usage = mesh_context_usage(ctx);
    mesh_value_release(grid);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void check_stencil_caps(void)
{
    MeshConfig cfg = mesh_config_default();
    MeshAccounting admitted;
    assert(bounded_stencil_conversion(&cfg, &admitted) == MESH_OK);
    cfg.budget.work_units = admitted.charged_work;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_OK);
    --cfg.budget.work_units;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_BUDGET);
    cfg = mesh_config_default();
    size_t lo = 0, hi = cfg.budget.live_bytes;
    while (hi - lo > 1) {
        cfg.budget.live_bytes = lo + (hi - lo) / 2;
        const MeshApiStatus status = bounded_stencil_conversion(&cfg, NULL);
        if (status == MESH_OK) hi = cfg.budget.live_bytes;
        else {
            assert(status == MESH_BUDGET);
            lo = cfg.budget.live_bytes;
        }
    }
    cfg.budget.live_bytes = hi;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_OK);
    cfg.budget.live_bytes = lo;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_BUDGET);
    cfg = mesh_config_default();
    cfg.budget.max_rank = 2;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_OK);
    cfg.budget.max_rank = 1;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_BUDGET);

    cfg = mesh_config_default();
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    StencilStorage storage;
    stencil_storage(&storage);
    MeshGridKernelInput invalid = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, GRID_AXES, storage.axes};
    MeshValue *sentinel = import(ctx, "linear.grid_stencil@1", &invalid, sizeof invalid);
    MeshValue *out = sentinel;
    storage.axes[1].spacing.numerator.sign = -1;
    assert(mesh_value_import(ctx, "linear.grid_stencil@1", &invalid, sizeof invalid, &out) == MESH_GUARANTEE && out == sentinel);
    stencil_storage(&storage);
    storage.axes[1].axis_id = grid_ids[0];
    assert(mesh_value_import(ctx, "linear.grid_stencil@1", &invalid, sizeof invalid, &out) == MESH_INVALID && out == sentinel);
    stencil_storage(&storage);
    invalid.boundary = (MeshGridBoundary)2;
    assert(mesh_value_import(ctx, "linear.grid_stencil@1", &invalid, sizeof invalid, &out) == MESH_INVALID && out == sentinel);
    invalid.boundary = MESH_BOUNDARY_PERIODIC;
    invalid.axis_count = 1;
    storage.axes[0].length = SIZE_MAX;
    MeshValue *oversized = import(ctx, "linear.grid_stencil@1", &invalid, sizeof invalid);
    const MeshValue *in[] = {oversized};
    const MeshRequest request = {.operation_id = "linear.to_kronecker"};
    assert(mesh_call_specialist(ctx, "S47", &request, in, 1, NULL, &out) == MESH_BUDGET && out == sentinel);
    mesh_value_release(oversized);
    mesh_value_release(sentinel);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_interval_stencil_bridge(void)
{
    const uint64_t id = 12, length = 3;
    const int64_t offsets[] = {-1, 1};
    const double input[] = {1, -2, 3};
    const MeshNumberInput weights[] = {{.interval = {0.25, 0.5}}, {.interval = {-0.5, 0.25}}};
    const MeshNumberInput factors[] = {{.interval = {1, 1}}, {.interval = {-2, -2}}, {.interval = {3, 3}}};
    MeshGridKernelAxis axis = {id, length, 2, offsets, weights, {.interval = {0.5, 1.0}}};
    const MeshGridKernelInput spec = {MESH_DOMAIN_INTERVAL, MESH_BOUNDARY_PERIODIC, 1, &axis};
    const MeshCpInput cp = {MESH_DOMAIN_INTERVAL, &id, &length, 1, 1, factors, 3};
    const uint64_t ranks[] = {1, 1};
    const MeshTtInput tt = {MESH_DOMAIN_INTERVAL, &id, &length, ranks, 1, factors, 3};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *grid = import(ctx, "linear.grid_stencil@1", &spec, sizeof spec);
    MeshValue *vector = import(ctx, "function.cp@1", &cp, sizeof cp);
    MeshValue *train = import(ctx, "function.tt@1", &tt, sizeof tt);
    MeshValue *converted = grid;
    const MeshValue *in[] = {grid};
    const MeshRequest convert = {.operation_id = "linear.to_kronecker"};
    assert(mesh_call_specialist(ctx, "S47", &convert, in, 1, NULL, &converted) == MESH_GUARANTEE && converted == grid);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_call_specialist(ctx, "B11.grid.kronecker.v1", &convert, in, 1, &policy, &converted) == MESH_OK);
    axis.spacing.interval.lower = 0;
    MeshValue *unchanged = grid;
    assert(mesh_value_import(ctx, "linear.grid_stencil@1", &spec, sizeof spec, &unchanged) == MESH_GUARANTEE && unchanged == grid);
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const char *pins[] = {"S47.grid.cp.v1", NULL, "S47.grid.tt.v1"};
    const MeshValue *operators[] = {grid, converted, grid}, *vectors[] = {vector, vector, train};
    for (size_t op = 0; op < sizeof operators / sizeof *operators; ++op) {
        const MeshValue *operands[] = {operators[op], vectors[op]};
        MeshValue *rejected = grid;
        if (pins[op]) grid_upward_call(ctx, pins[op], &apply, operands, 2, &policy, MESH_GUARANTEE, &rejected);
        MeshValue *result = NULL;
        assert(mesh_call_specialist(ctx, pins[op] ? pins[op] : "S17", &apply, operands, 2, &policy, &result) == MESH_OK);
        for (uint64_t i = 0; i < length; ++i) {
            const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&i, 1}};
            const MeshRequest evaluate = {"function.evaluate", &at, 1};
            const MeshValue *acted[] = {result};
            MeshValue *cell = NULL;
            MeshInterval actual;
            assert(mesh_call_specialist(ctx, vectors[op] == train ? "S18" : "S15", &evaluate, acted, 1, &policy, &cell) == MESH_OK);
            assert(mesh_value_get_interval(ctx, cell, &actual) == MESH_OK);
            const double a = input[(i + 2) % 3], b = input[(i + 1) % 3];
            const double corners[] = {0.25*a - 0.5*b, 0.25*a + 0.25*b, 0.5*a - 0.5*b, 0.5*a + 0.25*b};
            for (size_t j = 0; j < 4; ++j) assert(actual.lower <= corners[j] && actual.upper >= corners[j]);
            mesh_value_release(cell);
        }
        mesh_value_release(result);
    }
    const MeshRequest rayleigh = {.operation_id = "linear.rayleigh"};
    const MeshValue *pair[] = {grid, vector};
    MeshValue *rejected = grid;
    grid_upward_call(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, &policy, MESH_GUARANTEE, &rejected);
    MeshValue *quotient = NULL;
    MeshInterval enclosure;
    assert(mesh_call_specialist(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, &policy, &quotient) == MESH_OK);
    assert(mesh_value_get_interval(ctx, quotient, &enclosure) == MESH_OK);
    const double endpoints[][2] = {{0.25, -0.5}, {0.25, 0.25}, {0.5, -0.5}, {0.5, 0.25}};
    for (size_t corner = 0; corner < 4; ++corner) {
        double numerator = 0;
        for (size_t i = 0; i < length; ++i)
            numerator += input[i] * (endpoints[corner][0] * input[(i + 2) % 3] +
                                     endpoints[corner][1] * input[(i + 1) % 3]);
        const double expected = numerator / 14;
        assert(enclosure.lower <= nextafter(expected, -INFINITY));
        assert(enclosure.upper >= nextafter(expected, INFINITY));
    }
    mesh_value_release(quotient);
    const MeshNumberInput uncertain[] = {{.interval = {-1, 1}}, {.interval = {0, 0}}, {.interval = {0, 0}}};
    const MeshCpInput uncertain_cp = {MESH_DOMAIN_INTERVAL, &id, &length, 1, 1, uncertain, 3};
    MeshValue *possibly_zero = import(ctx, "function.cp@1", &uncertain_cp, sizeof uncertain_cp);
    pair[1] = possibly_zero;
    quotient = grid;
    assert(mesh_call_specialist(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, &policy, &quotient) == MESH_GUARANTEE &&
           quotient == grid);
    mesh_value_release(possibly_zero);
    mesh_value_release(converted);
    mesh_value_release(train);
    mesh_value_release(vector);
    mesh_value_release(grid);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle B11.grid.kronecker.v1 inputs=7 domain=7 case=interval-stencil-corners checks=12");
    puts("registration_oracle S47.grid.cp.v1 inputs=7,7 domain=7 case=interval-stencil-corners checks=12");
    puts("registration_oracle S47.grid.tt.v1 inputs=7,7 domain=7 case=interval-stencil-corners checks=12");
    puts("registration_oracle S47.grid.rayleigh.v1 inputs=7,7 domain=7 case=interval-rayleigh-corners checks=4");
}

static void check_stencil_rank(MeshGridBoundary boundary, size_t cap)
{
    const int factors[] = {1, -2, 2, 0, 1, 0, 1, -1, 2, 3, 2, 1, 1, -1, 2};
    enum { TERMS = 3, COEFFICIENTS = 15 };
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.budget.max_rank = cap;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    StencilStorage storage;
    stencil_storage(&storage);
    const MeshGridKernelInput spec = {MESH_DOMAIN_Q, boundary, GRID_AXES, storage.axes};
    MeshValue *grid = import(ctx, "linear.grid_stencil@1", &spec, sizeof spec);
    uint32_t magnitude[COEFFICIENTS];
    MeshNumberInput coefficients[COEFFICIENTS], cores[COEFFICIENTS];
    rational_inputs(factors, COEFFICIENTS, magnitude, coefficients);
    const uint64_t ranks[] = {1, TERMS, 1};
    for (size_t r = 0; r < TERMS; ++r) {
        for (size_t x = 0; x < 2; ++x)
            cores[x * TERMS + r] = coefficients[5 * r + x];
        for (size_t y = 0; y < 3; ++y)
            cores[2 * TERMS + 3 * r + y] = coefficients[5 * r + 2 + y];
    }
    const MeshCpInput cp = {MESH_DOMAIN_Q, grid_ids, grid_dims, GRID_AXES, TERMS, coefficients, COEFFICIENTS};
    const MeshTtInput tt = {MESH_DOMAIN_Q, grid_ids, grid_dims, ranks, GRID_AXES, cores, COEFFICIENTS};
    MeshValue *sources[] = {import(ctx, "function.cp@1", &cp, sizeof cp), import(ctx, "function.tt@1", &tt, sizeof tt)};
    int64_t dense[GRID_CELLS] = {0}, rank_one[GRID_CELLS];
    for (size_t i = 0; i < GRID_CELLS; ++i) {
        rank_one[i] = factors[i / 3] * factors[2 + i % 3];
        for (size_t r = 0; r < TERMS; ++r)
            dense[i] += factors[5 * r + i / 3] * factors[5 * r + 2 + i % 3];
    }
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const char *operations[] = {"S47.grid.cp.v1", "S47.grid.tt.v1"};
    const char *evaluators[] = {"S15", "S18"};
    for (size_t kind = 0; kind < 2; ++kind) {
        const MeshValue *operands[] = {grid, sources[kind]};
        MeshValue *result = sources[kind];
        MeshApiStatus status = MESH_OK;
        const bool checked_upward = boundary == MESH_BOUNDARY_PERIODIC && cap == 6 &&
                                    grid_upward_call(ctx, operations[kind], &apply, operands, 2, NULL, MESH_OK, &result);
        if (!checked_upward) status = mesh_call_specialist(ctx, operations[kind], &apply, operands, 2, NULL, &result);
        if (cap == 5) {
            assert(status == MESH_BUDGET && result == sources[kind]);
            continue;
        }
        assert(status == MESH_OK);
        MeshValueInfo info;
        assert(mesh_value_describe(result, &info) == MESH_OK && info.rank_upper == 6);
        const MeshValue *in[] = {result};
        for (size_t i = 0; i < GRID_CELLS; ++i) {
            const uint64_t at[] = {i / 3, i % 3};
            const MeshAttr coords = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {at, GRID_AXES}};
            const MeshRequest evaluate = {"function.evaluate", &coords, 1};
            int64_t numerator = 0;
            for (size_t j = 0; j < GRID_CELLS; ++j)
                numerator += stencil_weight(boundary, i, j) * dense[j];
            MeshValue *cell = NULL;
            assert(mesh_call_specialist(ctx, evaluators[kind], &evaluate, in, 1, NULL, &cell) == MESH_OK);
            check_dyadic(ctx, cell, numerator);
            mesh_value_release(cell);
        }
        mesh_value_release(result);
    }
    if (cap == 6) {
        MeshCpInput rank_one_cp = cp;
        rank_one_cp.term_count = 1;
        rank_one_cp.coefficient_count = 5;
        MeshValue *vector = import(ctx, "function.cp@1", &rank_one_cp, sizeof rank_one_cp);
        const MeshRequest rayleigh = {.operation_id = "linear.rayleigh"};
        const MeshValue *pair[] = {grid, vector};
        MeshValue *quotient = NULL;
        assert(mesh_call_specialist(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, NULL, &quotient) == MESH_OK);
        int64_t numerator = 0;
        unsigned norm = 0;
        for (size_t i = 0; i < GRID_CELLS; ++i) {
            norm += (unsigned)(rank_one[i] * rank_one[i]);
            for (size_t j = 0; j < GRID_CELLS; ++j)
                numerator += rank_one[i] * stencil_weight(boundary, i, j) * rank_one[j];
        }
        check_rational(ctx, quotient, numerator, 4 * norm);
        mesh_value_release(quotient);
        mesh_value_release(vector);
        pair[1] = sources[0];
        quotient = grid;
        assert(mesh_call_specialist(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, NULL, &quotient) == MESH_INVALID &&
               quotient == grid);
        const MeshNumberInput zero[] = {{.numerator = {0}}, {.numerator = {0}}, coefficients[2], coefficients[3], coefficients[4]};
        rank_one_cp.coefficients = zero;
        vector = import(ctx, "function.cp@1", &rank_one_cp, sizeof rank_one_cp);
        pair[1] = vector;
        assert(mesh_call_specialist(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, NULL, &quotient) == MESH_GUARANTEE &&
               quotient == grid);
        mesh_value_release(vector);
    }
    mesh_value_release(sources[1]);
    mesh_value_release(sources[0]);
    mesh_value_release(grid);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_separable_field_bridge(void)
{
    const MeshNumberInput factors[] = {
        {.numerator = {-1, 1, &one}}, {.numerator = {1, 1, &two}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &four}},
        {.numerator = {-1, 1, &three}, .denominator = {1, 1, &four}},
        {.numerator = {1, 1, &two}},
    };
    const MeshCpInput input = {MESH_DOMAIN_Q, grid_ids, grid_dims, GRID_AXES, 1, factors, 5};
    MeshContext *ctx = NULL, *foreign = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_context_create(NULL, &foreign) == MESH_OK);
    MeshValue *cp = import(ctx, "function.cp@1", &input, sizeof input);
    const MeshSeparableFieldInput typed = {cp};
    MeshValue *field = NULL;
    assert(mesh_fields_field(ctx, &typed, &field) == MESH_OK);
    MeshValue *unchanged = field;
    assert(mesh_fields_field(foreign, &typed, &unchanged) == MESH_INVALID && unchanged == field);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    const MeshCpInput line_input = {MESH_DOMAIN_Q, grid_ids, grid_dims, 1, 1, factors, 2};
    MeshValue *line = import(ctx, "function.cp@1", &line_input, sizeof line_input);
    const int64_t ints[] = {1, 2, 3, 4, 5};
    const MeshCpI64Input integer_input = {grid_ids, grid_dims, GRID_AXES, 1, ints, 5};
    MeshValue *integer = import(ctx, "function.cp@1", &integer_input, sizeof integer_input);
    const MeshSeparableFieldInput bad[] = {{line}, {integer}};
    for (size_t i = 0; i < 2; ++i)
        assert(mesh_fields_field(ctx, &bad[i], &unchanged) == MESH_INVALID && unchanged == field);
    mesh_value_release(integer);
    mesh_value_release(line);
    mesh_value_release(cp);
    const MeshValue *in[] = {field};
    const MeshRequest convert = {.operation_id = "convert.cp"};
    MeshValue *alias = NULL;
    assert(mesh_call_specialist(ctx, "B10.separable.cp.v1", &convert, in, 1, NULL, &alias) == MESH_OK && alias == cp);
    mesh_value_release(field);
    const int64_t dense[] = {-1, 3, -8, 2, -6, 16};
    uint64_t point[2];
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
    for (size_t i = 0; i < GRID_CELLS; ++i) {
        point[0] = i / 3;
        point[1] = i % 3;
        MeshValue *value = call(ctx, "function.evaluate", &at, alias, NULL);
        check_dyadic(ctx, value, dense[i]);
        mesh_value_release(value);
    }
    mesh_value_release(alias);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle B10.separable.cp.v1 inputs=4 domain=4 case=signed-rational-field-table checks=6");
}

typedef struct { size_t calls, fail_at, live; } BridgeAllocator;

static void *bridge_alloc(void *user, size_t bytes)
{
    BridgeAllocator *allocator = user;
    if (++allocator->calls == allocator->fail_at) return NULL;
    void *result = malloc(bytes);
    if (result) ++allocator->live;
    return result;
}

static void bridge_free(void *user, void *data)
{
    BridgeAllocator *allocator = user;
    if (data) {
        assert(allocator->live);
        --allocator->live;
        free(data);
    }
}

static void *bridge_realloc(void *user, void *data, size_t bytes)
{
    BridgeAllocator *allocator = user;
    if (!data) return bridge_alloc(user, bytes);
    if (++allocator->calls == allocator->fail_at) return NULL;
    if (bytes) return realloc(data, bytes);
    bridge_free(user, data);
    return NULL;
}

static MeshContext *bridge_context(BridgeAllocator *allocator)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.allocator = (MeshAllocator){allocator, bridge_alloc, bridge_realloc, bridge_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    return ctx;
}

static void check_bridge_fault(MeshContext *ctx, BridgeAllocator *allocator, size_t live, MeshAccounting before,
                               MeshApiStatus status, MeshValue *output, const MeshValue *marker, const char *operation)
{
    allocator->fail_at = 0;
    if (status != MESH_NOMEM)
        fprintf(stderr, "%s with injected allocation failure: %s (%s)\n", operation,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(status == MESH_NOMEM && output == marker && allocator->live == live);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work >= before.charged_work);
}

static size_t sweep_bridge_import(MeshContext *ctx, BridgeAllocator *allocator, const char *format,
                                  const void *input, size_t size, MeshValue *marker)
{
    const size_t start = allocator->calls;
    MeshValue *value = import(ctx, format, input, size);
    const size_t count = allocator->calls - start;
    mesh_value_release(value);
    assert(count > 0);
    for (size_t fault = 1; fault <= count; ++fault) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = allocator->live;
        allocator->fail_at = allocator->calls + fault;
        value = marker;
        const MeshApiStatus status = mesh_value_import(ctx, format, input, size, &value);
        check_bridge_fault(ctx, allocator, live, before, status, value, marker, format);
    }
    return count;
}

static size_t sweep_operands(MeshContext *ctx, BridgeAllocator *allocator, const char *implementation,
                             const MeshRequest *request, const MeshValue *const *in, size_t n,
                             const MeshPolicy *policy, MeshValue **successful)
{
    const size_t start = allocator->calls;
    MeshValue *value = NULL;
    assert(mesh_call_specialist(ctx, implementation, request, in, n, policy, &value) == MESH_OK);
    const size_t count = allocator->calls - start;
    assert(count > 0);
    if (successful) *successful = value;
    else mesh_value_release(value);
    for (size_t fault = 1; fault <= count; ++fault) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = allocator->live;
        allocator->fail_at = allocator->calls + fault;
        value = (MeshValue *)in[0];
        const MeshApiStatus status = mesh_call_specialist(ctx, implementation, request, in, n, policy, &value);
        check_bridge_fault(ctx, allocator, live, before, status, value, in[0], implementation);
    }
    return count;
}

static size_t sweep_bridge_call(MeshContext *ctx, BridgeAllocator *allocator, const char *implementation,
                                const MeshRequest *request, MeshValue *input, const MeshPolicy *policy,
                                MeshValue **successful)
{
    const MeshValue *in[] = {input};
    return sweep_operands(ctx, allocator, implementation, request, in, 1, policy, successful);
}

enum { FILTER_AXES = 3, FILTER_TAPS = 4, FILTER_CELLS = 12, FILTER_FACTORS = 14 };
static const uint64_t filter_ids[] = {27, 4, 109}, filter_dims[] = {2, 3, 2};
static const int64_t filter_offsets[FILTER_AXES][FILTER_TAPS] = {{-3, 0, 0, 1}, {-1, 0, 2, 5}, {-1, 0, 1, 3}};
static const int filter_weights[] = {2, -1, 3, -2, 1, 2, -1, 3, -2, 2, 1, -1};
static const int filter_factors[] = {2, -1, -2, 1, 3, 1, -1, -1, 3, 1, -2, 2, 2, 3};

static void filter_coordinate(size_t i, uint64_t coordinate[FILTER_AXES])
{
    coordinate[0] = i / 6;
    coordinate[1] = (i / 2) % 3;
    coordinate[2] = i % 2;
}

static void filter_oracle(MeshGridBoundary boundary, bool empty, bool interval, MeshInterval *expected)
{
    double source[FILTER_CELLS];
    for (size_t j = 0; j < FILTER_CELLS; ++j) {
        uint64_t at[FILTER_AXES];
        filter_coordinate(j, at);
        source[j] = 0;
        for (size_t r = 0; r < 2; ++r) {
            const int *factor = filter_factors + r * 7;
            source[j] += factor[at[0]] * factor[2 + at[1]] * factor[5 + at[2]];
        }
    }
    for (size_t corner = 0; corner < (interval ? 4u : 1u); ++corner) {
        double total = 0;
        for (size_t i = 0; i < FILTER_CELLS; ++i) {
            uint64_t row[FILTER_AXES];
            filter_coordinate(i, row);
            double value = 0;
            for (size_t j = 0; j < FILTER_CELLS; ++j) {
                uint64_t col[FILTER_AXES];
                filter_coordinate(j, col);
                double coefficient = 1;
                for (size_t axis = 0; axis < FILTER_AXES; ++axis) {
                    const int64_t length = (int64_t)filter_dims[axis], offset = (int64_t)row[axis] - (int64_t)col[axis];
                    double weight = 0;
                    const size_t taps = empty && axis == 1 ? 0 : FILTER_TAPS;
                    for (size_t t = 0; t < taps; ++t) {
                        const int64_t delta = filter_offsets[axis][t] - offset;
                        if ((boundary == MESH_BOUNDARY_ZERO && !delta) ||
                            (boundary == MESH_BOUNDARY_PERIODIC && delta % length == 0)) {
                            weight += filter_weights[axis * FILTER_TAPS + t];
                            if (interval && axis == 0 && t == 1 && (corner & 1)) weight += 0.5;
                            if (interval && axis == 2 && t == 0 && (corner & 2)) weight -= 0.25;
                        }
                    }
                    coefficient *= weight;
                }
                value += source[j] * coefficient;
            }
            if (!corner || value < expected[i].lower) expected[i].lower = value;
            if (!corner || value > expected[i].upper) expected[i].upper = value;
            total += value;
        }
        if (!corner || total < expected[FILTER_CELLS].lower) expected[FILTER_CELLS].lower = total;
        if (!corner || total > expected[FILTER_CELLS].upper) expected[FILTER_CELLS].upper = total;
    }
}

static void check_filter_scalar(MeshContext *ctx, bool interval, MeshValue *value, MeshInterval expected)
{
    if (interval) {
        MeshInterval actual;
        assert(mesh_value_get_interval(ctx, value, &actual) == MESH_OK);
        assert(actual.lower <= expected.lower && actual.upper >= expected.upper);
        mesh_value_release(value);
    } else {
        check(ctx, value, (int64_t)expected.lower);
    }
}

typedef struct {
    MeshNumberInput weights[FILTER_AXES * FILTER_TAPS], factors[FILTER_FACTORS];
    uint32_t tap_magnitude[FILTER_AXES * FILTER_TAPS], factor_magnitude[FILTER_FACTORS];
    MeshGridKernelAxis axes[FILTER_AXES];
    MeshGridKernelInput kernel;
    MeshCpInput field;
} FilterStorage;

static void filter_storage(FilterStorage *storage, MeshGridBoundary boundary, bool empty, bool interval)
{
    const MeshDomain domain = interval ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    MeshNumberInput *weights = storage->weights, *factors = storage->factors;
    if (interval) {
        for (size_t i = 0; i < FILTER_AXES * FILTER_TAPS; ++i)
            weights[i] = (MeshNumberInput){.interval = {filter_weights[i], filter_weights[i]}};
        weights[1].interval.upper += 0.5;
        weights[2 * FILTER_TAPS].interval.lower -= 0.25;
        for (size_t i = 0; i < FILTER_FACTORS; ++i)
            factors[i] = (MeshNumberInput){.interval = {filter_factors[i], filter_factors[i]}};
    } else {
        rational_inputs(filter_weights, FILTER_AXES * FILTER_TAPS, storage->tap_magnitude, weights);
        rational_inputs(filter_factors, FILTER_FACTORS, storage->factor_magnitude, factors);
    }
    for (size_t a = 0; a < FILTER_AXES; ++a) {
        const size_t count = empty && a == 1 ? 0 : FILTER_TAPS;
        storage->axes[a] = (MeshGridKernelAxis){.axis_id = filter_ids[a], .length = filter_dims[a], .tap_count = count,
                                              .offsets = count ? filter_offsets[a] : NULL,
                                              .weights = count ? weights + a * FILTER_TAPS : NULL};
    }
    storage->kernel = (MeshGridKernelInput){domain, boundary, FILTER_AXES, storage->axes};
    storage->field = (MeshCpInput){domain, filter_ids, filter_dims, FILTER_AXES, 2, factors, FILTER_FACTORS};
}

static size_t check_filter_support(MeshGridBoundary boundary, bool empty, bool interval)
{
    BridgeAllocator allocator = {0};
    MeshContext *ctx = bridge_context(&allocator);
    FilterStorage storage;
    filter_storage(&storage, boundary, empty, interval);
    MeshGridKernelInput *spec = &storage.kernel;
    MeshValue *kernel = import(ctx, "signal.separable_kernel@1", spec, sizeof *spec);
    MeshValue *source = import(ctx, "function.cp@1", &storage.field, sizeof storage.field);
    const MeshSeparableFieldInput wrap = {source};
    MeshValue *wrapper = import(ctx, "field.separable_discrete@1", &wrap, sizeof wrap);
    const MeshValue *fields[] = {source, wrapper};
    const MeshRequest filter = {.operation_id = "signal.filter"};
    const MeshRequest sum = {.operation_id = "function.sum"};
    const char *pins[] = {"S48.filter.cp.v1", "S48.filter.field.v1"};
    MeshPolicy policy = mesh_policy_default();
    if (interval) policy.precision = MESH_PRECISION_ENCLOSED;
    MeshInterval expected[FILTER_CELLS + 1];
    filter_oracle(boundary, empty, interval, expected);
    size_t faults = 0;
    if (interval && !empty)
        faults += sweep_bridge_import(ctx, &allocator, "signal.separable_kernel@1", spec, sizeof *spec, kernel);
    const bool check_rounding = boundary == MESH_BOUNDARY_PERIODIC && !empty;
    for (size_t route = 0; route < 2; ++route) {
        const MeshValue *operands[] = {kernel, fields[route]};
        MeshValue *result = NULL;
        if (check_rounding && interval) {
            MeshValue *unchanged = kernel;
            grid_upward_call(ctx, pins[route], &filter, operands, 2, &policy, MESH_GUARANTEE, &unchanged);
        }
        if (interval && !empty)
            faults += sweep_operands(ctx, &allocator, pins[route], &filter, operands, 2, &policy, &result);
        else if (!check_rounding || !grid_upward_call(ctx, pins[route], &filter, operands, 2, &policy, MESH_OK, &result))
            assert(mesh_call_specialist(ctx, pins[route], &filter, operands, 2, &policy, &result) == MESH_OK);
        MeshValueInfo info;
        assert(mesh_value_describe(result, &info) == MESH_OK && info.rank_upper == 2 && info.domain == spec->domain);
        const MeshValue *field[] = {result};
        for (size_t i = 0; i < FILTER_CELLS; ++i) {
            uint64_t coordinate[FILTER_AXES];
            filter_coordinate(i, coordinate);
            const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinate, FILTER_AXES}};
            const MeshRequest evaluate = {"function.evaluate", &at, 1};
            if (check_rounding && interval && !route && !i) {
                MeshValue *unchanged = result;
                grid_upward_call(ctx, "S48.field.eval.v1", &evaluate, field, 1, &policy, MESH_GUARANTEE, &unchanged);
            }
            MeshValue *cell = NULL;
            if (interval && !empty && !route && !i)
                faults += sweep_bridge_call(ctx, &allocator, "S48.field.eval.v1", &evaluate, result, &policy, &cell);
            else
                assert(mesh_call_specialist(ctx, "S48.field.eval.v1", &evaluate, field, 1, &policy, &cell) == MESH_OK);
            check_filter_scalar(ctx, interval, cell, expected[i]);
        }
        if (check_rounding && interval && !route) {
            MeshValue *unchanged = result;
            grid_upward_call(ctx, "S48.field.sum.v1", &sum, field, 1, &policy, MESH_GUARANTEE, &unchanged);
        }
        MeshValue *total = NULL;
        if (interval && !empty && !route)
            faults += sweep_bridge_call(ctx, &allocator, "S48.field.sum.v1", &sum, result, &policy, &total);
        else
            assert(mesh_call_specialist(ctx, "S48.field.sum.v1", &sum, field, 1, &policy, &total) == MESH_OK);
        check_filter_scalar(ctx, interval, total, expected[FILTER_CELLS]);
        mesh_value_release(result);
    }
    storage.axes[2].axis_id = storage.axes[0].axis_id;
    MeshValue *unchanged = kernel;
    assert(mesh_value_import(ctx, "signal.separable_kernel@1", spec, sizeof *spec, &unchanged) == MESH_INVALID &&
           unchanged == kernel);
    storage.axes[2].axis_id = 110;
    MeshValue *mismatched = import(ctx, "signal.separable_kernel@1", spec, sizeof *spec);
    const MeshValue *bad[] = {mismatched, wrapper};
    assert(mesh_call_specialist(ctx, pins[1], &filter, bad, 2, &policy, &unchanged) == MESH_INVALID &&
           unchanged == kernel);
    mesh_value_release(mismatched);
    mesh_value_release(wrapper);
    mesh_value_release(source);
    mesh_value_release(kernel);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return faults;
}

static void check_filter_tap_cap(void)
{
    MeshNumberInput weights[FILTER_AXES * FILTER_TAPS];
    uint32_t magnitudes[FILTER_AXES * FILTER_TAPS];
    rational_inputs(filter_weights, FILTER_AXES * FILTER_TAPS, magnitudes, weights);
    MeshGridKernelAxis axes[FILTER_AXES];
    for (size_t a = 0; a < FILTER_AXES; ++a)
        axes[a] = (MeshGridKernelAxis){.axis_id = filter_ids[a], .length = filter_dims[a], .tap_count = FILTER_TAPS,
                                      .offsets = filter_offsets[a], .weights = weights + a * FILTER_TAPS};
    const MeshGridKernelInput spec = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, FILTER_AXES, axes};
    for (size_t cap = FILTER_AXES * FILTER_TAPS - 1; cap <= FILTER_AXES * FILTER_TAPS; ++cap) {
        MeshConfig cfg = mesh_config_default();
        cfg.budget.max_terms = cap;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
        MeshValue *result = NULL;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = mesh_value_import(ctx, "signal.separable_kernel@1", &spec, sizeof spec, &result);
        if (cap == FILTER_AXES * FILTER_TAPS) {
            assert(status == MESH_OK);
            MeshValueInfo info;
            assert(mesh_value_describe(result, &info) == MESH_OK && info.terms_upper == cap);
            mesh_value_release(result);
        } else {
            assert(status == MESH_BUDGET && result == NULL);
        }
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static MeshApiStatus bounded_filter_call(const MeshConfig *config, bool interval, size_t route, bool routed,
                                         bool *entered_call)
{
    const uint64_t point[] = {1, 1, 0};
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, FILTER_AXES}};
    const MeshRequest requests[] = {{.operation_id = "signal.filter"}, {.operation_id = "signal.filter"},
                                    {.operation_id = "function.sum"}, {"function.evaluate", &at, 1},
                                    {.operation_id = "convert.cp"}};
    const char *pins[] = {"S48.filter.cp.v1", "S48.filter.field.v1", "S48.field.sum.v1", "S48.field.eval.v1",
                          "B10.separable.cp.v1"};
    MeshContext *ctx = NULL;
    *entered_call = false;
    MeshApiStatus status = mesh_context_create(config, &ctx);
    if (status != MESH_OK) return status;
    FilterStorage storage;
    filter_storage(&storage, MESH_BOUNDARY_PERIODIC, false, interval);
    MeshValue *source = NULL, *wrapper = NULL, *kernel = NULL;
    status = mesh_value_import(ctx, "function.cp@1", &storage.field, sizeof storage.field, &source);
    if (status == MESH_OK && route) {
        const MeshSeparableFieldInput input = {source};
        status = mesh_value_import(ctx, "field.separable_discrete@1", &input, sizeof input, &wrapper);
    }
    if (status == MESH_OK && route < 2)
        status = mesh_value_import(ctx, "signal.separable_kernel@1", &storage.kernel, sizeof storage.kernel, &kernel);
    if (status == MESH_OK) {
        *entered_call = true;
        const MeshValue *args[] = {kernel ? kernel : wrapper, wrapper ? wrapper : source};
        const size_t count = kernel ? 2 : 1;
        MeshPolicy policy = mesh_policy_default();
        if (interval) policy.precision = MESH_PRECISION_ENCLOSED;
        MeshValue *output = source;
        const MeshAccounting before = mesh_context_usage(ctx);
        status = routed ? mesh_call(ctx, &requests[route], args, count, &policy, &output)
                        : mesh_call_specialist(ctx, pins[route], &requests[route], args, count, &policy, &output);
        if (status == MESH_OK) {
            MeshValueInfo info;
            assert(mesh_value_describe(output, &info) == MESH_OK && info.domain == storage.field.domain &&
                   info.guarantee == policy.precision);
            if (route < 2) assert(!strcmp(info.format_id, "field.separable_discrete@1") && info.rank_upper == 2);
            if (route == 4) assert(output == source);
            mesh_value_release(output);
        } else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(output == source && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        }
    }
    mesh_value_release(kernel);
    mesh_value_release(wrapper);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

typedef MeshApiStatus (*GridBudgetTrial)(const MeshConfig *, bool, size_t, bool, bool *);

static size_t check_grid_envelopes(GridBudgetTrial trial, size_t routes)
{
    size_t call_refusals = 0;
    for (size_t route = 0; route < routes; ++route)
        for (size_t interval = 0; interval < 2; ++interval)
            for (size_t routed = 0; routed < 2; ++routed)
                for (size_t live = 0; live < 2; ++live) {
                    MeshConfig config = mesh_config_default();
                    size_t *budget = live ? &config.budget.live_bytes : &config.budget.work_units;
                    size_t lo = 0, hi = *budget;
                    bool entered;
                    assert(trial(&config, interval != 0, route, routed != 0, &entered) == MESH_OK && entered);
                    while (hi - lo > 1) {
                        *budget = lo + (hi - lo) / 2;
                        const MeshApiStatus status = trial(&config, interval != 0, route, routed != 0, &entered);
                        if (status == MESH_OK) hi = *budget;
                        else {
                            assert(status == MESH_BUDGET);
                            lo = *budget;
                        }
                    }
                    *budget = hi;
                    assert(trial(&config, interval != 0, route, routed != 0, &entered) == MESH_OK && entered);
                    *budget = lo;
                    assert(trial(&config, interval != 0, route, routed != 0, &entered) == MESH_BUDGET);
                    call_refusals += entered;
                }
    assert(call_refusals == routes * 8);
    return call_refusals;
}

static size_t check_stencil_allocation_failures(void)
{
    size_t allocations = 0;
    const uint32_t magnitude[] = {1, 0, 1};
    const int64_t offsets[] = {-1, 1};
    for (size_t enclosed = 0; enclosed < 2; ++enclosed) {
        const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        const MeshNumberInput spacing = enclosed ? (MeshNumberInput){.interval = {0.5, 1}}
                                                : (MeshNumberInput){.numerator = {1, 1, &one}};
        const MeshNumberInput weights[] = {
            enclosed ? (MeshNumberInput){.interval = {-1, -0.75}}
                     : (MeshNumberInput){.numerator = {-1, 3, magnitude}, .denominator = {1, 1, &three}},
            enclosed ? (MeshNumberInput){.interval = {0.125, 0.5}} : (MeshNumberInput){.numerator = {1, 1, &one}},
        };
        const MeshGridKernelAxis axes[] = {{91, 2, 1, offsets, weights, spacing}, {17, 3, 1, offsets + 1, weights + 1, spacing}};
        for (size_t periodic = 0; periodic < 2; ++periodic) {
            BridgeAllocator allocator = {0};
            MeshContext *ctx = bridge_context(&allocator);
            const MeshGridKernelInput spec = {domain, periodic ? MESH_BOUNDARY_PERIODIC : MESH_BOUNDARY_ZERO, 2, axes};
            MeshValue *grid = import(ctx, "linear.grid_stencil@1", &spec, sizeof spec);
            allocations += sweep_bridge_import(ctx, &allocator, "linear.grid_stencil@1", &spec, sizeof spec, grid);
            MeshPolicy policy = mesh_policy_default();
            if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
            const MeshRequest convert = {.operation_id = "linear.to_kronecker"};
            MeshValue *kron = NULL;
            allocations += sweep_bridge_call(ctx, &allocator, "B11.grid.kronecker.v1", &convert, grid, &policy, &kron);
            MeshValueInfo info;
            assert(mesh_value_describe(kron, &info) == MESH_OK && info.domain == domain && info.rank_upper == 2);
            assert(info.coefficient_bits_upper >= (enclosed ? 64u : 65u));
            mesh_value_release(kron);
            mesh_value_release(grid);
            assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
        }
    }
    return allocations;
}

enum { FIELD_FACTORS = 10, FIELD_POINTS = 6, FIELD_OBSERVATIONS = 10 };
static const MeshNumberInput interval_field[] = {
    {.interval = {-1,-0.5}}, {.interval = {2,2.5}}, {.interval = {0.5,1}}, {.interval = {1,2}}, {.interval = {-2,-1}},
    {.interval = {1.5,2}}, {.interval = {0,0.5}}, {.interval = {0,0.5}}, {.interval = {-1,-0.5}}, {.interval = {1,2}},
};

static MeshValue *interval_component(MeshContext *ctx, bool tensor, size_t rank)
{
    if (!tensor) {
        const MeshCpInput schema = {MESH_DOMAIN_INTERVAL, grid_ids, grid_dims, 2, rank, interval_field, rank * 5};
        return import(ctx, "function.cp@1", &schema, sizeof schema);
    }
    MeshNumberInput coefficients[FIELD_FACTORS];
    for (size_t r = 0; r < rank; ++r) {
        for (size_t i = 0; i < 2; ++i) coefficients[i * rank + r] = interval_field[5 * r + i];
        for (size_t i = 0; i < 3; ++i) coefficients[2 * rank + 3 * r + i] = interval_field[5 * r + 2 + i];
    }
    const uint64_t ranks[] = {1, rank, 1};
    const MeshTtInput schema = {MESH_DOMAIN_INTERVAL, grid_ids, grid_dims, ranks, 2, coefficients, rank * 5};
    return import(ctx, "function.tt@1", &schema, sizeof schema);
}

static MeshApiStatus bounded_stencil_call(const MeshConfig *config, bool interval, size_t route, bool routed,
                                          bool *entered_call)
{
    const MeshDomain domain = interval ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    const MeshRequest requests[] = {{.operation_id = "linear.to_kronecker"}, {.operation_id = "linear.apply"},
                                    {.operation_id = "linear.apply"}, {.operation_id = "linear.rayleigh"}};
    const char *pins[] = {"B11.grid.kronecker.v1", "S47.grid.cp.v1", "S47.grid.tt.v1", "S47.grid.rayleigh.v1"};
    MeshContext *ctx = NULL;
    *entered_call = false;
    MeshApiStatus status = mesh_context_create(config, &ctx);
    if (status != MESH_OK) return status;
    StencilStorage stencil;
    stencil_storage(&stencil);
    if (interval) {
        for (size_t a = 0; a < GRID_AXES; ++a) {
            stencil.axes[a].spacing = (MeshNumberInput){.interval = {1, 1}};
            for (size_t t = 0; t < GRID_TAPS; ++t) {
                const double weight = grid_weights[a][t] / 4.0;
                stencil.weights[a][t] = (MeshNumberInput){.interval = {weight, weight + (t == 1 ? 0.125 : 0)}};
            }
        }
    }
    const MeshGridKernelInput kernel = {domain, MESH_BOUNDARY_ZERO, GRID_AXES, stencil.axes};
    MeshValue *grid = NULL, *source = NULL;
    status = mesh_value_import(ctx, "linear.grid_stencil@1", &kernel, sizeof kernel, &grid);
    if (status == MESH_OK && route) {
        const size_t rank = route == 3 ? 1 : 2;
        const int factors[] = {1, -2, 2, 0, 1, 0, 1, -1, 2, 3};
        uint32_t magnitudes[FIELD_FACTORS];
        MeshNumberInput rational[FIELD_FACTORS], cores[FIELD_FACTORS];
        rational_inputs(factors, FIELD_FACTORS, magnitudes, rational);
        const MeshNumberInput *coefficients = interval ? interval_field : rational;
        if (route == 2) {
            for (size_t r = 0; r < rank; ++r) {
                for (size_t i = 0; i < 2; ++i) cores[i * rank + r] = coefficients[5 * r + i];
                for (size_t i = 0; i < 3; ++i) cores[2 * rank + 3 * r + i] = coefficients[5 * r + 2 + i];
            }
            const uint64_t bonds[] = {1, rank, 1};
            const MeshTtInput train = {domain, grid_ids, grid_dims, bonds, GRID_AXES, cores, 5 * rank};
            status = mesh_value_import(ctx, "function.tt@1", &train, sizeof train, &source);
        } else {
            const MeshCpInput cp = {domain, grid_ids, grid_dims, GRID_AXES, rank, coefficients, 5 * rank};
            status = mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &source);
        }
    }
    if (status == MESH_OK) {
        *entered_call = true;
        const MeshValue *args[] = {grid, source};
        const size_t count = route ? 2 : 1;
        MeshPolicy policy = mesh_policy_default();
        if (interval) policy.precision = MESH_PRECISION_ENCLOSED;
        MeshValue *output = grid;
        const MeshAccounting before = mesh_context_usage(ctx);
        status = routed ? mesh_call(ctx, &requests[route], args, count, &policy, &output)
                        : mesh_call_specialist(ctx, pins[route], &requests[route], args, count, &policy, &output);
        if (status == MESH_OK) {
            MeshValueInfo info;
            assert(mesh_value_describe(output, &info) == MESH_OK && info.domain == domain &&
                   info.guarantee == policy.precision);
            if (!route) assert(!strcmp(info.format_id, "linear.kronecker_sum@1") && info.rank_upper == 2);
            mesh_value_release(output);
        } else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(output == grid && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        }
    }
    mesh_value_release(source);
    mesh_value_release(grid);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static size_t check_stencil_operator_faults(void)
{
    const int64_t offsets[] = {-1, 0, 1};
    const MeshNumberInput weights[] = {{.interval = {-0.5, -0.25}}, {.interval = {1, 2}}, {.interval = {0, 0.5}}};
    const MeshNumberInput spacing = {.interval = {1, 1}};
    const MeshGridKernelAxis axes[] = {
        {grid_ids[0], grid_dims[0], 3, offsets, weights, spacing}, {grid_ids[1], grid_dims[1], 3, offsets, weights, spacing},
    };
    const MeshRequest apply = {.operation_id = "linear.apply"}, rayleigh = {.operation_id = "linear.rayleigh"};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    size_t faults = 0;
    for (size_t periodic = 0; periodic < 2; ++periodic) {
        BridgeAllocator allocator = {0};
        MeshContext *ctx = bridge_context(&allocator);
        const MeshGridKernelInput spec = {MESH_DOMAIN_INTERVAL, periodic ? MESH_BOUNDARY_PERIODIC : MESH_BOUNDARY_ZERO,
                                          GRID_AXES, axes};
        MeshValue *grid = import(ctx, "linear.grid_stencil@1", &spec, sizeof spec);
        MeshValue *cp = interval_component(ctx, false, 1);
        MeshValue *tt = interval_component(ctx, true, 2);
        const MeshValue *pair[] = {grid, cp};
        faults += sweep_operands(ctx, &allocator, "S47.grid.cp.v1", &apply, pair, 2, &policy, NULL);
        faults += sweep_operands(ctx, &allocator, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, &policy, NULL);
        pair[1] = tt;
        faults += sweep_operands(ctx, &allocator, "S47.grid.tt.v1", &apply, pair, 2, &policy, NULL);
        mesh_value_release(tt);
        mesh_value_release(cp);
        mesh_value_release(grid);
        assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    }
    return faults;
}

/* The samples, projected entries and full sum are multi-affine in the ten
 * original coefficients. Exhaust their independent binary corners. */
static void interval_field_oracle(bool second_term, MeshInterval expected[FIELD_OBSERVATIONS])
{
    for (size_t sample = 0; sample < ((size_t)1 << FIELD_FACTORS); ++sample) {
        double values[FIELD_FACTORS], cells[FIELD_OBSERVATIONS] = {0};
        for (size_t i = 0; i < FIELD_FACTORS; ++i)
            values[i] = (sample >> i) & 1u ? interval_field[i].interval.upper : interval_field[i].interval.lower;
        for (size_t i = 0; i < 2; ++i) {
            for (size_t j = 0; j < 3; ++j) {
                const double x = values[i] * values[2 + j] +
                                 (second_term ? values[5 + i] * values[7 + j] : 0);
                cells[3 * i + j] = x;
                cells[6 + j] += x;
                cells[9] += x;
            }
        }
        for (size_t i = 0; i < FIELD_OBSERVATIONS; ++i) {
            if (!sample || cells[i] < expected[i].lower) expected[i].lower = cells[i];
            if (!sample || cells[i] > expected[i].upper) expected[i].upper = cells[i];
        }
    }
}

static void check_interval_entries(MeshContext *ctx, MeshValue *vector, const size_t *order, size_t count,
                                   const MeshInterval *expected)
{
    MeshValueInfo info;
    assert(mesh_value_describe(vector, &info) == MESH_OK && info.logical_axis_count == count);
    const MeshValue *args[] = {vector};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    for (size_t i = 0; i < count; ++i) {
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        const MeshRequest entry = {"vector.entry", &index, 1};
        MeshValue *scalar = NULL;
        MeshInterval actual;
        assert(mesh_call(ctx, &entry, args, 1, &policy, &scalar) == MESH_OK);
        assert(mesh_value_get_interval(ctx, scalar, &actual) == MESH_OK);
        assert(actual.lower <= expected[order[i]].lower && actual.upper >= expected[order[i]].upper);
        mesh_value_release(scalar);
    }
}

static size_t sweep_field_plan(MeshContext *ctx, BridgeAllocator *allocator, const MeshRequest *requests,
                               MeshValue *source, const MeshPolicy *policy, const MeshInterval *expected)
{
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId input, roots[2];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input) == MESH_OK);
    assert(mesh_graph_add(graph, &requests[0], &input, 1, &roots[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &requests[1], &input, 1, &roots[1]) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
    const MeshValue *in[] = {source};
    assert(mesh_plan_compile(ctx, graph, in, 1, policy, &plan) == MESH_OK);
    const size_t start = allocator->calls;
    MeshValue *results[2] = {NULL, NULL};
    assert(mesh_plan_run(ctx, plan, in, 1, results, 2) == MESH_OK);
    const size_t count = allocator->calls - start;
    assert(count > 0);
    const size_t tile_order[] = {1, 2, 4, 5}, sample_order[] = {5, 0, 5};
    check_interval_entries(ctx, results[0], tile_order, 4, expected);
    check_interval_entries(ctx, results[1], sample_order, 3, expected);
    mesh_value_release(results[0]);
    mesh_value_release(results[1]);
    for (size_t fault = 1; fault <= count; ++fault) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = allocator->live;
        results[0] = results[1] = source;
        allocator->fail_at = allocator->calls + fault;
        const MeshApiStatus status = mesh_plan_run(ctx, plan, in, 1, results, 2);
        check_bridge_fault(ctx, allocator, live, before, status, results[0], source, "interval two-output field plan");
        assert(results[1] == source);
        if (fault == count) assert(mesh_context_usage(ctx).charged_work > before.charged_work);
    }
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    return count;
}

static void check_interval_tile_guards(MeshContext *ctx, const char *pin, MeshValue *source, const MeshPolicy *policy)
{
    const uint64_t at_end[] = {0, 3}, past_end[] = {2, 1}, overflow[] = {UINT64_MAX, 2};
    const uint64_t zero[] = {0, 0};
    MeshAttr attrs[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {at_end, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {past_end, 2}},
    };
    const MeshRequest tile = {"field.materialize_tile", attrs, 2};
    const MeshValue *in[] = {source};
    MeshValue *out = source;
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshApiStatus status = mesh_call_specialist(ctx, pin, &tile, in, 1, policy, &out);
    assert((status == MESH_INVALID || status == MESH_RANGE) && out == source);
    attrs[0].as.u64_list.data = zero;
    attrs[1].as.u64_list.data = overflow;
    status = mesh_call_specialist(ctx, pin, &tile, in, 1, policy, &out);
    assert((status == MESH_BUDGET || status == MESH_RANGE) && out == source);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static size_t check_compact_extraction(MeshContext *ctx, BridgeAllocator *allocator, bool tensor,
                                      MeshValue *source, MeshValue *wrapper, uint64_t label,
                                      const MeshPolicy *policy, const MeshInterval *expected)
{
    uint64_t axis = grid_ids[0], index = 1;
    MeshAttr attrs[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&axis, 1}},
        {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&index, 1}},
        {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = label},
    };
    MeshAttr project_attrs[] = {attrs[0], attrs[2]};
    const char *pins[][4] = {
        {"S49.field.cp.project.v1", "S49.field.cp.slice.v1", "S49.field.component.project.cp.v1",
         "S49.field.component.slice.cp.v1"},
        {"S49.field.tt.project.v1", "S49.field.tt.slice.v1", "S49.field.component.project.tt.v1",
         "S49.field.component.slice.tt.v1"},
    };
    const MeshRequest requests[] = {
        {"field.project", project_attrs, 1}, {"field.slice", attrs, 2},
        {"field.project", project_attrs, 2}, {"field.slice", attrs, 3},
    };
    const MeshValue *raw[] = {source};
    const MeshValue *wrapped[] = {wrapper};
    size_t faults = 0;
    for (size_t operation = 0; operation < 4; ++operation) {
        const bool slice = operation % 2 != 0;
        MeshValue *input = operation < 2 ? source : wrapper;
        for (size_t routed = 0; routed < 2; ++routed) {
            MeshValue *result = NULL;
            if (routed) {
                const MeshValue *operands[] = {input};
                assert(mesh_call(ctx, &requests[operation], operands, 1, policy, &result) == MESH_OK);
            } else {
                faults += sweep_bridge_call(ctx, allocator, pins[tensor][operation], &requests[operation], input, policy, &result);
            }
            MeshAxisGroup group;
            assert(mesh_value_axis_group(result, "domain", 0, &group) == MESH_OK && group.id_base == grid_ids[1] &&
                   group.count == 1 && group.arity == grid_dims[1]);
            assert(mesh_value_axis_group(result, "domain", 1, &group) == MESH_INVALID);
            for (uint64_t i = 0; i < grid_dims[1]; ++i) {
                const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&i, 1}};
                const MeshRequest evaluate = {"function.evaluate", &at, 1};
                const MeshValue *operands[] = {result};
                MeshValue *cell = NULL;
                const MeshApiStatus status = routed ? mesh_call(ctx, &evaluate, operands, 1, policy, &cell)
                    : mesh_call_specialist(ctx, tensor ? "S18" : "S15", &evaluate, operands, 1, policy, &cell);
                assert(status == MESH_OK);
                check_filter_scalar(ctx, true, cell, expected[(slice ? 3 : 6) + i]);
            }
            if (!routed)
                printf("registration_oracle %s inputs=7 domain=7 case=exact-interval-field-corners checks=%" PRIu64 "\n",
                       pins[tensor][operation], grid_dims[1]);
            mesh_value_release(result);
        }
    }
    MeshValue *marker = source;
    index = grid_dims[0];
    assert(mesh_call_specialist(ctx, pins[tensor][1], &requests[1], raw, 1, policy, &marker) == MESH_INVALID &&
           marker == source);
    index = 1;
    axis = 64;
    assert(mesh_call_specialist(ctx, pins[tensor][0], &requests[0], raw, 1, policy, &marker) == MESH_INVALID &&
           marker == source);
    axis = grid_ids[0];
    attrs[2].as.u64 = 3;
    assert(mesh_call_specialist(ctx, pins[tensor][3], &requests[3], wrapped, 1, policy, &marker) == MESH_INVALID &&
           marker == source);
    return faults;
}

static size_t check_labelled_extraction(MeshContext *ctx, BridgeAllocator *allocator, MeshValue *wrapper,
                                       const uint64_t labels[2], const MeshRequest *raw, const size_t order[5][4],
                                       const size_t lengths[5], const MeshPolicy *policy)
{
    const char *pins[] = {"S49.field.component.tile.v1", "S49.field.component.sample.v1",
                          "S49.field.component.projected_tile.v1", "S49.field.component.projected_tile.v1",
                          "S49.field.component.tile.v1"};
    const MeshValue *in[] = {wrapper};
    size_t faults = 0;
    for (size_t component = 0; component < 2; ++component) {
        MeshInterval expected[FIELD_OBSERVATIONS];
        interval_field_oracle(component == 0, expected);
        for (size_t i = 0; i < 5; ++i) {
            MeshAttr attrs[4] = {{.key = "component", .kind = MESH_ATTR_U64, .as.u64 = labels[component]}};
            assert(raw[i].attr_count <= 3);
            for (size_t j = 0; j < raw[i].attr_count; ++j) attrs[j + 1] = raw[i].attrs[j];
            const MeshRequest request = {raw[i].operation_id, attrs, raw[i].attr_count + 1};
            MeshValue *out = NULL;
            faults += sweep_bridge_call(ctx, allocator, pins[i], &request, wrapper, policy, &out);
            check_interval_entries(ctx, out, order[i], lengths[i], expected);
            mesh_value_release(out);
            assert(mesh_call(ctx, &request, in, 1, policy, &out) == MESH_OK);
            check_interval_entries(ctx, out, order[i], lengths[i], expected);
            mesh_value_release(out);

            attrs[0].as.u64 = 3;
            const MeshAccounting before = mesh_context_usage(ctx);
            out = wrapper;
            assert(mesh_call_specialist(ctx, pins[i], &request, in, 1, policy, &out) == MESH_INVALID);
            assert(out == wrapper);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            assert(after.charged_work > before.charged_work);
        }
    }
    return faults;
}

static size_t labelled_field_output_trial(bool tensor, const MeshRequest *request, size_t cap,
                                          MeshApiStatus expected)
{
    const uint64_t labels[] = {11, UINT64_MAX};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.output_bytes = cap;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *small = interval_component(ctx, tensor, 1);
    MeshValue *large = interval_component(ctx, tensor, 2);
    const MeshValue *components[] = {small, large};
    const MeshStructuredVectorFieldInput field = {2, labels, components};
    MeshValue *wrapper = import(ctx, "field.cp_or_tt@1/vector-input", &field, sizeof field);
    mesh_value_release(large);
    mesh_value_release(small);

    const MeshValue *in[] = {wrapper};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.compact_only = false;
    policy.allow_dense = true;
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = wrapper;
    const MeshApiStatus status = mesh_call(ctx, request, in, 1, &policy, &out);
    assert(status == expected);
    const MeshAccounting after = mesh_context_usage(ctx);
    if (expected == MESH_OK) {
        assert(out != wrapper && after.emitted_bytes > before.emitted_bytes);
        mesh_value_release(out);
    } else {
        assert(out == wrapper && after.live_bytes == before.live_bytes &&
               after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
    }
    mesh_value_release(wrapper);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return after.emitted_bytes - before.emitted_bytes;
}

static void check_labelled_field_output_caps(const MeshRequest *raw)
{
    for (size_t format = 0; format < 2; ++format)
        for (size_t i = 0; i < 3; ++i) {
            MeshAttr attrs[4] = {{.key = "component", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX}};
            assert(raw[i].attr_count <= 3);
            for (size_t j = 0; j < raw[i].attr_count; ++j) attrs[j + 1] = raw[i].attrs[j];
            const MeshRequest request = {raw[i].operation_id, attrs, raw[i].attr_count + 1};
            const size_t bytes = labelled_field_output_trial(format != 0, &request, SIZE_MAX, MESH_OK);
            assert(bytes > 1 && labelled_field_output_trial(format != 0, &request, bytes, MESH_OK) == bytes);
            assert(labelled_field_output_trial(format != 0, &request, bytes - 1, MESH_BUDGET) == 0);
        }
}

static void check_field_allocation_failures(size_t *b10, size_t *b15, size_t *s49)
{
    const uint64_t starts[] = {0, 1}, sizes[] = {2, 2}, points[] = {1, 2, 0, 0, 1, 2};
    const uint64_t all_axes[] = {17, 91};
    const MeshAttr tile[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, 2}},
    };
    const MeshAttr samples[] = {
        {.key = "points", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {points, 6}},
        {.key = "count", .kind = MESH_ATTR_U64, .as.u64 = 3},
    };
    const MeshAttr projected[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {grid_ids, 1}},
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts + 1, 1}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, 1}},
    };
    const MeshAttr everything[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {all_axes, 2}},
        {.key = "starts", .kind = MESH_ATTR_U64_LIST}, {.key = "sizes", .kind = MESH_ATTR_U64_LIST},
    };
    const uint64_t empty_start[] = {0, 3}, empty_sizes[] = {2, 0};
    const MeshAttr empty[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {empty_start, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {empty_sizes, 2}},
    };
    const MeshRequest requests[] = {
        {"field.materialize_tile", tile, 2}, {"field.sample_points", samples, 2},
        {"field.materialize_projected_tile", projected, 3}, {"field.materialize_projected_tile", everything, 3},
        {"field.materialize_tile", empty, 2},
    };
    const char *pins[2][5] = {
        {"S49.field.cp.tile.v1", "S49.field.cp.sample_points.v1", "S49.field.cp.projected_tile.v1",
         "S49.field.cp.projected_tile.v1", "S49.field.cp.tile.v1"},
        {"S49.field.tt.tile.v1", "S49.field.tt.sample.v1", "S49.field.tt.projected_tile.v1",
         "S49.field.tt.projected_tile.v1", "S49.field.tt.tile.v1"},
    };
    const size_t order[5][4] = {{1, 2, 4, 5}, {5, 0, 5}, {7, 8}, {9}, {0}};
    const size_t lengths[] = {4, 3, 2, 1, 0};
    MeshInterval expected[FIELD_OBSERVATIONS];
    interval_field_oracle(true, expected);
    check_labelled_field_output_caps(requests);
    for (size_t tensor = 0; tensor < 2; ++tensor) {
        BridgeAllocator allocator = {0};
        MeshContext *ctx = bridge_context(&allocator);
        MeshValue *source = interval_component(ctx, tensor != 0, 2);
        MeshValue *small = interval_component(ctx, tensor != 0, 1);
        const uint64_t labels[] = {UINT64_MAX, 11};
        const MeshValue *components[] = {source, small};
        const MeshStructuredVectorFieldInput data = {2, labels, components};
        const MeshStructuredFieldInput scalar = {labels[0], source};
        const char *field_format = "field.cp_or_tt@1";
        const char *field_vector = "field.cp_or_tt@1/vector-input";
        *b10 += sweep_bridge_import(ctx, &allocator, field_format, &scalar, sizeof scalar, source);
        *b10 += sweep_bridge_import(ctx, &allocator, field_vector, &data, sizeof data, source);
        MeshValue *wrapper = import(ctx, field_vector, &data, sizeof data);
        MeshPolicy policy = mesh_policy_default();
        policy.precision = MESH_PRECISION_ENCLOSED;
        MeshAttr label = {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = labels[0]};
        const MeshRequest wrap = {"convert.field", &label, 1}, unwrap = {"convert.function", &label, 1};
        const char *from = tensor ? "S49.field.from_tt.v1" : "S49.field.from_cp.v1";
        const char *to = tensor ? "S49.field.to_tt.v1" : "S49.field.to_cp.v1";
        MeshValue *single = NULL, *selected = NULL;
        *b10 += sweep_bridge_call(ctx, &allocator, from, &wrap, source, &policy, &single);
        const MeshValue *wrapped[] = {single};
        assert(mesh_call_specialist(ctx, to, &unwrap, wrapped, 1, &policy, &selected) == MESH_OK);
        assert(selected == source);
        mesh_value_release(selected);
        mesh_value_release(single);
        printf("registration_oracle %s inputs=7 domain=7 case=single-labelled-component checks=1\n", from);
        for (size_t component = 0; component < 2; ++component) {
            MeshValue *alias = NULL;
            label.as.u64 = labels[component];
            *b10 += sweep_bridge_call(ctx, &allocator, to, &unwrap, wrapper, &policy, &alias);
            assert(alias == components[component]);
            mesh_value_release(alias);
        }
        printf("registration_oracle %s inputs=7 domain=7 case=labelled-component-selection checks=2\n", to);
        if (!tensor) {
            const MeshSeparableFieldInput input = {source};
            *b10 += sweep_bridge_import(ctx, &allocator, "field.separable_discrete@1", &input, sizeof input, source);
            MeshValue *separable = import(ctx, "field.separable_discrete@1", &input, sizeof input);
            const MeshRequest convert = {.operation_id = "convert.cp"};
            MeshValue *alias = NULL;
            *b10 += sweep_bridge_call(ctx, &allocator, "B10.separable.cp.v1", &convert, separable, &policy, &alias);
            assert(alias == source);
            puts("registration_oracle B10.separable.cp.v1 inputs=7 domain=7 case=retained-interval-field checks=1");
            mesh_value_release(alias);
            mesh_value_release(separable);
        }
        *s49 += check_compact_extraction(ctx, &allocator, tensor != 0, source, wrapper, labels[0], &policy, expected);
        policy.compact_only = false;
        policy.allow_dense = true;
        *s49 += check_labelled_extraction(ctx, &allocator, wrapper, labels, requests, order, lengths, &policy);
        for (size_t i = 0; i < sizeof requests / sizeof *requests; ++i) {
            MeshValue *result = NULL;
            *b15 += sweep_bridge_call(ctx, &allocator, pins[tensor][i], &requests[i], source, &policy, &result);
            check_interval_entries(ctx, result, order[i], lengths[i], expected);
            mesh_value_release(result);
        }
        printf("registration_oracle %s inputs=7 domain=7 case=exact-interval-tile-corners checks=%zu\n",
               pins[tensor][0], lengths[0]);
        printf("registration_oracle %s inputs=7 domain=7 case=exact-interval-sample-corners checks=%zu\n",
               pins[tensor][1], lengths[1]);
        printf("registration_oracle %s inputs=7 domain=7 case=exact-interval-projected-tile-corners checks=%zu\n",
               pins[tensor][2], lengths[2] + lengths[3]);
        check_interval_tile_guards(ctx, pins[tensor][0], source, &policy);
        *b15 += sweep_field_plan(ctx, &allocator, requests, source, &policy, expected);
        mesh_value_release(wrapper);
        mesh_value_release(small);
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    }
    puts("Routed S49 compact slice and projection oracles passed for CP and TT.");
    puts("registration_oracle S49.field.component.tile.v1 inputs=7 domain=7 case=labelled-interval-tile-corners checks=16");
    puts("registration_oracle S49.field.component.sample.v1 inputs=7 domain=7 case=labelled-interval-sample-corners checks=12");
    puts("registration_oracle S49.field.component.projected_tile.v1 inputs=7 domain=7 case=labelled-interval-projected-tile-corners checks=12");
}

static void check_exact_field_vector(MeshContext *ctx, const MeshValue *value, const int64_t *expected, size_t length)
{
    MeshBlob entries = {0};
    assert(mesh_value_export(ctx, value, "array/row-major-i64", NULL, 0, &entries) == MESH_OK);
    assert(entries.size == length * sizeof *expected && !memcmp(entries.data, expected, entries.size));
    mesh_blob_release(ctx, &entries);
}

static size_t check_multi_output_projected_tiles(size_t *planning_faults, size_t *execution_faults)
{
    const uint64_t axes[] = {23, 91, 8}, shape[] = {2, 3, 2}, bonds[] = {1, 2, 1, 1};
    const int64_t factors[] = {1, -2, 2, -1, 3, -2, 3, 2, 1, 0, 4, -2, -2, 3};
    const int64_t cores[] = {1, 2, -2, 1, 2, -1, 3, 0, 4, -2, -2, 3};
    const int64_t dense[2][3][2] = {{{-4, 6}, {-14, 21}, {2, -3}}, {{8, -12}, {-12, 18}, {16, -24}}};
    int64_t first_full[4] = {0}, second_tile[4] = {0};
    for (size_t x = 0; x < 2; ++x)
        for (size_t y = 0; y < 3; ++y)
            for (size_t z = 0; z < 2; ++z) {
                first_full[2 * x + z] += dense[x][y][z];
                if (y > 0) second_tile[2 * (y - 1) + z] += dense[x][y][z];
            }
    const int64_t first_tile[] = {first_full[1], first_full[3]};
    const MeshCpI64Input cp = {axes, shape, 3, 2, factors, sizeof factors / sizeof *factors};
    const MeshTtI64Input tt = {axes, shape, bonds, 3, cores, sizeof cores / sizeof *cores};
    const uint64_t start[][2] = {{0, 1}, {1, 0}, {0, 0}}, extent[][2] = {{2, 1}, {2, 2}, {2, 2}};
    const uint64_t tile_start[] = {0, 1, 0}, tile_extent[] = {2, 1, 2}, points[] = {0, 0, 1, 1, 2, 0};
    const MeshAttr raw_tile[] = {{"starts", MESH_ATTR_U64_LIST, {.u64_list = {tile_start, 3}}},
                                 {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {tile_extent, 3}}}};
    const MeshAttr raw_projected[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {axes + 1, 1}}},
                                      {"starts", MESH_ATTR_U64_LIST, {.u64_list = {start[0], 2}}},
                                      {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {extent[0], 2}}}};
    const MeshAttr raw_samples[] = {{"points", MESH_ATTR_U64_LIST, {.u64_list = {points, 6}}},
                                    {"count", MESH_ATTR_U64, {.u64 = 2}}};
    const MeshRequest raw_requests[] = {{"field.materialize_tile", raw_tile, 2},
                                        {"field.materialize_projected_tile", raw_projected, 3},
                                        {"field.sample_points", raw_samples, 2}};
    const char *raw_pins[2][3] = {
        {"S49.field.cp.tile.v1", "S49.field.cp.projected_tile.v1", "S49.field.cp.sample_points.v1"},
        {"S49.field.tt.tile.v1", "S49.field.tt.projected_tile.v1", "S49.field.tt.sample.v1"},
    };
    const int64_t tile_expected[] = {dense[0][1][0], dense[0][1][1], dense[1][1][0], dense[1][1][1]};
    const int64_t sample_expected[] = {dense[0][0][1], dense[1][2][0]};
    const int64_t *raw_expected[] = {tile_expected, first_tile, sample_expected};
    const size_t raw_lengths[] = {4, 2, 2};
    const uint64_t component_id = UINT64_MAX - 8;
    MeshPolicy policy = mesh_policy_default();
    policy.compact_only = false;
    policy.allow_dense = true;
    size_t fusions = 0;
    for (size_t tensor = 0; tensor < 2; ++tensor) {
        BridgeAllocator allocator = {0};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.budget.max_conversion_depth = 0;
        config.allocator = (MeshAllocator){&allocator, bridge_alloc, bridge_realloc, bridge_free};
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *component = tensor ? import(ctx, "function.tt@1", &tt, sizeof tt)
                                      : import(ctx, "function.cp@1", &cp, sizeof cp);
        const MeshValue *raw[] = {component};
        for (size_t i = 0; i < sizeof raw_requests / sizeof *raw_requests; ++i) {
            MeshValue *value = NULL;
            const char *pin = raw_pins[tensor][i];
            assert(mesh_call_specialist(ctx, pin, &raw_requests[i], raw, 1, &policy, &value) == MESH_OK);
            check_exact_field_vector(ctx, value, raw_expected[i], raw_lengths[i]);
            mesh_value_release(value);
            printf("registration_oracle %s inputs=3 domain=3 case=signed-dense-field-layout checks=%zu\n",
                   pin, raw_lengths[i]);
        }
        const MeshStructuredFieldInput field = {component_id, component};
        MeshValue *wrapper = import(ctx, "field.cp_or_tt@1", &field, sizeof field);
        for (size_t labelled = 0; labelled < 2; ++labelled) {
            const MeshValue *input[] = {labelled ? wrapper : component};
            MeshGraph *graph = NULL;
            MeshNodeId source, projected[2], outputs[3];
            assert(mesh_graph_create(ctx, &graph) == MESH_OK);
            assert(mesh_graph_input(graph, 0, &source) == MESH_OK);
            for (size_t i = 0; i < 2; ++i) {
                const MeshAttr select[] = {
                    {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axes + 1 - i, 1}},
                    {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = component_id},
                };
                const MeshAttr range[] = {
                    {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {start[i], 2}},
                    {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {extent[i], 2}},
                };
                const MeshRequest project = {"field.project", select, labelled + 1},
                                  tile = {"field.materialize_tile", range, 2};
                assert(mesh_graph_add(graph, &project, &source, 1, &projected[i]) == MESH_OK);
                assert(mesh_graph_add(graph, &tile, &projected[i], 1, &outputs[i]) == MESH_OK);
            }
            outputs[2] = projected[0];
            for (size_t observed = 0; observed < 2; ++observed) {
                const size_t n = 2 + observed;
                assert(mesh_graph_set_outputs(graph, outputs, n) == MESH_OK);
                const size_t before_plan = allocator.calls;
                MeshPlan *plan = NULL;
                assert(mesh_plan_compile(ctx, graph, input, 1, &policy, &plan) == MESH_OK);
                const size_t plan_calls = allocator.calls - before_plan;
                assert(plan_calls > 0);
                MeshBlob explain = {0};
                assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
                size_t selected = 0;
                for (const char *at = explain.data; (at = strstr(at, "fusion=F06")); at += strlen("fusion=F06"))
                    ++selected;
                assert(selected <= 2 - observed);
                if (!labelled && !observed) assert(selected > 0);
                fusions += selected;
                if (observed) assert(strstr(explain.data, "reason=intermediate_observed\n"));
                mesh_blob_release(ctx, &explain);
                for (size_t fault = 1; fault <= plan_calls; ++fault) {
                    const MeshAccounting before = mesh_context_usage(ctx);
                    const size_t live = allocator.live;
                    allocator.fail_at = allocator.calls + fault;
                    MeshPlan *untouched = plan;
                    const MeshApiStatus status = mesh_plan_compile(ctx, graph, input, 1, &policy, &untouched);
                    allocator.fail_at = 0;
                    const MeshAccounting after = mesh_context_usage(ctx);
                    assert(status == MESH_NOMEM && untouched == plan && allocator.live == live);
                    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
                           after.charged_work >= before.charged_work);
                }
                *planning_faults += plan_calls;

                MeshValue *values[3] = {0};
                const size_t before_run = allocator.calls;
                assert(mesh_plan_run(ctx, plan, input, 1, values, n) == MESH_OK);
                const size_t run_calls = allocator.calls - before_run;
                assert(run_calls > 0);
                check_exact_field_vector(ctx, values[0], first_tile, 2);
                check_exact_field_vector(ctx, values[1], second_tile, 4);
                if (observed) {
                    const MeshAttr range[] = {
                        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {start[2], 2}},
                        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {extent[2], 2}},
                    };
                    const MeshRequest tile = {"field.materialize_tile", range, 2};
                    const MeshValue *input_projection[] = {values[2]};
                    MeshValue *full = NULL;
                    assert(mesh_call(ctx, &tile, input_projection, 1, &policy, &full) == MESH_OK);
                    check_exact_field_vector(ctx, full, first_full, 4);
                    mesh_value_release(full);
                }
                for (size_t i = 0; i < n; ++i) mesh_value_release(values[i]);
                for (size_t fault = 1; fault <= run_calls; ++fault) {
                    const MeshAccounting before = mesh_context_usage(ctx);
                    const size_t live = allocator.live;
                    allocator.fail_at = allocator.calls + fault;
                    MeshValue *unchanged[] = {component, wrapper, component};
                    const MeshApiStatus status = mesh_plan_run(ctx, plan, input, 1, unchanged, n);
                    check_bridge_fault(ctx, &allocator, live, before, status, unchanged[0], component, "F06 multi-output");
                    assert(unchanged[1] == wrapper && unchanged[2] == component);
                    if (fault == run_calls) assert(mesh_context_usage(ctx).charged_work > before.charged_work);
                }
                *execution_faults += run_calls;
                mesh_plan_release(plan);
            }
            mesh_graph_release(graph);
        }
        mesh_value_release(wrapper);
        mesh_value_release(component);
        assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    }
    return fusions;
}

int main(void)
{
    check_stencil_bridge(MESH_BOUNDARY_ZERO);
    check_stencil_bridge(MESH_BOUNDARY_PERIODIC);
    check_stencil_caps();
    check_interval_stencil_bridge();
    check_stencil_rank(MESH_BOUNDARY_ZERO, 5);
    check_stencil_rank(MESH_BOUNDARY_ZERO, 6);
    check_stencil_rank(MESH_BOUNDARY_PERIODIC, 5);
    check_stencil_rank(MESH_BOUNDARY_PERIODIC, 6);
    printf("registration_oracle B11.grid.kronecker.v1 inputs=4 domain=4 case=dense-stencil-action-and-trace checks=%d\n",
           2 * (GRID_CELLS * GRID_CELLS + 1));
    printf("registration_oracle S47.grid.cp.v1 inputs=4,4 domain=4 case=dense-stencil-action checks=%d\n",
           2 * GRID_CELLS * (GRID_CELLS + 1));
    printf("registration_oracle S47.grid.tt.v1 inputs=4,4 domain=4 case=dense-stencil-action checks=%d\n",
           2 * GRID_CELLS * (GRID_CELLS + 1));
    puts("registration_oracle S47.grid.rayleigh.v1 inputs=4,4 domain=4 case=dense-rayleigh-quotient checks=2");
    const size_t s47_faults = check_stencil_operator_faults();
    printf("S47 and B11 passed 32 adjacent work/live cap pairs (%zu refusals at the call).\n",
           check_grid_envelopes(bounded_stencil_call, 4));
    check_filter_tap_cap();
    printf("S48 and B10 passed 40 adjacent work/live cap pairs (%zu refusals at the call).\n",
           check_grid_envelopes(bounded_filter_call, 5));
    size_t s48_faults = 0;
    for (size_t periodic = 0; periodic < 2; ++periodic)
        for (size_t empty = 0; empty < 2; ++empty)
            for (size_t interval = 0; interval < 2; ++interval)
                s48_faults += check_filter_support(periodic ? MESH_BOUNDARY_PERIODIC : MESH_BOUNDARY_ZERO,
                                                   empty != 0, interval != 0);
    const MeshDomain filter_domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
    for (size_t i = 0; i < sizeof filter_domains / sizeof *filter_domains; ++i) {
        const int domain = (int)filter_domains[i];
        printf("registration_oracle S48.filter.cp.v1 inputs=%d,%d domain=%d case=dense-filter-and-sum checks=%d\n",
               domain, domain, domain, 4 * (FILTER_CELLS + 1));
        printf("registration_oracle S48.filter.field.v1 inputs=%d,%d domain=%d case=dense-filter-and-sum checks=%d\n",
               domain, domain, domain, 4 * (FILTER_CELLS + 1));
        printf("registration_oracle S48.field.eval.v1 inputs=%d domain=%d case=dense-filter-values checks=%d\n",
               domain, domain, 8 * FILTER_CELLS);
        printf("registration_oracle S48.field.sum.v1 inputs=%d domain=%d case=dense-filter-total checks=8\n",
               domain, domain);
    }
    check_separable_field_bridge();
    const size_t b11_faults = check_stencil_allocation_failures();
    size_t b10_faults = 0, b15_faults = 0, s49_faults = 0;
    check_field_allocation_failures(&b10_faults, &b15_faults, &s49_faults);
    size_t f06_planning = 0, f06_execution = 0;
    const size_t f06_fusions = check_multi_output_projected_tiles(&f06_planning, &f06_execution);
    printf("F06 multi-output plans selected %zu fusions and passed %zu planning and %zu execution allocation failures.\n",
           f06_fusions, f06_planning, f06_execution);
    printf("Grid and field bridges passed %zu B10, %zu B11 and %zu B15 allocation failures.\n",
           b10_faults, b11_faults, b15_faults);
    printf("Grid and field operations passed %zu S47, %zu S48 and %zu S49 allocation failures.\n",
           s47_faults, s48_faults, s49_faults);
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX / 16;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const uint64_t ids[] = {10, 11}, arities[] = {2, 2}, ranks[] = {1, 1, 1};
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput a = {.numerator = {1, 1, &one}}, b = {.numerator = {1, 1, &two}},
                          c = {.numerator = {1, 1, &three}}, d = {.numerator = {1, 1, &four}},
                          m = {.numerator = {-1, 1, &one}};
    const MeshNumberInput factors[] = {a, a, a, a}, stencil[] = {m, b, m};
    const int64_t offsets[] = {-1, 0, 1};
    const MeshGridKernelAxis axes[] = {
        {ids[0], 2, 3, offsets, stencil, a},
        {ids[1], 2, 3, offsets, stencil, a},
    };
    const MeshGridKernelInput info = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, axes};
    MeshValue *L = import(ctx, "linear.grid_stencil@1", &info, sizeof info);
    const MeshCpInput basis = {MESH_DOMAIN_Q, ids, arities, 2, 1, factors, 4};
    MeshValue *cp = import(ctx, "function.cp@1", &basis, sizeof basis);
    MeshValue *acted = call(ctx, "linear.apply", NULL, L, cp);
    check(ctx, call(ctx, "function.sum", NULL, acted, NULL), 8);
    check(ctx, call(ctx, "linear.rayleigh", NULL, L, cp), 2);
    const uint64_t pt[] = {0, 1};
    const MeshAttr coords = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pt, 2}};
    check(ctx, call(ctx, "function.evaluate", &coords, acted, NULL), 2);
    MeshValue *kron = call(ctx, "linear.to_kronecker", NULL, L, NULL);
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const MeshValue *apply_args[] = {kron, cp};
    MeshValue *applied = NULL;
    assert(mesh_call_specialist(ctx, "S17", &apply, apply_args, 2, NULL, &applied) == MESH_OK);
    check(ctx, call(ctx, "function.sum", NULL, applied, NULL), 8);
    const MeshRequest trace = {.operation_id = "linear.trace"};
    const MeshValue *grid_input[] = {L};
    MeshValue *trace_result = NULL;
    assert(mesh_call_specialist(ctx, "S17", &trace, grid_input, 1, NULL, &trace_result) == MESH_NO_ROUTE);
    assert(!trace_result);
    check(ctx, call(ctx, "linear.trace", NULL, L, NULL), 16);
    check(ctx, call(ctx, "linear.trace", NULL, kron, NULL), 16);
    mesh_value_release(applied);
    mesh_value_release(kron);
    mesh_value_release(acted);

    const MeshTtInput input_tt = {MESH_DOMAIN_Q, ids, arities, ranks, 2, factors, 4};
    MeshValue *tt = import(ctx, "function.tt@1", &input_tt, sizeof input_tt);
    MeshValue *out_tt = call(ctx, "linear.apply", NULL, L, tt);
    check(ctx, call(ctx, "function.sum", NULL, out_tt, NULL), 8);
    mesh_value_release(out_tt);
    mesh_value_release(tt);
    mesh_value_release(L);
    mesh_value_release(cp);

    const MeshNumberInput image_factors[] = {a, b, c, d}, taps[] = {a, a};
    const int64_t causal[] = {0, 1};
    const MeshGridKernelAxis k_axes[] = {
        {ids[0], 2, 2, causal, taps, a},
        {ids[1], 2, 2, causal, taps, a},
    };
    const MeshGridKernelInput filter = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, k_axes};
    MeshValue *kernel = import(ctx, "signal.separable_kernel@1", &filter, sizeof filter);
    const MeshCpInput image = {MESH_DOMAIN_Q, ids, arities, 2, 1, image_factors, 4};
    MeshValue *source = import(ctx, "function.cp@1", &image, sizeof image);
    const MeshSeparableFieldInput wrapper = {source};
    MeshValue *field = import(ctx, "field.separable_discrete@1", &wrapper, sizeof wrapper);
    MeshValue *filtered = call(ctx, "signal.filter", NULL, kernel, field);
    const uint64_t j[] = {1, 1};
    const MeshAttr point = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {j, 2}};
    check(ctx, call(ctx, "function.evaluate", &point, filtered, NULL), 21);
    check(ctx, call(ctx, "function.sum", NULL, filtered, NULL), 40);
    MeshValue *alias = call(ctx, "convert.cp", NULL, filtered, NULL);
    check(ctx, call(ctx, "function.evaluate", &point, alias, NULL), 21);
    mesh_value_release(alias);
    const MeshGridKernelInput cyclic = {MESH_DOMAIN_Q, MESH_BOUNDARY_PERIODIC, 2, k_axes};
    MeshValue *periodic = import(ctx, "signal.separable_kernel@1", &cyclic, sizeof cyclic);
    MeshValue *wrapped = call(ctx, "signal.filter", NULL, periodic, field);
    check(ctx, call(ctx, "function.evaluate", &point, wrapped, NULL), 21);
    check(ctx, call(ctx, "function.sum", NULL, wrapped, NULL), 84);
    mesh_value_release(wrapped);
    mesh_value_release(periodic);
    mesh_value_release(filtered);
    mesh_value_release(field);
    mesh_value_release(source);
    mesh_value_release(kernel);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("g4 grid and filters: ok");
}
