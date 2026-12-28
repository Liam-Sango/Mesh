/* A sparse polynomial, its Walsh expansion and a dense table on the same cube.
 * Dense neighbors and independent bit flips supply the spectral oracles. */
#include "harness/timing.h"
#include <mesh/formats/symbolic.h>
#include <mesh/formats/discrete.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MEAN = 5, MAX_AXES = 6, MAX_POINTS = 1 << MAX_AXES };
typedef enum {
    POINT, ADD, PRODUCT, PARTIAL, EXPECTATION, INTEGRAL, CONVERT, CP,
    WALSH_POINT, WALSH_PRODUCT, TOTAL, INNER, LAPLACIAN, INVERSE, NOISE, PULLBACK, REVERSE
} Action;

typedef struct {
    const char *pin, *operation;
    Action action;
} Job;

static const Job jobs[] = {
    {"S23.boolean.evaluate.v1", "function.evaluate", POINT},
    {"S23.boolean.add.v1", "function.add", ADD},
    {"S23.boolean.multiply.v1", "function.multiply", PRODUCT},
    {"S23.boolean.partial.v1", "calculus.partial", PARTIAL},
    {"S23.boolean.expectation.v1", "distribution.expectation", EXPECTATION},
    {"S23.boolean.box_integral.v1", "calculus.box_integral", INTEGRAL},
    {"B07.boolean.walsh.v1", "convert.walsh", CONVERT},
    {"B09.boolean.cp.v1", "convert.cp", CP},
    {"S24.walsh.evaluate.v1", "function.evaluate", WALSH_POINT},
    {"S24.walsh.multiply.v1", "function.multiply", WALSH_PRODUCT},
    {"S24.walsh.sum.v1", "function.sum", TOTAL},
    {"S24.walsh.inner_mean.v1", "function.inner_mean", INNER},
    {"S24.walsh.laplacian.v1", "spectral.hypercube_laplacian", LAPLACIAN},
    {"S24.walsh.inverse.v1", "spectral.hypercube_inverse", INVERSE},
    {"S24.walsh.noise.v1", "spectral.noise", NOISE},
    {"S24.walsh.pullback.v1", "function.pullback", PULLBACK},
    {"B08.walsh.boolean.v1", "convert.polynomial_boolean", REVERSE}
};

static void require(bool passed, const char *message)
{
    if (!passed) {
        fprintf(stderr, "spectral grid: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static int64_t evaluate(MeshContext *ctx, const MeshValue *value, size_t n, size_t word)
{
    uint64_t indices[MAX_AXES];
    for (size_t i = 0; i < n; ++i) indices[i] = (word >> i) & 1;
    const MeshAttr attr = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {indices, n}}};
    MeshRequest request = {"function.evaluate", &attr, 1};
    MeshValue *result = NULL;
    int64_t x;
    require(mesh_call(ctx, &request, &value, 1, NULL, &result) == MESH_OK, "evaluate result");
    require(mesh_value_get_i64(ctx, result, &x) == MESH_OK, "read point");
    mesh_value_release(result);
    return x;
}

static bool scalar(Action a)
{
    return a == POINT || a == WALSH_POINT || a == EXPECTATION || a == INTEGRAL || a == TOTAL || a == INNER;
}

/* Construct f from signed first- and second-order contrasts. Only the inverse
 * uses a centered input.
 * Scale by four so inverse Laplacian and half-noise still have integral values. */
static int64_t contrast(size_t n, size_t x)
{
    int64_t y = MEAN;
    for (size_t i = 0; i < n; ++i) {
        const int64_t a = (x >> i) & 1 ? -1 : 1;
        y += 4 * a * (int64_t)(i + 1);
        if (i) y -= 4 * a * (((x >> (i - 1)) & 1) ? -1 : 1);
    }
    return y;
}

/* In-place signed butterfly transform. Applying it twice multiplies
 * a vector by its length. All divisions are exact on the fixture. */
static void walsh(int64_t *v, size_t length)
{
    for (size_t stride = 1; stride < length; stride *= 2)
        for (size_t j = 0; j < length; ++j) {
            if (j & stride) continue;
            const int64_t left = v[j], right = v[j + stride];
            v[j] = left + right;
            v[j + stride] = left - right;
        }
}

static void subsets(int64_t *v, size_t length, int sign)
{
    for (size_t stride = 1; stride < length; stride *= 2)
        for (size_t j = 0; j < length; ++j)
            if (j & stride) v[j] += sign * v[j ^ stride];
}

static void dense(Action a, size_t n, const int64_t *table, int64_t *out)
{
    const size_t length = (size_t)1 << n;
    if (a == CONVERT || a == REVERSE || a == CP || a == INVERSE) {
        memcpy(out, table, length * sizeof *out);
        if (a == REVERSE) {
            subsets(out, length, -1);
        } else if (a != CP) {
            walsh(out, length);
            for (size_t j = 0; j < length; ++j) out[j] /= (int64_t)length;
            if (a == INVERSE) {
                out[0] = 0;
                for (size_t j = 1; j < length; ++j) {
                    int degree = 0;
                    for (size_t m = j; m; m >>= 1) degree += (int)(m & 1);
                    out[j] /= 2 * degree;
                }
                walsh(out, length);
            }
        }
        return;
    }
    if (a == POINT || a == WALSH_POINT) {
        out[0] = table[length / 2 + 1];
        return;
    }
    if (scalar(a)) {
        int64_t sum = 0;
        for (size_t x = 0; x < length; ++x)
            sum += a == INNER ? table[x] * table[x] : table[x];
        out[0] = a == TOTAL ? sum : sum / (int64_t)length;
        return;
    }
    for (size_t x = 0; x < length; ++x) {
        int64_t y = 0;
        switch (a) {
        case PRODUCT: case WALSH_PRODUCT: y = table[x] * table[x]; break;
        case ADD: y = 2 * table[x]; break;
        case PARTIAL: y = table[x | 1] - table[x & ~(size_t)1]; break;
        case LAPLACIAN:
            for (size_t i = 0; i < n; ++i) y += table[x] - table[x ^ ((size_t)1 << i)];
            break;
        case NOISE:
            for (size_t z = 0; z < length; ++z) {
                int64_t weight = 1;
                for (size_t i = 0; i < n; ++i)
                    if (!(((x ^ z) >> i) & 1)) weight *= 3;
                y += weight * table[z];
            }
            y /= (int64_t)(length * length);
            break;
        case PULLBACK: y = table[x ^ 1]; break;
        default: abort();
        }
        out[x] = y;
    }
}

static void reference(const Job *job, const char *scale, size_t n, const int64_t *table, int64_t *expected)
{
    int64_t actual[MAX_POINTS] = {0};
    const size_t length = scalar(job->action) ? 1 : (size_t)1 << n;
    dense(job->action, n, table, expected);
    if (job->action == INVERSE) {
        dense(LAPLACIAN, n, expected, actual);
        for (size_t x = 0; x < length; ++x)
            require(actual[x] == table[x] - MEAN, "inverse fails Laplacian identity");
    }
    uint64_t elapsed[BENCH_TIMING_REPS];
    BenchWindow windows[BENCH_TIMING_REPS];
    size_t batch = 1;
    for (int rep = -1; rep < BENCH_TIMING_REPS;) {
        const uint64_t start = bench_time_ns();
        for (size_t k = 0; k < batch; ++k) {
            dense(job->action, n, table, actual);
            BENCH_KEEP(actual);
        }
        const uint64_t end = bench_time_ns();
        const uint64_t delta = end - start;
        require(!memcmp(actual, expected, length * sizeof *actual), "unstable reference");
        const size_t next = bench_timing_batch(batch, delta);
        if (rep < 0 && next != batch) {
            batch = next;
            continue;
        }
        if (rep >= 0) {
            elapsed[rep] = delta;
            windows[rep] = (BenchWindow){start, end};
        }
        ++rep;
    }
    grid_timing_windows(job->pin, windows);
    GRID_CAPACITY(job->pin, scale, length * sizeof *actual,
                  dense(job->action, n, table, actual); BENCH_KEEP(actual));
    printf("mesh_reference {\"pin\":\"%s\",\"scale\":\"%s\",\"axis\":\"axes\",\"size\":%zu,"
           "\"method\":\"dense_cube_%s\",\"scope\":\"%s\",\"entries_checked\":%zu,\"reference_bytes\":%zu,\"elapsed_ns\":[",
           job->pin, scale, n, job->operation,
           job->action == INVERSE ? "dense_walsh_laplacian_solve" :
           job->action == CONVERT ? "dense_walsh_transform" :
           job->action == REVERSE ? "dense_subset_inversion" :
           job->action == CP ? "dense_equivalent_copy" : "dense_observation", length,
           length * sizeof *actual);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i) printf("%s%" PRIu64, i ? "," : "", elapsed[i]);
    printf("],\"iterations\":[");
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i) printf("%s%zu", i ? "," : "", batch);
    puts("]}");
    if (job->action == CONVERT) walsh(expected, length);
    if (job->action == REVERSE) subsets(expected, length, 1);
    if (job->action == CONVERT || job->action == REVERSE)
        require(!memcmp(expected, table, length * sizeof *expected), "basis round trip failed");
}

static void grid(size_t n, const char *scale)
{
    if (!grid_selected_scale(scale)) return;
#ifdef MESH_BENCH_PROBE
    mesh_bench_variant(scale);
#endif
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    require(mesh_context_create(&config, &ctx) == MESH_OK, "create context");
    uint64_t labels[MAX_AXES], rows[MAX_AXES], point[MAX_AXES], bias = 1;
    uint64_t one[MAX_AXES], two[MAX_AXES], zero[MAX_AXES] = {0};
    int64_t table[MAX_POINTS], coefficients[MAX_POINTS], expected[MAX_POINTS] = {0};
    MeshNumberInput values[MAX_POINTS];
    uint32_t words[MAX_POINTS];
    uint64_t masks[MAX_POINTS];
    const size_t length = (size_t)1 << n;
    for (size_t x = 0; x < length; ++x) table[x] = coefficients[x] = contrast(n, x);
    /* Möbius inversion supplies the independent sparse polynomial input. */
    for (size_t i = 0; i < n; ++i) {
        labels[i] = i;
        rows[i] = (size_t)1 << i;
        point[i] = ((length / 2 + 1) >> i) & 1;
        one[i] = 1;
        two[i] = 2;
        for (size_t x = 0; x < length; ++x)
            if (x & rows[i]) coefficients[x] -= coefficients[x ^ rows[i]];
    }
    size_t terms = 0;
    for (size_t x = 0; x < length; ++x) {
        int64_t c = coefficients[x];
        if (!c) continue;
        words[terms] = (uint32_t)(c < 0 ? -c : c);
        masks[terms] = x;
        values[terms] = (MeshNumberInput){.numerator = {c < 0 ? -1 : 1, 1, &words[terms]}};
        ++terms;
    }
    MeshSymbolicInput poly = {n, terms, labels, masks, values, MESH_DOMAIN_Q};
    MeshAffineGF2Input affine = {n, n, labels, labels, rows, &bias};
    MeshValue *input = NULL, *spectrum = NULL, *map = NULL;
    require(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &poly, sizeof poly, &input) == MESH_OK, "import polynomial");
    require(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &map) == MESH_OK, "import affine map");
    /* The constant Walsh coefficient must vanish for inversion. The importer
     * copied the shifted polynomial, so center a second copy before conversion. */
    require(masks[0] == 0 && words[0] > MEAN, "expected positive constant term");
    words[0] -= MEAN;
    MeshValue *centered = NULL, *inverse_input = NULL;
    require(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &poly, sizeof poly, &centered) == MESH_OK,
            "import centered polynomial");
    const MeshRequest convert = {"convert.walsh", NULL, 0};
    const MeshValue *centered_args[] = {centered};
    require(mesh_call(ctx, &convert, centered_args, 1, NULL, &inverse_input) == MESH_OK,
            "convert centered polynomial");
    mesh_value_release(centered);
    const MeshAttr indices = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {point, n}}};
    const MeshAttr axis = {"axis", MESH_ATTR_U64, {.u64 = 0}};
    const MeshAttr rho[] = {{"numerator", MESH_ATTR_I64, {.i64 = 1}},
                            {"denominator", MESH_ATTR_U64, {.u64 = 2}}};
    const MeshAttr probs[] = {{"numerators", MESH_ATTR_U64_LIST, {.u64_list = {one,n}}},
                              {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {two,n}}}};
    /* Signed endpoints use zigzag encoding. The upper endpoint +1 is encoded as 2. */
    const MeshAttr box[] = {{"lower_numerators", MESH_ATTR_U64_LIST, {.u64_list = {zero,n}}},
                            {"lower_denominators", MESH_ATTR_U64_LIST, {.u64_list = {one,n}}},
                            {"upper_numerators", MESH_ATTR_U64_LIST, {.u64_list = {two,n}}},
                            {"upper_denominators", MESH_ATTR_U64_LIST, {.u64_list = {one,n}}}};
    /* The forward conversion prepares the operand for the Walsh jobs. */
    bool need_spectrum = false;
    for (size_t j = 0; j < sizeof jobs / sizeof *jobs; ++j)
        if (jobs[j].action >= WALSH_POINT && jobs[j].action != INVERSE && grid_selected_pin(jobs[j].pin))
            need_spectrum = true;
    for (size_t j = 0; j < sizeof jobs / sizeof *jobs; ++j) {
        const Job *job = jobs + j;
        const Action a = job->action;
        const bool selected = grid_selected_pin(job->pin);
        if (!selected && !(a == CONVERT && need_spectrum)) continue;
        MeshRequest request = {job->operation, NULL, 0};
        if (a == POINT || a == WALSH_POINT) { request.attrs = &indices; request.attr_count = 1; }
        if (a == EXPECTATION) { request.attrs = probs; request.attr_count = 2; }
        if (a == INTEGRAL) { request.attrs = box; request.attr_count = 4; }
        if (a == PARTIAL) { request.attrs = &axis; request.attr_count = 1; }
        if (a == NOISE) { request.attrs = rho; request.attr_count = 2; }
        const MeshValue *f = a == INVERSE ? inverse_input : a >= WALSH_POINT ? spectrum : input;
        const MeshValue *args[] = {f, a == PULLBACK ? map : f};
        const size_t arity = a == PRODUCT || a == ADD || a == INNER || a == WALSH_PRODUCT || a == PULLBACK ? 2 : 1;
        MeshValue *result = NULL;
        MeshApiStatus status = mesh_call_specialist(ctx, job->pin, &request, args, arity, NULL, &result);
        if (status != MESH_OK) {
            fprintf(stderr, "%s: %s %s\n", job->pin, mesh_status_string(status), mesh_context_diagnostic(ctx).message);
            exit(2);
        }
        if (!selected) {
            spectrum = result;
            continue;
        }
        reference(job, scale, n, table, expected);
        MeshValueInfo info;
        require(mesh_value_describe(result, &info) == MESH_OK && info.guarantee == MESH_PRECISION_EXACT,
                "result precision");
        if (scalar(a)) {
            int64_t x;
            require(mesh_value_get_i64(ctx, result, &x) == MESH_OK && x == expected[0], "scalar mismatch");
        } else {
            const char *format = a == CP ? "function.cp@1" :
                                 a == CONVERT || (a >= WALSH_POINT && a != REVERSE) ? "function.walsh@1" :
                                 "polynomial.boolean_sparse@1";
            require(!strcmp(info.format_id, format), "result format");
            for (size_t x = 0; x < length; ++x) require(evaluate(ctx, result, n, x) == expected[x], "grid mismatch");
        }
        if (a == CONVERT) spectrum = result;
        else mesh_value_release(result);
    }
    mesh_value_release(inverse_input);
    mesh_value_release(spectrum);
    mesh_value_release(map);
    mesh_value_release(input);
    require(mesh_context_destroy(ctx) == MESH_OK, "destroy context");
}

int main(void)
{
    grid(2, "small");
    grid(4, "medium");
    grid(6, "large");
    return 0;
}
