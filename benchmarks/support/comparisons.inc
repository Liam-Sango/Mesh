#define _POSIX_C_SOURCE 200809L
#include <mesh/mesh.h>
#include <mesh/formats/arithmetic.h>
#include <mesh/formats/bounds.h>
#include <mesh/formats/dag.h>
#include <mesh/formats/discrete.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/polynomial.h>
#include <mesh/formats/process.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/simulation.h>
#include <mesh/formats/structured_numeric.h>
#include <mesh/formats/tensor.h>
#include <mesh/formats/vector.h>
#include <mesh/formats/structured_fields.h>
#include <mesh/formats/structured_discrete.h>
#include <mesh/formats/symbolic.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define CHECK(x)                                                                                           \
    do {                                                                                                   \
        MeshApiStatus s_ = (x);                                                                            \
        if (s_ != MESH_OK) {                                                                               \
            fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, __LINE__, #x, mesh_status_string(s_));            \
            exit(1);                                                                                       \
        }                                                                                                  \
    } while (0)
#define REPS 7
enum { CANONICAL_BYTES = 64 };
static volatile int64_t sink;
static double now(void)
{
#ifdef _WIN32
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / (double)f.QuadPart;
#elif defined(CLOCK_MONOTONIC)
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) {
        perror("clock_gettime");
        exit(1);
    }
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
#else
    return (double)clock() / CLOCKS_PER_SEC;
#endif
}
static int cmp(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}
static void report(const char *name, double *t)
{
    qsort(t, REPS, sizeof *t, cmp);
    printf(" %s_us=%.3f[%.3f,%.3f]", name, t[REPS / 2] * 1e6, t[0] * 1e6, t[REPS - 1] * 1e6);
}
static int64_t product_total(const int64_t *a, size_t n, size_t terms, size_t stride, size_t last)
{
    int64_t sum = 0;
    for (size_t r = 0; r < terms; r++) {
        int64_t p = 1;
        for (size_t i = 0; i < n; i++)
            p *= a[(r * n + i) * stride] + a[(r * n + i) * stride + last];
        sum += p;
    }
    return sum;
}

static int64_t product_enumeration(const int64_t *a, size_t n, size_t terms, size_t stride, size_t last)
{
    int64_t sum = 0;
    uint64_t count = UINT64_C(1) << n;
    for (uint64_t x = 0; x < count; x++)
        for (size_t r = 0; r < terms; r++) {
            int64_t p = 1;
            for (size_t i = 0; i < n; i++)
                p *= a[(r * n + i) * stride + ((x >> i) & 1) * last];
            sum += p;
        }
    return sum;
}

static int64_t cp_total(const void *a, size_t n, size_t rank)
{
    return product_total(a, n, rank, 2, 1);
}

static int64_t cp_enumeration(const void *a, size_t n, size_t rank)
{
    return product_enumeration(a, n, rank, 2, 1);
}

static int64_t kron_trace(const void *a, size_t n, size_t terms)
{
    return product_total(a, n, terms, 4, 3);
}

static int64_t kron_enumeration(const void *a, size_t n, size_t terms)
{
    return product_enumeration(a, n, terms, 4, 3);
}
typedef int64_t (*ScalarOracle)(const void *, size_t, size_t);

typedef struct {
    const char *description, *specialist;
    MeshRequest request;
    const void *fixture;
    size_t dimension, structure, input_bytes, byte_budget, baseline_scratch;
    double construction, import;
    ScalarOracle structured, enumerate;
    const char *enumeration_skip;
    uint64_t denominator;
} ScalarCase;

static void fraction_text(char text[CANONICAL_BYTES], int64_t numerator, uint64_t denominator)
{
    const uint64_t magnitude = numerator < 0 ? (uint64_t)(-(numerator + 1)) + 1 : (uint64_t)numerator;
    uint64_t gcd = denominator;
    for (uint64_t r = magnitude % gcd; r;) {
        const uint64_t next = gcd % r;
        gcd = r;
        r = next;
    }
    denominator /= gcd;
    const char *sign = numerator < 0 ? "-" : "";
    if (denominator > 1)
        snprintf(text, CANONICAL_BYTES, "%s%" PRIu64 "/%" PRIu64, sign, magnitude / gcd, denominator);
    else
        snprintf(text, CANONICAL_BYTES, "%s%" PRIu64, sign, magnitude / gcd);
}

static void compare_scalar_inputs(MeshContext *ctx, const MeshValue *const *args, size_t count,
                                  const ScalarCase *sample)
{
    const size_t n = sample->dimension;
    const void *data = sample->fixture;
    MeshAccounting u = mesh_context_usage(ctx);
    size_t import_work = u.charged_work;
    size_t stored_bytes = 0;
    MeshNodeId inputs[3], out;
    if (count > sizeof inputs / sizeof *inputs)
        exit(1);
    const MeshRequest *req = &sample->request;
    MeshGraph *g = NULL;
    MeshPlan *plan = NULL;
    double t0 = now();
    CHECK(mesh_graph_create(ctx, &g));
    for (size_t i = 0; i < count; ++i)
        CHECK(mesh_graph_input(g, i, &inputs[i]));
    CHECK(mesh_graph_add(g, req, inputs, count, &out));
    CHECK(mesh_graph_set_outputs(g, &out, 1));
    CHECK(mesh_plan_compile(ctx, g, args, count, NULL, &plan));
    double planning = now() - t0;
    size_t planning_work = mesh_context_usage(ctx).charged_work - import_work;
    for (size_t i = 0; i < count; ++i) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(args[i], &info));
        stored_bytes += info.stored_bytes;
    }
    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    printf("route=%s\n", (const char *)explain.data);
    mesh_blob_release(ctx, &explain);
    const int64_t expected = sample->structured(data, n, sample->structure);
    char text[CANONICAL_BYTES], output[40];
    if (sample->denominator) {
        fraction_text(text, expected, sample->denominator);
        snprintf(output, sizeof output, "canonical-rational:%zu", strlen(text));
    } else {
        snprintf(text, sizeof text, "%" PRId64, expected);
        snprintf(output, sizeof output, "i64:8");
    }
    double conventional[REPS], explicit_t[REPS], calls[3][REPS], decode[3][REPS];
    double conventional_decode[REPS], explicit_decode[REPS];
    size_t work[3] = {0};
    for (int k = 0; k < REPS; k++) {
        char baseline_text[CANONICAL_BYTES];
        t0 = now();
        int64_t z = sample->structured(data, n, sample->structure);
        conventional[k] = now() - t0;
        sink = z;
        if (z != expected)
            exit(2);
        if (sample->denominator) {
            t0 = now();
            fraction_text(baseline_text, z, sample->denominator);
            conventional_decode[k] = now() - t0;
            if (strcmp(baseline_text, text))
                exit(2);
        }
        if (sample->enumerate) {
            t0 = now();
            z = sample->enumerate(data, n, sample->structure);
            explicit_t[k] = now() - t0;
            sink = z;
            if (z != expected) {
                fprintf(stderr, "explicit mismatch\n");
                exit(2);
            }
            if (sample->denominator) {
                t0 = now();
                fraction_text(baseline_text, z, sample->denominator);
                explicit_decode[k] = now() - t0;
                if (strcmp(baseline_text, text))
                    exit(2);
            }
        }
        for (size_t method = 0; method < 3; ++method) {
            MeshValue *result = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            t0 = now();
            if (method == 0) CHECK(mesh_call_specialist(ctx, sample->specialist, req, args, count, NULL, &result));
            else if (method == 1) CHECK(mesh_call(ctx, req, args, count, NULL, &result));
            else CHECK(mesh_plan_run(ctx, plan, args, count, &result, 1));
            calls[method][k] = now() - t0;
            work[method] = mesh_context_usage(ctx).charged_work - before;
            t0 = now();
            if (sample->denominator) {
                MeshBlob blob = {0};
                CHECK(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &blob));
                decode[method][k] = now() - t0;
                if (blob.size != strlen(text) || memcmp(blob.data, text, blob.size))
                    exit(2);
                mesh_blob_release(ctx, &blob);
            } else {
                CHECK(mesh_value_get_i64(ctx, result, &z));
                decode[method][k] = now() - t0;
                if (z != expected)
                    exit(2);
            }
            mesh_value_release(result);
        }
    }
    u = mesh_context_usage(ctx);
    printf("%s input_bytes=%zu stored_bytes=%zu "
           "peak_bytes=%zu output=%s result=%s construction_us=%.3f import_us=%.3f plan_us=%.3f "
           "import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu",
           sample->description, sample->input_bytes, stored_bytes, u.peak_bytes, output, text,
           sample->construction * 1e6, sample->import * 1e6,
           planning * 1e6, import_work, planning_work, work[0], work[1], work[2]);
    if (sample->byte_budget) {
        const size_t baseline_bytes = sample->baseline_scratch + (sample->denominator ? CANONICAL_BYTES : 0);
        if (u.peak_bytes > sample->byte_budget - sample->input_bytes ||
            baseline_bytes > sample->byte_budget - sample->input_bytes)
            exit(2);
        printf(" cap_bytes=%zu baseline_payload_bytes=%zu", sample->byte_budget,
               sample->input_bytes + baseline_bytes);
    }
    report("structured", conventional);
    if (sample->denominator)
        report("structured_decode", conventional_decode);
    if (sample->enumerate) {
        report("enumeration", explicit_t);
        if (sample->denominator)
            report("enumeration_decode", explicit_decode);
    } else if (sample->enumeration_skip)
        printf(" enumeration=%s", sample->enumeration_skip);
    else
        printf(" enumeration=not_run_analytic_2^%zu", n);
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *exports[] = {"direct_decode", "routed_decode", "reuse_decode"};
    for (size_t method = 0; method < 3; ++method) {
        report(methods[method], calls[method]);
        report(exports[method], decode[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_graph_release(g);
}

static void compare_scalar(MeshContext *ctx, MeshValue *value, const ScalarCase *sample)
{
    const MeshValue *args[] = {value};
    compare_scalar_inputs(ctx, args, 1, sample);
}

static void cp_case(size_t n, size_t rank, unsigned width, unsigned seed)
{
    uint64_t axes[32], arities[32];
    int64_t a[32 * 4 * 2];
    uint32_t state = seed;
    double t0 = now();
    for (size_t i = 0; i < n; i++) {
        axes[i] = i;
        arities[i] = 2;
    }
    for (size_t i = 0; i < rank * n * 2; i++) {
        state = state * 1664525u + 1013904223u;
        a[i] = (i % 2 == 0) ? 1 : (int64_t)((state >> 24) & 1);
    }
    /* Increase coefficient width without exponential overflow: only first axis. */
    for (size_t r = 0; r < rank; r++)
        a[r * n * 2] *= (int64_t)(UINT64_C(1) << (width - 1));
    double construction = now() - t0;
    MeshConfig cfg = mesh_config_default();
    /* One context charges all 21 calls. At 32 axes they need almost the
     * full i386 work counter even though every individual call fits. */
    cfg.budget.work_units = SIZE_MAX <= UINT32_MAX ? SIZE_MAX : SIZE_MAX / 4;
    cfg.budget.live_bytes = 256 * 1024 * 1024;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&cfg, &ctx));
    MeshCpI64Input in = {axes, arities, n, rank, a, rank * n * 2};
    MeshValue *v = NULL;
    t0 = now();
    CHECK(mesh_value_import(ctx, "function.cp@1", &in, sizeof in, &v));
    double import = now() - t0;
    char description[160];
    snprintf(description, sizeof description, "cp n=%zu rank=%zu width=%u seed=%u logical=2^%zu",
             n, rank, width, seed, n);
    const ScalarCase sample = {description, "S15", {"function.sum", NULL, 0}, a, n, rank,
                            rank * n * 2 * sizeof(int64_t) + 2 * n * sizeof(uint64_t),
                            0, 0, construction, import, cp_total, n <= 16 ? cp_enumeration : NULL, NULL, 0};
    compare_scalar(ctx, v, &sample);
    mesh_value_release(v);
    CHECK(mesh_context_destroy(ctx));
}

static int64_t grouped_total(const void *fixture, size_t axes, size_t count)
{
    const int64_t *groups = fixture;
    (void)axes;
    int64_t result = 1;
    for (size_t g = 0; g < count; ++g) {
        int64_t power = groups[3 * g + 1] + groups[3 * g + 2];
        for (int64_t repeats = groups[3 * g]; repeats;) {
            if (repeats & 1)
                result *= power;
            repeats >>= 1;
            if (repeats)
                power *= power;
        }
    }
    return result;
}

static int64_t grouped_enumeration(const void *fixture, size_t axes, size_t count)
{
    const int64_t *groups = fixture;
    int64_t sum = 0;
    const uint64_t limit = UINT64_C(1) << axes;
    for (uint64_t assignment = 0; assignment < limit; ++assignment) {
        uint64_t bits = assignment;
        int64_t product = 1;
        for (size_t g = 0; product && g < count; ++g)
            for (int64_t i = 0; product && i < groups[3 * g]; ++i) {
                product *= groups[3 * g + 1 + (bits & 1)];
                bits >>= 1;
            }
        sum += product;
    }
    return sum;
}

enum { GROUPS_MAX = 4, GROUPED_BYTES = 8 * 1024 * 1024 };

static void grouped_case(size_t n, size_t groups, unsigned width, uint32_t seed)
{
    MeshAxisGroup axes[GROUPS_MAX];
    int64_t factors[2 * GROUPS_MAX], reference[3 * GROUPS_MAX];
    const size_t expanded = n - groups + 1;
    const int64_t scale = INT64_C(1) << (width - 1);
    uint32_t state = seed;
    const double start = now();
    size_t first = 0;
    for (size_t g = 0; g < groups; ++g) {
        /* One width-bearing axis and ordinary small groups keep the total
           in i64. The final repeated group has one feasible coordinate. */
        const size_t repeats = g + 1 == groups ? expanded : 1;
        axes[g] = (MeshAxisGroup){first, repeats, 2};
        first += repeats;
        state = state * UINT32_C(1664525) + UINT32_C(1013904223);
        int64_t left = g ? 1 : scale, right = g + 1 == groups ? 0 : (state >> 31);
        if (state & UINT32_C(0x10000)) {
            const int64_t saved = left;
            left = right;
            right = saved;
        }
        factors[2 * g] = left;
        factors[2 * g + 1] = right;
        reference[3 * g] = (int64_t)repeats;
        reference[3 * g + 1] = left;
        reference[3 * g + 2] = right;
    }
    const double construction = now() - start;
    const size_t input_bytes = groups * (sizeof(MeshAxisGroup) + 2 * sizeof(int64_t));
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 4;
    config.budget.live_bytes = GROUPED_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const MeshGroupedProductI64Input input = {axes, groups, factors, 2 * groups};
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "function.grouped_product@1", &input, sizeof input, &value));
    const double import = now() - import_start;
    char label[128];
    snprintf(label, sizeof label, "grouped_product n=%zu groups=%zu width=%u seed=%u logical=2^%zu",
             n, groups, width, (unsigned)seed, n);
    const ScalarCase sample = {label, "S16", {"function.sum", NULL, 0}, reference, n, groups,
                            input_bytes, GROUPED_BYTES, (3 * groups + 1) * sizeof(int64_t), construction, import,
                            grouped_total, n <= 16 ? grouped_enumeration : NULL, NULL, 0};
    compare_scalar(ctx, value, &sample);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

typedef struct {
    const int64_t *factors;
    const uint64_t *counts;
} GroupedPoint;

static int64_t grouped_point_power(const void *fixture, size_t n, size_t groups)
{
    (void)n;
    const GroupedPoint *point = fixture;
    int64_t result = 1;
    for (size_t i = 0; i < 2 * groups; ++i) {
        int64_t base = point->factors[i];
        for (uint64_t count = point->counts[i]; count;) {
            if (count & 1u)
                result *= base;
            count >>= 1;
            if (count)
                base *= base;
        }
    }
    return result;
}

static int64_t grouped_point_explicit(const void *fixture, size_t n, size_t groups)
{
    const GroupedPoint *point = fixture;
    int64_t *selected = malloc(n * sizeof *selected);
    if (!selected)
        exit(1);
    size_t at = 0;
    for (size_t i = 0; i < 2 * groups; ++i)
        for (uint64_t j = 0; j < point->counts[i]; ++j)
            selected[at++] = point->factors[i];
    if (at != n)
        exit(2);
    int64_t result = 1;
    for (size_t i = 0; i < n; ++i)
        result *= selected[i];
    free(selected);
    return result;
}

static void grouped_point_case(size_t n, size_t groups, unsigned width, uint32_t seed)
{
    MeshAxisGroup axes[GROUPS_MAX];
    int64_t factors[2 * GROUPS_MAX];
    uint64_t counts[2 * GROUPS_MAX];
    uint32_t state = seed;
    const double start = now();
    size_t first = 0;
    for (size_t g = 0; g < groups; ++g) {
        const size_t repeated = n / groups + (g < n % groups);
        axes[g] = (MeshAxisGroup){first, repeated, 2};
        first += repeated;
        state = state * UINT32_C(1664525) + UINT32_C(1013904223);
        factors[2 * g] = state & UINT32_C(0x10000) ? -1 : 1;
        factors[2 * g + 1] = INT64_C(1) << (width - 1);
        if (state & UINT32_C(0x08000))
            factors[2 * g + 1] = -factors[2 * g + 1];
        /* Select the width-bearing coefficient once so every i64 result fits. */
        counts[2 * g] = repeated - (g == 0);
        counts[2 * g + 1] = g == 0;
    }
    const double construction = now() - start;
    const size_t input_bytes = groups * (sizeof *axes + 2 * sizeof *factors + 2 * sizeof *counts);
    const bool bounded = n <= (GROUPED_BYTES - input_bytes) / sizeof(int64_t);
    const GroupedPoint point = {factors, counts};
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = GROUPED_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const MeshGroupedProductI64Input input = {axes, groups, factors, 2 * groups};
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "function.grouped_product@1", &input, sizeof input, &value));
    const double import = now() - import_start;
    const MeshAttr coordinates = {"counts", MESH_ATTR_U64_LIST, {.u64_list = {counts, 2 * groups}}};
    char label[192];
    snprintf(label, sizeof label, "grouped_point n=%zu groups=%zu width=%u seed=%u logical=2^%zu "
             "explicit_required_bytes=%" PRIu64, n, groups, width, (unsigned)seed, n,
             (uint64_t)n * sizeof(int64_t) + input_bytes);
    const ScalarCase sample = {label, "S16.grouped.evaluate_counts.v1", {"function.evaluate_counts", &coordinates, 1},
                               &point, n, groups, input_bytes, GROUPED_BYTES, bounded ? n * sizeof(int64_t) : 0,
                               construction, import, grouped_point_power, bounded ? grouped_point_explicit : NULL,
                               "materialized_point_exceeds_byte_cap", 0};
    compare_scalar(ctx, value, &sample);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

static void run_grouped_point_comparisons(void)
{
    const uint64_t dimensions[] = {4, 16, 64, 256, 4096, UINT64_C(1000000), UINT64_C(1000000000000)};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof dimensions / sizeof *dimensions; ++i)
            if (dimensions[i] <= SIZE_MAX)
                grouped_point_case((size_t)dimensions[i], 2, 1, seed);
        for (size_t groups = 1; groups <= GROUPS_MAX; groups *= 2)
            for (unsigned width = 1; width <= 9; width += 4)
                if (groups != 2 || width != 1)
                    grouped_point_case(16, groups, width, seed);
    }
}

enum { TENSOR_AXES = 48, TENSOR_RANK = 4, TENSOR_BYTES = 8 * 1024 * 1024 };

static uint32_t next_tensor_word(uint32_t *state)
{
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state >> 16;
}

static size_t tensor_cells(size_t n, size_t rank, size_t stride)
{
    return (2 * rank + (n - 2) * rank * rank) * stride;
}

/* Sum the local slices while contracting from the last core to the first.
 * The same transfer computes an MPO trace when the slices are diagonal. */
static int64_t tensor_total(const int64_t *coefficients, size_t n, size_t rank, size_t stride)
{
    int64_t tail[TENSOR_RANK] = {1};
    size_t offset = tensor_cells(n, rank, stride);
    for (size_t axis = n; axis-- > 0;) {
        const size_t left = axis ? rank : 1, right = axis + 1 < n ? rank : 1;
        int64_t next[TENSOR_RANK] = {0};
        offset -= left * stride * right;
        for (size_t l = 0; l < left; ++l)
            for (size_t r = 0; r < right; ++r) {
                const int64_t *row = coefficients + offset + l * stride * right + r;
                next[l] += (row[0] + row[(stride - 1) * right]) * tail[r];
            }
        memcpy(tail, next, sizeof tail);
    }
    return tail[0];
}

/* The seeded fixture has at most one nonzero successor per row and slice.
 * Explicitly evaluate the scalar for every assignment or diagonal index. */
static int64_t tensor_enumeration(const int64_t *coefficients, size_t n, size_t rank, size_t stride)
{
    int64_t sum = 0;
    const uint64_t limit = UINT64_C(1) << n;
    for (uint64_t assignment = 0; assignment < limit; ++assignment) {
        size_t offset = 0, previous = 0;
        int64_t value = 1;
        for (size_t axis = 0; value && axis < n; ++axis) {
            const size_t left = axis ? rank : 1, right = axis + 1 < n ? rank : 1;
            const size_t selected = ((assignment >> axis) & 1) * (stride - 1);
            const int64_t *row = coefficients + offset + (previous * stride + selected) * right;
            size_t successor = 0;
            while (successor < right && !row[successor])
                ++successor;
            value *= successor < right ? row[successor] : 0;
            previous = successor;
            offset += left * stride * right;
        }
        sum += value;
    }
    return sum;
}

static int64_t tt_total(const void *a, size_t n, size_t rank)
{
    return tensor_total(a, n, rank, 2);
}

static int64_t tt_enumeration(const void *a, size_t n, size_t rank)
{
    return tensor_enumeration(a, n, rank, 2);
}

static int64_t mpo_trace(const void *a, size_t n, size_t rank)
{
    return tensor_total(a, n, rank, 4);
}

static int64_t mpo_enumeration(const void *a, size_t n, size_t rank)
{
    return tensor_enumeration(a, n, rank, 4);
}

static void compact_operator_case(const char *specialist, size_t n, size_t rank, unsigned width, uint32_t seed)
{
    const bool kron = !strcmp(specialist, "S17"), tt = !strcmp(specialist, "S18");
    const size_t stride = tt ? 2 : 4;
    const size_t count = kron ? n * rank * 4 : tensor_cells(n, rank, stride);
    uint64_t axes[TENSOR_AXES], dims[TENSOR_AXES], ranks[TENSOR_AXES + 1];
    int64_t coeff[TENSOR_AXES * TENSOR_RANK * TENSOR_RANK * 4];
    const int64_t base = INT64_C(1) << (width - 1);
    uint32_t state = seed;
    double start = now();
    memset(coeff, 0, count * sizeof *coeff);
    for (size_t i = 0; i < n; ++i) {
        axes[i] = i;
        dims[i] = 2;
        ranks[i] = i ? rank : 1;
    }
    ranks[n] = 1;
    if (kron) {
        for (size_t term = 0; term < rank; ++term)
            for (size_t i = 0; i < n; ++i)
                for (size_t k = 0; k < 4; ++k) {
                    const uint32_t word = next_tensor_word(&state);
                    coeff[(term * n + i) * 4 + k] = k == 0 || (word & 7) ? (i ? 1 : base) : 0;
                }
    } else {
        size_t offset = 0;
        for (size_t i = 0; i < n; ++i) {
            const size_t left = (size_t)ranks[i], right = (size_t)ranks[i + 1];
            for (size_t l = 0; l < left; ++l)
                for (size_t k = 0; k < stride; ++k) {
                    const uint32_t word = next_tensor_word(&state);
                    if (!k || (word & 7))
                        coeff[offset + (l * stride + k) * right + ((word >> 3) % right)] = i ? 1 : base;
                }
            offset += left * stride * right;
        }
    }
    const double construction = now() - start;
    const size_t input_bytes = (2 * n + (kron ? 0 : n + 1)) * sizeof(uint64_t) + count * sizeof(int64_t);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 4;
    config.budget.live_bytes = TENSOR_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    start = now();
    if (kron) {
        const MeshKroneckerI64Input input = {axes, axes, dims, dims, n, rank, coeff, count};
        CHECK(mesh_value_import(ctx, "linear.kronecker_sum@1", &input, sizeof input, &value));
    } else if (tt) {
        const MeshTtI64Input input = {axes, dims, ranks, n, coeff, count};
        CHECK(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &value));
    } else {
        const MeshMpoI64Input input = {axes, axes, dims, dims, ranks, n, coeff, count};
        CHECK(mesh_value_import(ctx, "linear.mpo@1", &input, sizeof input, &value));
    }
    const double import = now() - start;
    char label[128];
    snprintf(label, sizeof label, "%s n=%zu %s=%zu width=%u seed=%u logical=2^%zu",
             kron ? "kronecker" : tt ? "tt" : "mpo", n, kron ? "terms" : "rank", rank,
             width, (unsigned)seed, tt ? n : 2 * n);
    const ScalarCase sample = {
        label, specialist, {tt ? "function.sum" : "linear.trace", NULL, 0}, coeff, n, rank,
        input_bytes, TENSOR_BYTES, (2 * TENSOR_RANK + 1) * sizeof(int64_t), construction, import,
        kron ? kron_trace : tt ? tt_total : mpo_trace,
        n <= 16 ? (kron ? kron_enumeration : tt ? tt_enumeration : mpo_enumeration) : NULL, NULL, 0,
    };
    compare_scalar(ctx, value, &sample);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

enum { FACTOR_AXES = 32, FACTOR_WINDOW = 4, FACTOR_ENTRIES = 1 << FACTOR_WINDOW,
       FACTOR_CASE_BYTES = 4 * 1024 * 1024 };

/* Carry the last window-1 bits forward as the state of a sliding-window sum. */
static int64_t factor_transfer(const void *fixture, size_t n, size_t window)
{
    const int64_t *weights = fixture;
    const size_t cells = (size_t)1 << window, mask = (cells / 2) - 1;
    int64_t state[FACTOR_ENTRIES / 2] = {0};
    for (size_t i = 0; i < cells; ++i)
        state[i & mask] += weights[i];
    for (size_t factor = 1; factor <= n - window; ++factor) {
        int64_t next[FACTOR_ENTRIES / 2] = {0};
        for (size_t i = 0; i < cells; ++i)
            next[i & mask] += state[i >> 1] * weights[factor * cells + i];
        for (size_t i = 0; i <= mask; ++i) state[i] = next[i];
    }
    int64_t total = 0;
    for (size_t i = 0; i <= mask; ++i) total += state[i];
    return total;
}

static int64_t factor_enumerate(const void *fixture, size_t n, size_t window)
{
    const int64_t *weights = fixture;
    const size_t cells = (size_t)1 << window;
    const uint64_t assignments = UINT64_C(1) << n;
    int64_t total = 0;
    for (uint64_t assignment = 0; assignment < assignments; ++assignment) {
        int64_t weight = 1;
        for (size_t start = 0; start <= n - window; ++start) {
            const size_t index = (size_t)(assignment >> (n - window - start)) & (cells - 1);
            weight *= weights[start * cells + index];
        }
        total += weight;
    }
    return total;
}

static void factor_case(size_t n, size_t window, unsigned width, uint32_t seed)
{
    uint64_t ids[FACTOR_AXES];
    size_t arities[FACTOR_AXES], order[FACTOR_AXES];
    MeshFactorInput factors[FACTOR_AXES];
    const size_t factor_count = n - window + 1, cells = (size_t)1 << window;
    MeshNumberInput numbers[FACTOR_AXES * FACTOR_ENTRIES];
    uint32_t limbs[FACTOR_AXES * FACTOR_ENTRIES], state = seed;
    int64_t weights[FACTOR_AXES * FACTOR_ENTRIES];
    const uint32_t base = UINT32_C(1) << (width - 1);
    double t0 = now();
    for (size_t i = 0; i < n; ++i) {
        ids[i] = i;
        arities[i] = 2;
        order[i] = i;
    }
    for (size_t f = 0; f < factor_count; ++f) {
        factors[f] = (MeshFactorInput){((uint64_t)cells - 1) << f, cells, &numbers[f * cells]};
        for (size_t j = 0; j < cells; ++j) {
            const size_t k = f * cells + j;
            state = state * UINT32_C(1664525) + UINT32_C(1013904223);
            limbs[k] = f == 0 ? base + ((state >> 16) & (base - 1)) : j == 0 || (state >> 29) != 0;
            weights[k] = limbs[k];
            numbers[k] = (MeshNumberInput){.numerator = {limbs[k] != 0, limbs[k] != 0, &limbs[k]}};
        }
    }
    const double construction = now() - t0;
    const MeshFactorGraphInput input = {MESH_DOMAIN_NAT, n, factor_count, n, ids, arities, order, factors};
    const size_t input_bytes = sizeof input + n * (sizeof *ids + sizeof *arities + sizeof *order) +
        factor_count * (sizeof *factors + cells * (sizeof *numbers + sizeof *limbs + sizeof *weights));
    const size_t transfer_bytes = (FACTOR_ENTRIES + 1) * sizeof(int64_t);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = FACTOR_CASE_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    t0 = now();
    CHECK(mesh_value_import(ctx, "factor.graph@1", &input, sizeof input, &value));
    const double import = now() - t0;
    char description[160];
    snprintf(description, sizeof description, "factor n=%zu window=%zu width=%u seed=%u logical=2^%zu",
             n, window, width, seed, n);
    const ScalarCase sample = {description, "S33", {"function.sum", NULL, 0}, weights, n, window,
                               input_bytes, FACTOR_CASE_BYTES, transfer_bytes, construction, import,
                               factor_transfer, n <= 16 ? factor_enumerate : NULL, NULL, 0};
    compare_scalar(ctx, value, &sample);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

static void symbolic(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.output_bytes = 100;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&cfg, &ctx));
    uint32_t one = 1;
    MeshDyadicTermInput term = {1000000000000ULL, {1, 1, &one}};
    MeshDyadicCountInput input = {1, &term};
    MeshValue *v = NULL, *result = NULL;
    CHECK(mesh_value_import(ctx, "count.dyadic_sparse@1", &input, sizeof input, &v));
    MeshValueInfo info;
    CHECK(mesh_value_describe(v, &info));
    MeshRequest req = {"count.materialize", NULL, 0};
    const MeshValue *args[] = {v};
    double t = now();
    MeshPolicy policy = mesh_policy_default();
    policy.compact_only = false;
    policy.allow_dense = true;
    MeshApiStatus status = mesh_call(ctx, &req, args, 1, &policy, &result);
    t = now() - t;
    if (status != MESH_BUDGET || result || mesh_context_usage(ctx).emitted_bytes != 0) {
        fprintf(stderr, "unexpected materialization status: %s\n", mesh_status_string(status));
        exit(2);
    }
    MeshAccounting u = mesh_context_usage(ctx);
    printf("symbolic value=2^1000000000000 stored_bytes=%zu output_limit=100 "
           "explicit_bits_analytic=1000000000001 status=%s refusal_us=%.3f work=%zu peak_bytes=%zu\n",
           info.stored_bytes, mesh_status_string(status), t * 1e6, u.charged_work, u.peak_bytes);
    mesh_value_release(result);
    mesh_value_release(v);
    CHECK(mesh_context_destroy(ctx));
}

static void contraction_refusals(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.max_rank = 2;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const uint32_t one = 1;
    const MeshNumberInput id[4] = {
        [0] = {.numerator = {1, 1, &one}}, [3] = {.numerator = {1, 1, &one}},
    };
    const MeshLowRankInput factors = {MESH_DOMAIN_Z, 2, 2, 2, id, id, 4, 4};
    MeshValue *value = NULL;
    CHECK(mesh_value_import(ctx, "linear.low_rank@1", &factors, sizeof factors, &value));
    const MeshValue *args[] = {value, value};
    const MeshRequest add = {.operation_id = "linear.add"};
    MeshValue *output = value;
    size_t before = mesh_context_usage(ctx).charged_work;
    double start = now();
    MeshApiStatus status = mesh_call(ctx, &add, args, 2, NULL, &output);
    double elapsed = now() - start;
    if (status != MESH_BUDGET || output != value) exit(2);
    MeshAccounting usage = mesh_context_usage(ctx);
    printf("rank_refusal implementation=S20 input_ranks=2+2 result_rank_upper=4 cap=2 "
           "status=%s refusal_us=%.3f work=%zu peak_bytes=%zu\n", mesh_status_string(status),
           elapsed * 1e6, usage.charged_work - before, usage.peak_bytes);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));

    CHECK(mesh_context_create(NULL, &ctx));
    value = NULL;
    const uint64_t axis = 10, arity = 1, index = 0;
    const MeshNumberInput enclosed = {.interval = {1, 2}};
    const MeshCpInput source = {MESH_DOMAIN_INTERVAL, &axis, &arity, 1, 1, &enclosed, 1};
    CHECK(mesh_value_import(ctx, "function.cp@1", &source, sizeof source, &value));
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&index, 1}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.use_abs_tolerance = true;
    policy.abs_tolerance = 0.125;
    args[0] = output = value;
    before = mesh_context_usage(ctx).charged_work;
    start = now();
    status = mesh_call(ctx, &evaluate, args, 1, &policy, &output);
    elapsed = now() - start;
    if (status != MESH_GUARANTEE || output != value) exit(2);
    usage = mesh_context_usage(ctx);
    printf("precision_refusal implementation=S15 input_width=1 abs_tolerance=0.125 "
           "status=%s refusal_us=%.3f work=%zu peak_bytes=%zu\n", mesh_status_string(status),
           elapsed * 1e6, usage.charged_work - before, usage.peak_bytes);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}
/* One axis-aligned translated unit box, repeated identically. */
typedef struct {
    int64_t lo[3], hi[3];
} BenchBox;
static int64_t box_checksum(const BenchBox *b)
{
    int64_t z = 0;
    for (size_t i = 0; i < 3; i++)
        z += b->lo[i] + b->hi[i];
    return z;
}
static void verify_box(MeshContext *ctx, MeshValue *box, const BenchBox *expected)
{
    const MeshValue *args[] = {box};
    for (uint64_t i = 0; i < 3; i++)
        for (unsigned upper = 0; upper < 2; upper++) {
            MeshAttr attrs[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = i},
                                {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = upper != 0}};
            MeshRequest req = {"bounds.endpoint", attrs, 2};
            MeshValue *v = NULL;
            int64_t got;
            CHECK(mesh_call(ctx, &req, args, 1, NULL, &v));
            CHECK(mesh_value_get_i64(ctx, v, &got));
            if (got != (upper ? expected->hi[i] : expected->lo[i])) {
                fprintf(stderr, "box mismatch\n");
                exit(2);
            }
            mesh_value_release(v);
        }
}
static void instance_case(uint64_t repeats, uint32_t seed)
{
    uint32_t bias[3] = {seed, seed + 1, seed + 2}, one = 1;
    MeshNumberInput z = {0}, o = {.numerator = {1, 1, &one}};
    MeshAffine3Input transform = {.domain = MESH_DOMAIN_Q, .matrix = {o, z, z, z, o, z, z, z, o}};
    MeshNumberInput low[3] = {z, z, z}, high[3] = {o, o, o};
    BenchBox expected;
    for (size_t i = 0; i < 3; i++) {
        transform.bias[i].numerator = (MeshIntegerInput){1, 1, &bias[i]};
        expected.lo[i] = bias[i];
        expected.hi[i] = bias[i] + 1;
    }
    MeshBoxInput bi = {MESH_DOMAIN_Q, 3, low, high};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX / 4;
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *box = NULL, *instances = NULL;
    CHECK(mesh_context_create(&cfg, &ctx));
    double t0 = now();
    CHECK(mesh_value_import(ctx, "geometry.affine3@1", &transform, sizeof transform, &a));
    CHECK(mesh_value_import(ctx, "bounds.box@1", &bi, sizeof bi, &box));
    MeshAffine3InstanceGroup group = {a, box, repeats};
    MeshAffine3InstancesInput spec = {1, &group};
    CHECK(mesh_value_import(ctx, "geometry.affine3_instances@1", &spec, sizeof spec, &instances));
    double import = now() - t0;
    MeshValueInfo info;
    CHECK(mesh_value_describe(instances, &info));
    size_t import_work = mesh_context_usage(ctx).charged_work;
    const MeshValue *args[] = {instances};
    MeshRequest req = {"geometry.instance_bounds", NULL, 0};
    MeshGraph *g = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId in, out;
    t0 = now();
    CHECK(mesh_graph_create(ctx, &g));
    CHECK(mesh_graph_input(g, 0, &in));
    CHECK(mesh_graph_add(g, &req, &in, 1, &out));
    CHECK(mesh_graph_set_outputs(g, &out, 1));
    CHECK(mesh_plan_compile(ctx, g, args, 1, NULL, &plan));
    double planning = now() - t0;
    size_t plan_work = mesh_context_usage(ctx).charged_work - import_work;
    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    printf("route=%s\n", (const char *)explain.data);
    mesh_blob_release(ctx, &explain);
    double conventional[REPS], explicit_t[REPS], construction[REPS], direct[REPS], routed[REPS],
        reuse[REPS], decode[REPS];
    size_t dw = 0, rw = 0, pw = 0;
    for (int k = 0; k < REPS; k++) {
        t0 = now();
        BenchBox structured = expected;
        int64_t sum = box_checksum(&structured);
        conventional[k] = now() - t0;
        sink = sum;
        if (repeats <= 4096) {
            t0 = now();
            BenchBox *records = malloc((size_t)repeats * sizeof *records);
            if (!records)
                exit(2);
            for (size_t j = 0; j < (size_t)repeats; j++)
                records[j] = expected;
            construction[k] = now() - t0;
            t0 = now();
            BenchBox hull = records[0];
            for (size_t j = 1; j < (size_t)repeats; j++)
                for (size_t d = 0; d < 3; d++) {
                    if (records[j].lo[d] < hull.lo[d])
                        hull.lo[d] = records[j].lo[d];
                    if (records[j].hi[d] > hull.hi[d])
                        hull.hi[d] = records[j].hi[d];
                }
            explicit_t[k] = now() - t0;
            sink = box_checksum(&hull);
            if (sink != sum)
                exit(2);
            free(records);
        }
        MeshValue *result = NULL;
        size_t before = mesh_context_usage(ctx).charged_work;
        t0 = now();
        CHECK(mesh_call_specialist(ctx, "S44", &req, args, 1, NULL, &result));
        direct[k] = now() - t0;
        dw = mesh_context_usage(ctx).charged_work - before;
        t0 = now();
        verify_box(ctx, result, &expected);
        decode[k] = now() - t0;
        mesh_value_release(result);
        before = mesh_context_usage(ctx).charged_work;
        t0 = now();
        CHECK(mesh_call(ctx, &req, args, 1, NULL, &result));
        routed[k] = now() - t0;
        rw = mesh_context_usage(ctx).charged_work - before;
        verify_box(ctx, result, &expected);
        mesh_value_release(result);
        before = mesh_context_usage(ctx).charged_work;
        t0 = now();
        CHECK(mesh_plan_run(ctx, plan, args, 1, &result, 1));
        reuse[k] = now() - t0;
        pw = mesh_context_usage(ctx).charged_work - before;
        verify_box(ctx, result, &expected);
        mesh_value_release(result);
    }
    MeshAccounting u = mesh_context_usage(ctx);
    printf("instances groups=1 repeats=%llu seed=%u logical_records=%llu input_group_bytes=%zu "
           "stored_bytes=%zu peak_bytes=%zu output=6_i64:48 checksum=%lld import_us=%.3f plan_us=%.3f "
           "import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu",
           (unsigned long long)repeats, seed, (unsigned long long)repeats, sizeof group, info.stored_bytes,
           u.peak_bytes, (long long)box_checksum(&expected), import * 1e6, planning * 1e6, import_work,
           plan_work, dw, rw, pw);
    report("structured", conventional);
    if (repeats <= 4096) {
        report("explicit_construction", construction);
        report("explicit_scan", explicit_t);
    } else
        printf(" explicit=not_run_analytic_%llu_records", (unsigned long long)repeats);
    report("direct", direct);
    report("routed", routed);
    report("reuse", reuse);
    report("decode_6_endpoints", decode);
    puts("");
    mesh_plan_release(plan);
    mesh_graph_release(g);
    mesh_value_release(instances);
    mesh_value_release(box);
    mesh_value_release(a);
    CHECK(mesh_context_destroy(ctx));
}
enum { LOW_RANK_MAX = 4, MATRIX_APPLY_BYTES = 4 * 1024 * 1024 };

typedef struct {
    size_t n, rank;
    const int64_t *u, *v, *x;
} LowRankFixture;

static void low_rank_apply(const void *fixture, int64_t *result)
{
    const LowRankFixture *f = fixture;
    const size_t n = f->n, rank = f->rank;
    int64_t inner[LOW_RANK_MAX] = {0};
    for (size_t j = 0; j < n; ++j)
        for (size_t k = 0; k < rank; ++k)
            inner[k] += f->v[j * rank + k] * f->x[j];
    for (size_t i = 0; i < n; ++i) {
        int64_t sum = 0;
        for (size_t k = 0; k < rank; ++k)
            sum += f->u[i * rank + k] * inner[k];
        result[i] = sum;
    }
}

static void low_rank_dense(const void *fixture, int64_t *matrix)
{
    const LowRankFixture *f = fixture;
    const size_t n = f->n, rank = f->rank;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) {
            int64_t entry = 0;
            for (size_t k = 0; k < rank; ++k)
                entry += f->u[i * rank + k] * f->v[j * rank + k];
            matrix[i * n + j] = entry;
        }
}

static void dense_apply(const int64_t *matrix, const int64_t *x, size_t n, int64_t *result)
{
    for (size_t i = 0; i < n; ++i) {
        int64_t sum = 0;
        for (size_t j = 0; j < n; ++j)
            sum += matrix[i * n + j] * x[j];
        result[i] = sum;
    }
}

typedef void (*MatrixOracle)(const void *, int64_t *);
typedef struct {
    const char *description, *specialist;
    const void *fixture;
    const int64_t *x;
    size_t n, input_bytes, mesh_input_bytes, structured_scratch;
    double construction, import;
    MatrixOracle structured, build_dense;
} MatrixCase;

static MeshContext *matrix_context(size_t mesh_input_bytes, size_t n)
{
    if (mesh_input_bytes >= MATRIX_APPLY_BYTES)
        exit(1);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = MATRIX_APPLY_BYTES - mesh_input_bytes;
    config.budget.output_bytes = 3 * REPS * n * sizeof(int64_t) + 4096;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    return ctx;
}

static void compare_apply(MeshContext *ctx, MeshValue *operator, MeshValue *vector, const MatrixCase *c)
{
    const size_t n = c->n, output_bytes = n * sizeof(int64_t);
    const size_t dense_bytes = n * n * sizeof(int64_t);
    const size_t dense_peak = c->input_bytes + dense_bytes + output_bytes;
    const size_t structured_peak = c->input_bytes + output_bytes + c->structured_scratch;
    int64_t *expected = malloc(output_bytes), *actual = malloc(output_bytes);
    if (!expected || !actual)
        exit(1);
    c->structured(c->fixture, expected);
    int64_t checksum = 0;
    for (size_t i = 0; i < n; ++i)
        checksum += expected[i];

    const size_t import_work = mesh_context_usage(ctx).charged_work;
    MeshValueInfo operator_info, vector_info;
    CHECK(mesh_value_describe(operator, &operator_info));
    CHECK(mesh_value_describe(vector, &vector_info));

    const MeshValue *args[] = {operator, vector};
    const MeshRequest apply = {.operation_id = "linear.apply"};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId inputs[2], out;
    double t0 = now();
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &inputs[0]));
    CHECK(mesh_graph_input(graph, 1, &inputs[1]));
    CHECK(mesh_graph_add(graph, &apply, inputs, 2, &out));
    CHECK(mesh_graph_set_outputs(graph, &out, 1));
    CHECK(mesh_plan_compile(ctx, graph, args, 2, NULL, &plan));
    const double planning = now() - t0;
    const size_t planning_work = mesh_context_usage(ctx).charged_work - import_work;
    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    printf("route=%s\n", (const char *)explain.data);
    mesh_blob_release(ctx, &explain);

    double conventional[REPS], construction_dense[REPS], apply_dense[REPS], calls[3][REPS], decode[3][REPS];
    size_t work[3] = {0};
    for (size_t i = 0; i < REPS; ++i) {
        t0 = now();
        c->structured(c->fixture, actual);
        conventional[i] = now() - t0;
        if (memcmp(actual, expected, output_bytes)) exit(2);
        if (dense_peak <= MATRIX_APPLY_BYTES) {
            t0 = now();
            int64_t *matrix = malloc(dense_bytes);
            if (!matrix) exit(1);
            c->build_dense(c->fixture, matrix);
            construction_dense[i] = now() - t0;
            t0 = now();
            dense_apply(matrix, c->x, n, actual);
            apply_dense[i] = now() - t0;
            if (memcmp(actual, expected, output_bytes)) exit(2);
            free(matrix);
        }
        for (size_t method = 0; method < 3; ++method) {
            MeshValue *result = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            t0 = now();
            if (method == 0) CHECK(mesh_call_specialist(ctx, c->specialist, &apply, args, 2, NULL, &result));
            else if (method == 1) CHECK(mesh_call(ctx, &apply, args, 2, NULL, &result));
            else CHECK(mesh_plan_run(ctx, plan, args, 2, &result, 1));
            calls[method][i] = now() - t0;
            work[method] = mesh_context_usage(ctx).charged_work - before;
            MeshBlob blob = {0};
            t0 = now();
            CHECK(mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &blob));
            decode[method][i] = now() - t0;
            if (blob.size != output_bytes || memcmp(blob.data, expected, output_bytes)) exit(2);
            mesh_blob_release(ctx, &blob);
            mesh_value_release(result);
        }
    }
    const MeshAccounting usage = mesh_context_usage(ctx);
    if (usage.peak_bytes > MATRIX_APPLY_BYTES - c->mesh_input_bytes || structured_peak > MATRIX_APPLY_BYTES)
        exit(2);
    printf("%s logical_cells=%zu input_bytes=%zu stored_bytes=%zu "
           "peak_bytes=%zu mesh_input_bytes=%zu structured_peak_bytes=%zu explicit_required_bytes=%zu cap_bytes=%d "
           "output=%zu_i64:%zu checksum=%lld construction_us=%.3f import_us=%.3f plan_us=%.3f "
           "import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu",
           c->description, n * n, c->input_bytes, operator_info.stored_bytes + vector_info.stored_bytes,
           usage.peak_bytes, c->mesh_input_bytes, structured_peak, dense_peak, MATRIX_APPLY_BYTES, n, output_bytes,
           (long long)checksum, c->construction * 1e6, c->import * 1e6, planning * 1e6, import_work, planning_work,
           work[0], work[1], work[2]);
    report("structured", conventional);
    if (dense_peak <= MATRIX_APPLY_BYTES) {
        report("dense_construction", construction_dense);
        report("dense_apply", apply_dense);
    } else {
        printf(" dense=refused_by_byte_cap");
    }
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *exports[] = {"direct_export", "routed_export", "reuse_export"};
    for (size_t method = 0; method < 3; ++method) {
        report(methods[method], calls[method]);
        report(exports[method], decode[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    free(actual);
    free(expected);
}

typedef struct {
    int64_t *raw;
    uint32_t *magnitudes;
    MeshNumberInput *entries;
} MatrixInput;

static MatrixInput matrix_input(size_t count)
{
    MatrixInput input = {calloc(count, sizeof *input.raw), malloc(count * sizeof *input.magnitudes),
                         calloc(count, sizeof *input.entries)};
    if (!input.raw || !input.magnitudes || !input.entries)
        exit(1);
    return input;
}

static uint32_t matrix_word(uint32_t *state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state;
}

static void matrix_entry(MatrixInput input, size_t i, unsigned width, uint32_t word, int nonzero, int full_width)
{
    const uint32_t max = (UINT32_C(1) << width) - 1;
    const uint32_t bits = word >> 16;
    uint32_t magnitude = nonzero ? 1 + bits % max : bits & max;
    if (full_width)
        magnitude = (max + 1) / 2;
    input.magnitudes[i] = magnitude;
    if (magnitude) {
        const int sign = word & 128u ? -1 : 1;
        input.raw[i] = sign * (int64_t)magnitude;
        input.entries[i].numerator = (MeshIntegerInput){sign, 1, &input.magnitudes[i]};
    }
}

static void matrix_assign(MatrixInput input, size_t i, int64_t value)
{
    if (value > UINT32_MAX || value < -(int64_t)UINT32_MAX)
        exit(2);
    input.raw[i] = value;
    input.magnitudes[i] = (uint32_t)(value < 0 ? -value : value);
    input.entries[i].numerator = value
        ? (MeshIntegerInput){value < 0 ? -1 : 1, 1, input.magnitudes + i} : (MeshIntegerInput){0};
}

static void release_matrix_input(MatrixInput input)
{
    free(input.entries);
    free(input.magnitudes);
    free(input.raw);
}

static void run_matrix_case(MatrixCase *c, MatrixInput input, size_t matrix_coeffs,
                            const char *format, const void *descriptor, size_t descriptor_size)
{
    const MeshNumericVectorInput point = {MESH_DOMAIN_Z, c->n, NULL, input.entries + matrix_coeffs};
    c->mesh_input_bytes = c->input_bytes +
                          (matrix_coeffs + c->n) * (sizeof *input.magnitudes + sizeof *input.entries);
    MeshContext *ctx = matrix_context(c->mesh_input_bytes, c->n);
    MeshValue *operator = NULL, *vector = NULL;
    const double t0 = now();
    CHECK(mesh_value_import(ctx, format, descriptor, descriptor_size, &operator));
    CHECK(mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &vector));
    c->import = now() - t0;
    free(input.entries);
    free(input.magnitudes);
    compare_apply(ctx, operator, vector, c);
    mesh_value_release(vector);
    mesh_value_release(operator);
    CHECK(mesh_context_destroy(ctx));
    free(input.raw);
}

static void low_rank_case(size_t n, size_t rank, unsigned width, uint32_t seed)
{
    const size_t factor = n * rank, count = 2 * factor + n;
    const double t0 = now();
    MatrixInput input = matrix_input(count);
    uint32_t state = seed;
    for (size_t i = 0; i < count; ++i)
        matrix_entry(input, i, width, matrix_word(&state), 0, i == 0);
    const double construction = now() - t0;
    const LowRankFixture f = {n, rank, input.raw, input.raw + factor, input.raw + 2 * factor};
    const MeshLowRankInput model = {MESH_DOMAIN_Z, n, n, rank, input.entries, input.entries + factor, factor, factor};
    char label[128];
    snprintf(label, sizeof label, "low_rank n=%zu rank=%zu width=%u seed=%u", n, rank, width, (unsigned)seed);
    MatrixCase c = {label, "S20", &f, f.x, n, count * sizeof *input.raw, 0, LOW_RANK_MAX * sizeof(int64_t),
                    construction, 0, low_rank_apply, low_rank_dense};
    run_matrix_case(&c, input, 2 * factor, "linear.low_rank@1", &model, sizeof model);
}

typedef struct {
    size_t n;
    const size_t *offsets, *columns;
    const int64_t *values, *x;
} CsrFixture;

static void csr_apply(const void *fixture, int64_t *result)
{
    const CsrFixture *f = fixture;
    for (size_t row = 0; row < f->n; ++row) {
        int64_t sum = 0;
        for (size_t k = f->offsets[row]; k < f->offsets[row + 1]; ++k)
            sum += f->values[k] * f->x[f->columns[k]];
        result[row] = sum;
    }
}

static void csr_dense(const void *fixture, int64_t *matrix)
{
    const CsrFixture *f = fixture;
    memset(matrix, 0, f->n * f->n * sizeof *matrix);
    for (size_t row = 0; row < f->n; ++row)
        for (size_t k = f->offsets[row]; k < f->offsets[row + 1]; ++k)
            matrix[row * f->n + f->columns[k]] = f->values[k];
}

static void csr_case(size_t n, size_t support, unsigned width, uint32_t seed)
{
    const size_t nnz = n * support, count = nnz + n;
    const double t0 = now();
    MatrixInput input = matrix_input(count);
    size_t *offsets = malloc((n + 1) * sizeof *offsets), *columns = malloc(nnz * sizeof *columns);
    if (!offsets || !columns)
        exit(1);
    uint32_t state = seed;
    for (size_t row = 0; row < n; ++row) {
        offsets[row] = row * support;
        for (size_t k = 0; k < support; ++k) {
            const size_t first = k * n / support, end = (k + 1) * n / support;
            const size_t index = offsets[row] + k;
            columns[index] = first + (matrix_word(&state) >> 16) % (end - first);
            matrix_entry(input, index, width, matrix_word(&state), 1, index == 0);
        }
    }
    offsets[n] = nnz;
    for (size_t i = nnz; i < count; ++i)
        matrix_entry(input, i, width, matrix_word(&state), 0, 0);
    const double construction = now() - t0;
    const size_t bytes = count * sizeof *input.raw + (n + 1 + nnz) * sizeof *columns;
    const CsrFixture f = {n, offsets, columns, input.raw, input.raw + nnz};
    const MeshCsrInput model = {MESH_DOMAIN_Z, n, n, nnz, offsets, columns, n + 1, nnz, input.entries, nnz};
    char label[128];
    snprintf(label, sizeof label, "csr n=%zu support=%zu width=%u seed=%u", n, support, width, (unsigned)seed);
    MatrixCase c = {label, "S21", &f, f.x, n, bytes, 0, 0, construction, 0, csr_apply, csr_dense};
    run_matrix_case(&c, input, nnz, "linear.csr@1", &model, sizeof model);
    free(columns);
    free(offsets);
}

typedef struct {
    size_t n, lower, upper;
    const int64_t *values, *x;
} BandedFixture;

static void banded_apply(const void *fixture, int64_t *result)
{
    const BandedFixture *f = fixture;
    const size_t band = f->lower + f->upper + 1;
    for (size_t row = 0; row < f->n; ++row) {
        const size_t first = row < f->lower ? f->lower - row : 0;
        const size_t end = row + f->upper < f->n ? band : f->n + f->lower - row;
        int64_t sum = 0;
        for (size_t diag = first; diag < end; ++diag)
            sum += f->values[row * band + diag] * f->x[row + diag - f->lower];
        result[row] = sum;
    }
}

static void banded_dense(const void *fixture, int64_t *matrix)
{
    const BandedFixture *f = fixture;
    const size_t band = f->lower + f->upper + 1;
    for (size_t row = 0; row < f->n; ++row)
        for (size_t col = 0; col < f->n; ++col)
            matrix[row * f->n + col] = row <= col + f->lower && col <= row + f->upper
                ? f->values[row * band + col + f->lower - row] : 0;
}

static void banded_case(size_t n, size_t lower, unsigned width, uint32_t seed)
{
    const size_t upper = lower - 1, band = lower + upper + 1, coeffs = n * band, count = coeffs + n;
    const double t0 = now();
    MatrixInput input = matrix_input(count);
    uint32_t state = seed;
    for (size_t row = 0; row < n; ++row)
        for (size_t diag = 0; diag < band; ++diag)
            if (row + diag >= lower && row + diag < n + lower)
                matrix_entry(input, row * band + diag, width, matrix_word(&state), 1, row == 0 && diag == lower);
    for (size_t i = coeffs; i < count; ++i)
        matrix_entry(input, i, width, matrix_word(&state), 0, 0);
    const double construction = now() - t0;
    const BandedFixture f = {n, lower, upper, input.raw, input.raw + coeffs};
    const MeshBandedInput model = {MESH_DOMAIN_Z, n, lower, upper, input.entries, coeffs};
    char label[128];
    snprintf(label, sizeof label, "banded n=%zu lower=%zu upper=%zu width=%u seed=%u",
             n, lower, upper, width, (unsigned)seed);
    MatrixCase c = {label, "S22", &f, f.x, n, count * sizeof *input.raw, 0, 0, construction, 0,
                    banded_apply, banded_dense};
    run_matrix_case(&c, input, coeffs, "linear.banded@1", &model, sizeof model);
}

/* The active axes form a suffix. They are divided into disjoint signed OR
 * clauses, and those clauses are conjoined. */
static int64_t bdd_total(const void *fixture, size_t n, size_t count)
{
    const int64_t *clauses = fixture;
    int64_t result = INT64_C(1) << (n - (size_t)clauses[0]);
    for (size_t j = 0; j < count; ++j)
        result *= (INT64_C(1) << clauses[1 + 2 * j]) - 1;
    return result;
}

static int64_t bdd_enumeration(const void *fixture, size_t n, size_t count)
{
    const int64_t *clauses = fixture;
    int64_t accepted = 0;
    for (uint64_t point = 0; point < (UINT64_C(1) << n); ++point) {
        uint64_t tail = point >> (n - (size_t)clauses[0]);
        size_t satisfied = 0;
        for (size_t j = 0; j < count; ++j) {
            const size_t length = (size_t)clauses[1 + 2 * j];
            const uint64_t mask = (UINT64_C(1) << length) - 1;
            const uint64_t negatives = (uint64_t)clauses[2 + 2 * j];
            satisfied += ((tail ^ negatives) & mask) != 0;
            tail >>= length;
        }
        accepted += satisfied == count;
    }
    return accepted;
}

static void bdd_case(size_t n, size_t active, size_t clause_cap, uint32_t seed)
{
    enum { MAX_AXES = 60, BDD_BYTES = 4 * 1024 * 1024 };
    uint64_t axes[MAX_AXES];
    MeshBddNode nodes[MAX_AXES];
    int64_t clauses[1 + 2 * MAX_AXES];
    uint32_t state = seed;
    size_t clause_count = 0;
    double t0 = now();
    clauses[0] = (int64_t)active;
    for (size_t left = active; left > 0;) {
        const size_t limit = left < clause_cap ? left : clause_cap;
        const size_t length = clause_count == 0 ? limit : 1 + (matrix_word(&state) >> 16) % limit;
        const uint32_t mask = (UINT32_C(1) << length) - 1;
        clauses[1 + 2 * clause_count] = (int64_t)length;
        clauses[2 + 2 * clause_count] = (matrix_word(&state) >> 16) & mask;
        ++clause_count;
        left -= length;
    }
    const size_t bytes = n * sizeof *axes + active * sizeof *nodes + (1 + 2 * clause_count) * sizeof *clauses;
    size_t level = n, count = 0, next_clause = 1;
    for (size_t j = clause_count; j > 0; --j) {
        const size_t base = 1 + 2 * (j - 1), length = (size_t)clauses[base];
        const uint64_t negatives = (uint64_t)clauses[base + 1];
        size_t next_literal = 0;
        for (size_t k = length; k > 0; --k) {
            const int negated = (negatives >> (k - 1)) & 1;
            nodes[count] = (MeshBddNode){--level, negated ? next_clause : next_literal,
                                         negated ? next_literal : next_clause};
            next_literal = count + 2;
            ++count;
        }
        next_clause = next_literal;
    }
    for (size_t i = 0; i < n; ++i)
        axes[i] = UINT64_C(1000) + 7 * i;
    const double construction = now() - t0;
    const MeshBddInput model = {n, count, next_clause, axes, nodes};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = BDD_BYTES - bytes;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    MeshValue *value = NULL;
    t0 = now();
    CHECK(mesh_value_import(ctx, "bool.robdd@1", &model, sizeof model, &value));
    const double import = now() - t0;
    char label[160];
    snprintf(label, sizeof label,
             "bdd n=%zu support=%zu clause_cap=%zu clauses=%zu nodes=%zu width=1 seed=%u logical=2^%zu",
             n, active, clause_cap, clause_count, count, (unsigned)seed, n);
    const ScalarCase c = {label, "S32", {"constraints.count", NULL, 0}, clauses, n, clause_count, bytes, BDD_BYTES,
                          sizeof(int64_t), construction, import, bdd_total, n <= 16 ? bdd_enumeration : NULL, NULL, 0};
    compare_scalar(ctx, value, &c);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

enum { PROCESS_BYTES = 4 * 1024 * 1024, RECURRENCE_MAX_ORDER = 32, RECURRENCE_MODULUS = 65521 };

static void run_process_case(ScalarCase *sample, const char *format, const void *model, size_t model_size)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = sample->byte_budget - sample->input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double t0 = now();
    CHECK(mesh_value_import(ctx, format, model, model_size, &value));
    sample->import = now() - t0;
    compare_scalar(ctx, value, sample);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

typedef struct {
    const int64_t *weights, *direction, *forcing;
    int64_t offset;
} ResponseFixture;

enum { RESPONSE_BYTES = 16 * 1024 * 1024 };

static int64_t response_observation(const ResponseFixture *f, size_t n, int64_t update)
{
    int64_t dot = 0, squared_norm = 0;
    for (size_t i = 0; i < n; ++i) {
        dot += f->direction[i] * f->forcing[i];
        squared_norm += f->direction[i] * f->direction[i];
    }
    const int64_t denominator = 1 + update * squared_norm;
    if (denominator <= 0 || dot % denominator)
        exit(2);
    return dot / denominator;
}

static int64_t response_closed_minimum(const void *fixture, size_t n, size_t parameters)
{
    const ResponseFixture *f = fixture;
    int64_t maximum = f->offset;
    for (size_t i = 0; i < parameters; ++i) {
        const int64_t w = f->weights[i];
        maximum += w < 0 ? -w : w;
    }
    return response_observation(f, n, maximum);
}

static int64_t response_enumerated_minimum(const void *fixture, size_t n, size_t parameters)
{
    const ResponseFixture *f = fixture;
    int64_t maximum = INT64_MIN;
    for (uint64_t signs = 0; signs < (UINT64_C(1) << parameters); ++signs) {
        int64_t update = f->offset;
        for (size_t i = 0; i < parameters; ++i)
            update += (signs >> i) & 1 ? f->weights[i] : -f->weights[i];
        /* For a positive projected numerator, the largest denominator
         * gives the least observation. Compare these without rounding. */
        if (update > maximum)
            maximum = update;
    }
    return response_observation(f, n, maximum);
}

static void response_case(size_t n, size_t parameters, unsigned width, uint32_t seed)
{
    const double start = now();
    const size_t lower = n * (n + 1) / 2, count = lower + 2 * n + parameters + 1;
    MatrixInput input = matrix_input(count);
    for (size_t i = 1, at = 0; i <= n; ++i) {
        at += i;
        matrix_assign(input, at - 1, 1);
    }
    const size_t direction = lower, forcing = direction + n, weight = forcing + n, offset = weight + parameters;
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    int64_t radius = 0;
    for (size_t i = 0; i < parameters; ++i) {
        const uint32_t word = matrix_word(&random);
        const int64_t magnitude = i == 0 ? (largest + 1) / 2 : 1 + (word >> 16) % largest;
        matrix_assign(input, weight + i, word & 128 ? -magnitude : magnitude);
        radius += magnitude;
    }
    matrix_assign(input, offset, radius + 1);
    const int64_t scale = 1 + (int64_t)n * (2 * radius + 1);
    const int64_t amplitude = 1 + (matrix_word(&random) >> 16) % 3;
    for (size_t i = 0; i < n; ++i) {
        const int sign = matrix_word(&random) & 128 ? -1 : 1;
        matrix_assign(input, direction + i, sign);
        matrix_assign(input, forcing + i, sign * amplitude * scale);
    }
    const MeshRankOneFamilyInput model = {MESH_DOMAIN_Q, n, parameters, input.entries,
                                         input.entries + direction, input.entries + forcing, input.entries + weight,
                                         input.entries[offset]};
    const MeshNumericVectorInput row = {MESH_DOMAIN_Q, n, NULL, input.entries + direction};
    const ResponseFixture fixture = {input.raw + weight, input.raw + direction, input.raw + forcing, input.raw[offset]};
    const double construction = now() - start;
    const size_t bytes = count * (sizeof *input.raw + sizeof *input.entries + sizeof *input.magnitudes);
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = RESPONSE_BYTES - bytes;
    config.budget.work_units = SIZE_MAX / 2;
    MeshContext *ctx = NULL;
    MeshValue *family = NULL, *response = NULL, *observer = NULL, *observable = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double prepare = now();
    CHECK(mesh_value_import(ctx, "system.rank1_family@1", &model, sizeof model, &family));
    CHECK(mesh_value_import(ctx, "vector.number@1", &row, sizeof row, &observer));
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    const MeshRequest observe = {.operation_id = "system.observe"};
    const MeshValue *solve_args[] = {family};
    CHECK(mesh_call_specialist(ctx, "S27.solve.v1", &solve, solve_args, 1, NULL, &response));
    const MeshValue *observe_args[] = {response, observer};
    CHECK(mesh_call_specialist(ctx, "S27.observe.v1", &observe, observe_args, 2, NULL, &observable));
    const double import = now() - prepare;
    mesh_value_release(observer);
    mesh_value_release(response);
    mesh_value_release(family);
    const MeshAttr mode = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "min"};
    char label[160], skipped[72];
    snprintf(label, sizeof label, "response_minimum n=%zu parameters=%zu width=%u seed=%u logical=2^%zu",
             n, parameters, width, (unsigned)seed, parameters);
    snprintf(skipped, sizeof skipped, "not_run_analytic_2^%zu", parameters);
    const ScalarCase sample = {label, "S27.extrema.v1", {"function.extrema", &mode, 1}, &fixture, n, parameters,
                               bytes, RESPONSE_BYTES, sizeof(int64_t), construction, import, response_closed_minimum,
                               parameters <= 16 ? response_enumerated_minimum : NULL, skipped, 0};
    compare_scalar(ctx, observable, &sample);
    mesh_value_release(observable);
    CHECK(mesh_context_destroy(ctx));
    release_matrix_input(input);
}

/* The dense fixtures have unique solutions with small integer coordinates.
 * The floating solve proposes coordinates, and an exact residual certifies
 * every coordinate before it is returned. */
static void certified_dense_solve(const int64_t *matrix, const int64_t *rhs, size_t n, int64_t *solution)
{
    const size_t stride = n + 1;
    double *augmented = malloc(n * stride * sizeof *augmented);
    if (!augmented)
        exit(1);
    for (size_t i = 0; i < n; ++i) {
        double *row = augmented + i * stride;
        for (size_t j = 0; j < n; ++j)
            row[j] = (double)matrix[i * n + j];
        row[n] = (double)rhs[i];
    }
    for (size_t k = 0; k < n; ++k) {
        double *base = augmented + k * stride;
        double *pivot = base;
        for (size_t i = k + 1; i < n; ++i) {
            double *row = augmented + i * stride;
            if (fabs(row[k]) > fabs(pivot[k]))
                pivot = row;
        }
        if (pivot[k] == 0)
            exit(2);
        if (pivot != base)
            for (size_t j = k; j < stride; ++j) {
                double value = base[j];
                base[j] = pivot[j];
                pivot[j] = value;
            }
        for (size_t i = k + 1; i < n; ++i) {
            double *row = augmented + i * stride;
            const double factor = row[k] / base[k];
            if (factor != 0)
                for (size_t j = k + 1; j < stride; ++j)
                    row[j] -= factor * base[j];
        }
    }
    for (size_t i = n; i > 0;) {
        --i;
        double *row = augmented + i * stride;
        double value = row[n];
        for (size_t j = i + 1; j < n; ++j)
            value -= row[j] * augmented[j * stride + n];
        row[n] = value / row[i];
        const double integer = round(row[n]);
        if (!isfinite(integer) || fabs(integer) > UINT32_MAX)
            exit(2);
        solution[i] = (int64_t)integer;
    }
    free(augmented);
    for (size_t i = 0; i < n; ++i) {
        int64_t sum = 0;
        for (size_t j = 0; j < n; ++j) {
            const int64_t a = matrix[i * n + j], x = solution[j];
            /* The seeded fixture coefficients and proposed coordinates
             * fit these bounds, including their accumulated products. */
            if (a < -INT32_MAX || a > INT32_MAX || x < -65536 || x > 65536)
                exit(2);
            sum += a * x;
        }
        if (sum != rhs[i])
            exit(2);
    }
}

enum { UPDATE_RANK = 4, LOW_RANK_SOLVE_BYTES = 8 * 1024 * 1024 };

typedef struct {
    const int64_t *base, *u, *v, *c, *f, *solved_u, *solved_f, *observer;
} WoodburyFixture;

static int64_t updated_observation(const void *fixture, size_t n, size_t rank)
{
    const WoodburyFixture *f = fixture;
    int64_t rhs[UPDATE_RANK] = {0}, inner[UPDATE_RANK] = {0};
    for (size_t i = 0; i < n; ++i) {
        const size_t group = i % rank, at = i * rank + group;
        rhs[group] += f->v[at] * f->solved_f[i];
        inner[group] += f->v[at] * f->solved_u[at];
    }
    for (size_t i = 0; i < rank; ++i) {
        const int64_t update = f->c[i * rank + i];
        const int64_t numerator = update * rhs[i], denominator = 1 + update * inner[i];
        if (denominator <= 0 || numerator % denominator)
            exit(2);
        rhs[i] = numerator / denominator;
    }
    int64_t total = 0;
    for (size_t i = 0; i < n; ++i) {
        const size_t group = i % rank, at = i * rank + group;
        total += f->observer[i] * (f->solved_f[i] - f->solved_u[at] * rhs[group]);
    }
    return total;
}

static int64_t dense_updated_observation(const void *fixture, size_t n, size_t rank)
{
    const WoodburyFixture *f = fixture;
    int64_t *matrix = malloc((n * n + n) * sizeof *matrix);
    if (!matrix)
        exit(1);
    int64_t *solution = matrix + n * n;
    memcpy(matrix, f->base, n * n * sizeof *matrix);
    for (size_t row = 0; row < n; ++row) {
        const size_t group = row % rank;
        for (size_t col = group; col < n; col += rank)
            matrix[row * n + col] += f->u[row * rank + group] * f->c[group * rank + group] * f->v[col * rank + group];
    }
    certified_dense_solve(matrix, f->f, n, solution);
    int64_t total = 0;
    for (size_t i = 0; i < n; ++i)
        total += f->observer[i] * solution[i];
    free(matrix);
    return total;
}

static void woodbury_case(size_t n, size_t rank, unsigned width, uint32_t seed)
{
    const double started = now();
    const size_t u = n * n, v = u + n * rank, c = v + n * rank, f = c + rank * rank;
    const size_t solved_u = f + n, solved_f = solved_u + n * rank, observation = solved_f + n;
    const size_t count = observation + n;
    MatrixInput input = matrix_input(count);
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    int64_t inner[UPDATE_RANK] = {0};
    for (size_t j = 0; j < rank; ++j) {
        const int64_t update = j ? 1 + (matrix_word(&random) >> 16) % largest : (largest + 1) / 2;
        matrix_assign(input, c + j * rank + j, update);
    }
    for (size_t i = 0; i < n; ++i) {
        const uint32_t word = matrix_word(&random);
        const int sign = word & 128 ? -1 : 1;
        const int64_t diagonal = 1 + (word >> 24) % 4;
        const size_t group = i % rank, at = i * rank + group;
        const int64_t value = sign * (1 + (int64_t)((word >> 16) % 7));
        matrix_assign(input, i * n + i, diagonal);
        matrix_assign(input, u + at, diagonal * sign);
        matrix_assign(input, solved_u + at, sign);
        matrix_assign(input, v + at, sign);
        matrix_assign(input, solved_f + i, value);
        inner[group] += sign * value;
        matrix_assign(input, observation + i, (int64_t)((matrix_word(&random) >> 24) % 9) - 4);
    }
    for (size_t i = 0; i < n; ++i) {
        const size_t group = i % rank;
        const int64_t x0 = input.raw[solved_f + i] +
                           input.raw[solved_u + i * rank + group] * input.raw[c + group * rank + group] * inner[group];
        matrix_assign(input, solved_f + i, x0);
        matrix_assign(input, f + i, input.raw[i * n + i] * x0);
    }
    const MeshWoodburyInput model = {MESH_DOMAIN_Q, n, rank, input.entries, input.entries + u, input.entries + v,
                                     input.entries + c, input.entries + f, input.entries + solved_u,
                                     input.entries + solved_f};
    const MeshNumericVectorInput row = {MESH_DOMAIN_Q, n, NULL, input.entries + observation};
    const WoodburyFixture fixture = {input.raw, input.raw + u, input.raw + v, input.raw + c, input.raw + f,
                                      input.raw + solved_u, input.raw + solved_f, input.raw + observation};
    const double construction = now() - started;
    const size_t bytes = count * (sizeof *input.raw + sizeof *input.entries + sizeof *input.magnitudes);
    const size_t dense_bytes = bytes + (n * n + n) * sizeof(int64_t) + n * (n + 1) * sizeof(double);
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = LOW_RANK_SOLVE_BYTES - bytes;
    config.budget.work_units = SIZE_MAX / 2;
    MeshContext *ctx = NULL;
    MeshValue *base = NULL, *observer = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double t0 = now();
    CHECK(mesh_value_import(ctx, "system.woodbury@1", &model, sizeof model, &base));
    CHECK(mesh_value_import(ctx, "vector.number@1", &row, sizeof row, &observer));
    const double import = now() - t0;
    const MeshValue *args[] = {base, observer};
    char label[176];
    snprintf(label, sizeof label,
             "woodbury_observation n=%zu rank=%zu width=%u seed=%u logical_cells=%zu explicit_required_bytes=%zu",
             n, rank, width, (unsigned)seed, n * n, dense_bytes);
    const ScalarCase sample = {label, "S28.observe.v1", {.operation_id = "system.observe"}, &fixture, n, rank,
                               bytes, LOW_RANK_SOLVE_BYTES, (2 * UPDATE_RANK + 1) * sizeof(int64_t), construction, import,
                               updated_observation, dense_bytes <= LOW_RANK_SOLVE_BYTES ? dense_updated_observation : NULL,
                               "refused_by_byte_cap", 0};
    compare_scalar_inputs(ctx, args, 2, &sample);
    mesh_value_release(observer);
    mesh_value_release(base);
    CHECK(mesh_context_destroy(ctx));
    release_matrix_input(input);
}

typedef struct {
    const uint8_t *tables;
    const uint64_t *target;
} UnaryFixture;

static int64_t unary_fiber_product(const void *fixture, size_t n, size_t unused)
{
    const UnaryFixture *f = fixture;
    (void)unused;
    int64_t result = 1;
    for (size_t i = 0; i < n && result; ++i)
        result *= ((f->tables[i] & 1u) == f->target[i]) + (((unsigned)f->tables[i] >> 1) == f->target[i]);
    return result;
}

static int64_t unary_fiber_enumerate(const void *fixture, size_t n, size_t unused)
{
    const UnaryFixture *f = fixture;
    (void)unused;
    const uint64_t points = UINT64_C(1) << n;
    int64_t result = 0;
    for (uint64_t x = 0; x < points; ++x) {
        bool contains = true;
        for (size_t i = 0; i < n && contains; ++i)
            contains = ((f->tables[i] >> ((x >> i) & 1)) & 1u) == f->target[i];
        result += contains;
    }
    return result;
}

enum { UNARY_AXES = 4096 };

static void unary_case(size_t n, size_t constants, bool consistent, uint32_t seed)
{
    const double started = now();
    uint64_t ids[UNARY_AXES], target[UNARY_AXES];
    uint8_t tables[UNARY_AXES];
    uint32_t random = seed;
    const size_t rotation = matrix_word(&random) % n;
    for (size_t i = 0; i < n; ++i) {
        const size_t axis = (i + rotation) % n;
        ids[axis] = 19 + axis * 3;
        const unsigned bit = (matrix_word(&random) >> 16) & 1;
        if (i < constants) {
            tables[axis] = bit ? 3 : 0;
            target[axis] = bit ^ (!consistent && i == constants - 1);
        } else {
            tables[axis] = bit ? 2 : 1;
            target[axis] = (matrix_word(&random) >> 16) & 1;
        }
    }
    const MeshUnaryInput model = {n, ids, tables};
    const UnaryFixture fixture = {tables, target};
    const double construction = now() - started;
    const MeshAttr query = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {target, n}};
    const size_t bytes = n * (2 * sizeof(uint64_t) + sizeof(uint8_t));
    char label[160];
    snprintf(label, sizeof label, "unary_fiber n=%zu constants=%zu consistent=%s width=1 seed=%u logical=2^%zu",
             n, constants, consistent ? "yes" : "no", (unsigned)seed, n);
    ScalarCase sample = {label, "S09.unary.preimage_count.v1", {"map.preimage_count", &query, 1}, &fixture,
                         n, constants, bytes, PROCESS_BYTES, sizeof(int64_t), construction, 0, unary_fiber_product,
                         n <= 16 ? unary_fiber_enumerate : NULL, NULL, 0};
    run_process_case(&sample, "bool.unary_product@1", &model, sizeof model);
}

static int64_t product_cardinality(const void *fixture, size_t axes, size_t unused)
{
    const MeshProductSetInput *model = fixture;
    (void)unused;
    int64_t result = 1;
    for (size_t i = 0; i < axes; ++i)
        result *= (int64_t)(model->offsets[i + 1] - model->offsets[i]);
    return result;
}

static int64_t product_enumerate(const void *fixture, size_t axes, size_t width)
{
    const MeshProductSetInput *model = fixture;
    const uint64_t arity = UINT64_C(1) << width, points = UINT64_C(1) << (axes * width);
    int64_t result = 0;
    for (uint64_t p = 0; p < points; ++p) {
        uint64_t digits = p;
        bool admitted = true;
        for (size_t i = 0; i < axes && admitted; ++i) {
            const uint64_t coordinate = digits & (arity - 1);
            digits >>= width;
            admitted = false;
            for (size_t j = model->offsets[i]; j < model->offsets[i + 1]; ++j)
                if (model->values[j] == coordinate) {
                    admitted = true;
                    break;
                }
        }
        result += admitted;
    }
    return result;
}

enum { PRODUCT_AXES = 256, PRODUCT_ACTIVE = 16, PRODUCT_LOCAL = 8 };

static void product_case(size_t axes, size_t active, size_t support, unsigned width, uint32_t seed)
{
    const double started = now();
    uint64_t ids[PRODUCT_AXES], arities[PRODUCT_AXES], values[PRODUCT_AXES + PRODUCT_ACTIVE * (PRODUCT_LOCAL - 1)];
    size_t offsets[PRODUCT_AXES + 1];
    const uint64_t arity = UINT64_C(1) << width;
    uint32_t random = seed;
    size_t used = 0;
    for (size_t i = 0; i < axes; ++i) {
        ids[i] = 7 + 3 * i;
        arities[i] = arity;
        offsets[i] = used;
        const size_t count = i < active ? support : 1;
        const uint64_t segment = arity / count;
        for (size_t j = 0; j < count; ++j) {
            const uint64_t low = matrix_word(&random);
            const uint64_t high = matrix_word(&random);
            const uint64_t draw = (high << 32) | low;
            values[used++] = j * segment + draw % segment;
        }
    }
    offsets[axes] = used;
    const MeshProductSetInput model = {axes, ids, arities, offsets, values};
    const double construction = now() - started;
    const size_t bytes = 2 * axes * sizeof(uint64_t) + (axes + 1) * sizeof(size_t) + used * sizeof(uint64_t);
    char label[164], skipped[72];
    snprintf(label, sizeof label, "product_set n=%zu active=%zu support=%zu width=%u seed=%u arity=%" PRIu64
             " logical=2^%zu", axes, active, support, width, (unsigned)seed, arity, axes * width);
    snprintf(skipped, sizeof skipped, "not_run_analytic_2^%zu", axes * width);
    ScalarCase sample = {label, "S13.product.count.v1", {.operation_id = "set.count"}, &model,
                         axes, width, bytes, PROCESS_BYTES, sizeof(int64_t), construction, 0, product_cardinality,
                         axes * width <= 16 ? product_enumerate : NULL, skipped, 0};
    run_process_case(&sample, "set.product@1", &model, sizeof model);
}

enum { CONTROL_AXES = 128, CONTROL_BITS = 6, CONTROL_WORDS = CONTROL_AXES / 64 };

typedef struct {
    const uint64_t *masks, *control;
    const uint8_t *input, *output;
    size_t words, fixed;
    unsigned output_zero;
} ControlFixture;

static unsigned packed_bit(const uint64_t *bits, size_t index)
{
    return (unsigned)((bits[index / 64] >> (index % 64)) & 1);
}

static void packed_put(uint64_t *bits, size_t index, unsigned value)
{
    bits[index / 64] |= (uint64_t)value << (index % 64);
}

static unsigned parity_word(uint64_t word)
{
    unsigned result = 0;
    for (; word; word &= word - 1)
        result ^= 1;
    return result;
}

typedef struct {
    const MeshAffineGF2Input *model;
    bool constraints;
} BinarySystemFixture;

static int64_t gf2_eliminate_packed(const void *fixture, size_t unused, size_t words)
{
    const BinarySystemFixture *f = fixture;
    const MeshAffineGF2Input *model = f->model;
    (void)unused;
    const size_t stride = words + 1, rows = model->rows;
    uint64_t *augmented = malloc(rows * stride * sizeof *augmented);
    if (!augmented)
        exit(1);
    for (size_t i = 0; i < rows; ++i) {
        memcpy(augmented + i * stride, model->matrix + i * words, words * sizeof *augmented);
        augmented[i * stride + words] = f->constraints ? packed_bit(model->bias, i) : 0;
    }
    size_t rank = 0;
    for (size_t col = 0; col < model->cols && rank < rows; ++col) {
        size_t pivot = rank;
        while (pivot < rows && !packed_bit(augmented + pivot * stride, col))
            ++pivot;
        if (pivot == rows)
            continue;
        uint64_t *basis = augmented + rank * stride;
        uint64_t *chosen = augmented + pivot * stride;
        for (size_t j = 0; j < stride; ++j) {
            const uint64_t x = basis[j];
            basis[j] = chosen[j];
            chosen[j] = x;
        }
        for (size_t i = rank + 1; i < rows; ++i) {
            uint64_t *row = augmented + i * stride;
            if (packed_bit(row, col))
                for (size_t j = col / 64; j < stride; ++j)
                    row[j] ^= basis[j];
        }
        ++rank;
    }
    bool consistent = true;
    for (size_t i = rank; i < rows && consistent; ++i)
        consistent = augmented[i * stride + words] == 0;
    free(augmented);
    const size_t power = f->constraints ? model->cols - rank : rank;
    if (power > 62)
        exit(2);
    return consistent ? INT64_C(1) << power : 0;
}

static int64_t gf2_enumerate(const void *fixture, size_t axes, size_t unused)
{
    const BinarySystemFixture *f = fixture;
    const MeshAffineGF2Input *model = f->model;
    (void)unused;
    const uint64_t points = UINT64_C(1) << axes;
    uint8_t *seen = f->constraints ? NULL : calloc((size_t)1 << model->rows, sizeof *seen);
    if (!f->constraints && !seen)
        exit(1);
    int64_t result = 0;
    for (uint64_t x = 0; x < points; ++x) {
        size_t image = 0;
        bool consistent = true;
        for (size_t row = 0; row < model->rows; ++row) {
            const unsigned bit = parity_word(x & model->matrix[row]) ^ packed_bit(model->bias, row);
            if (f->constraints && bit) {
                consistent = false;
                break;
            }
            image |= (size_t)bit << row;
        }
        if (f->constraints) {
            result += consistent;
        } else {
            result += !seen[image];
            seen[image] = 1;
        }
    }
    free(seen);
    return result;
}

enum { GF2_AXES = 256, GF2_WORDS = GF2_AXES / 64 };

static void gf2_case(bool constraints, size_t rows, size_t cols, size_t rank,
                     unsigned fill, bool inconsistent, uint32_t seed)
{
    const double started = now();
    const size_t words = (cols + 63) / 64, result_words = (rows + 63) / 64;
    uint64_t ids[GF2_AXES], labels[GF2_AXES], bias[GF2_WORDS] = {0}, witness[GF2_WORDS];
    uint64_t *matrix = calloc(rows * words, sizeof *matrix);
    if (!matrix)
        exit(1);
    uint32_t random = seed;
    const size_t rotation = matrix_word(&random) % cols;
    for (size_t i = 0; i < cols; ++i)
        ids[i] = 9 + 3 * i;
    for (size_t i = 0; i < rows; ++i)
        labels[i] = 7 + 5 * i;
    for (size_t w = 0; w < words; ++w) {
        const uint64_t low = matrix_word(&random);
        const uint64_t high = matrix_word(&random);
        witness[w] = (high << 32) | low;
    }
    for (size_t i = 0; i < rank; ++i) {
        uint64_t *row = matrix + i * words;
        packed_put(row, (i + rotation) % cols, 1);
        for (size_t j = rank; j < cols; ++j)
            packed_put(row, (j + rotation) % cols, (matrix_word(&random) >> 24) < fill);
    }
    for (size_t i = rank; i < rows; ++i) {
        uint64_t *row = matrix + i * words;
        for (size_t j = 0; j < rank; ++j)
            if ((matrix_word(&random) >> 24) < fill)
                for (size_t w = 0; w < words; ++w)
                    row[w] ^= matrix[j * words + w];
    }
    if (inconsistent)
        memcpy(matrix + (rows - 1) * words, matrix, words * sizeof(uint64_t));
    for (size_t i = 0; i < rows; ++i) {
        unsigned bit = 0;
        for (size_t w = 0; w < words; ++w)
            bit ^= parity_word(matrix[i * words + w] & witness[w]);
        packed_put(bias, i, bit ^ (inconsistent && i + 1 == rows));
    }
    const MeshAffineGF2Input model = {rows, cols, ids, labels, matrix, bias};
    const BinarySystemFixture fixture = {&model, constraints};
    const double construction = now() - started;
    const size_t bytes = (rows + cols + rows * words + result_words) * sizeof(uint64_t);
    const size_t structured = rows * (words + 1) * sizeof(uint64_t) + sizeof(int64_t);
    const size_t power = constraints ? cols - rank : rank;
    const int64_t expected = inconsistent ? 0 : INT64_C(1) << power;
    if (gf2_eliminate_packed(&fixture, cols, words) != expected)
        exit(2);
    char label[192];
    snprintf(label, sizeof label, "%s rows=%zu cols=%zu rank=%zu fill=%u consistent=%s width=1 seed=%u logical=2^%zu",
             constraints ? "binary_constraints" : "affine_image", rows, cols, rank, fill,
             inconsistent ? "no" : "yes", (unsigned)seed, cols);
    ScalarCase sample = {label, constraints ? "S11.constraints.count.v1" : "S10.affine.image_count.v1",
                         {.operation_id = constraints ? "constraints.count" : "map.image_count"},
                         &fixture, cols, words, bytes, PROCESS_BYTES, structured, construction, 0,
                         gf2_eliminate_packed, rows <= 16 && cols <= 16 ? gf2_enumerate : NULL, NULL, 0};
    run_process_case(&sample, constraints ? "bool.constraints@1" : "bool.affine@1", &model, sizeof model);
    free(matrix);
}

static int64_t control_context_count(const void *fixture, size_t axes, size_t k)
{
    const ControlFixture *f = fixture;
    size_t eligible = 0;
    for (size_t s = 0; s < ((size_t)1 << k); ++s) {
        const uint64_t *mask = f->masks + s * f->words;
        bool valid = true;
        for (size_t i = 0; i < f->fixed && valid; ++i)
            valid = (f->input[i] ^ packed_bit(mask, k + i)) == f->output[i];
        eligible += valid;
    }
    /* In each eligible context, the output's first bit fixes the
     * common parity coordinate, and then all k control bits follow. */
    return (int64_t)eligible * (INT64_C(1) << (axes - k - f->fixed - 1));
}

static int64_t control_enumerate(const void *fixture, size_t axes, size_t k)
{
    const ControlFixture *f = fixture;
    const uint64_t points = UINT64_C(1) << axes;
    int64_t result = 0;
    for (uint64_t x = 0; x < points; ++x) {
        bool valid = true;
        for (size_t i = 0; i < f->fixed && valid; ++i)
            valid = packed_bit(&x, k + i) == f->input[i];
        if (!valid)
            continue;
        size_t context = 0;
        for (size_t i = 0; i < k; ++i)
            context |= (size_t)parity_word(x & f->control[i]) << i;
        const uint64_t y = x ^ f->masks[context];
        valid = packed_bit(&y, 0) == f->output_zero;
        for (size_t i = 0; i < f->fixed && valid; ++i)
            valid = packed_bit(&y, k + i) == f->output[i];
        result += valid;
    }
    return result;
}

static void control_case(size_t axes, size_t k, size_t fixed, uint32_t seed)
{
    const double started = now();
    const size_t words = (axes + 63) / 64, contexts = (size_t)1 << k;
    uint64_t ids[CONTROL_AXES], rows[CONTROL_AXES];
    uint64_t coefficients[CONTROL_BITS * CONTROL_WORDS] = {0};
    uint64_t masks[(1 << CONTROL_BITS) * CONTROL_WORDS] = {0};
    uint64_t input_rows[CONTROL_AXES * CONTROL_WORDS] = {0}, output_rows[CONTROL_AXES * CONTROL_WORDS] = {0};
    uint64_t input_rhs[CONTROL_WORDS] = {0}, output_rhs[CONTROL_WORDS] = {0};
    uint8_t input[CONTROL_AXES], output[CONTROL_AXES];
    uint32_t random = seed;
    for (size_t i = 0; i < axes; ++i) {
        ids[i] = 5 + 3 * i;
        rows[i] = 9 + 7 * i;
    }
    for (size_t i = 0; i < k; ++i) {
        packed_put(coefficients + i * words, i, 1);
        packed_put(coefficients + i * words, axes - 1, 1);
    }
    for (size_t i = 0; i < fixed; ++i) {
        input[i] = (uint8_t)((matrix_word(&random) >> 16) & 1);
        output[i] = (uint8_t)((matrix_word(&random) >> 16) & 1);
        packed_put(input_rows + i * words, k + i, 1);
        packed_put(output_rows + i * words, k + i, 1);
        packed_put(input_rhs, i, input[i]);
        packed_put(output_rhs, i, output[i]);
    }
    const unsigned output_zero = (matrix_word(&random) >> 16) & 1;
    packed_put(output_rows + fixed * words, 0, 1);
    packed_put(output_rhs, fixed, output_zero);
    const size_t good = seed % contexts;
    for (size_t s = 0; s < contexts; ++s) {
        const bool reject = s != good && (s == (good ^ 1) || (matrix_word(&random) >> 30) == 0);
        const size_t changed = matrix_word(&random) % fixed;
        for (size_t i = 0; i < axes; ++i) {
            unsigned bit = (matrix_word(&random) >> 16) & 1;
            if (i >= k && i < k + fixed) {
                const size_t row = i - k;
                bit = input[row] ^ output[row] ^ (reject && row == changed);
            }
            packed_put(masks + s * words, i, bit);
        }
    }
    const MeshControlXorInput model = {axes, k, ids, coefficients, masks};
    const MeshConstraintsInput x = {fixed, axes, ids, rows, input_rows, input_rhs};
    const MeshConstraintsInput y = {fixed + 1, axes, ids, rows, output_rows, output_rhs};
    const ControlFixture fixture = {masks, coefficients, input, output, words, fixed, output_zero};
    const double construction = now() - started;
    const size_t bytes = (axes + fixed + 1 + (k + contexts + 2 * fixed + 1) * words +
                          (fixed + 63) / 64 + (fixed + 64) / 64) * sizeof(uint64_t) + 2 * fixed;
    char label[180];
    snprintf(label, sizeof label, "control_constraints n=%zu controls=%zu fixed=%zu contexts=%zu width=1 seed=%u logical=2^%zu",
             axes, k, fixed, contexts, (unsigned)seed, axes);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = PROCESS_BYTES - bytes;
    MeshContext *ctx = NULL;
    MeshValue *map = NULL, *lo = NULL, *hi = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "bool.control_xor@1", &model, sizeof model, &map));
    CHECK(mesh_value_import(ctx, "bool.constraints@1", &x, sizeof x, &lo));
    CHECK(mesh_value_import(ctx, "bool.constraints@1", &y, sizeof y, &hi));
    const double import = now() - import_start;
    const MeshValue *args[] = {map, lo, hi};
    const ScalarCase sample = {label, "S12.control.count_constraints.v1", {.operation_id = "map.count_constraints"},
                               &fixture, axes, k, bytes, PROCESS_BYTES, sizeof(int64_t), construction, import,
                               control_context_count, axes <= 16 ? control_enumerate : NULL, NULL, 0};
    compare_scalar_inputs(ctx, args, 3, &sample);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(map);
    CHECK(mesh_context_destroy(ctx));
}

typedef struct {
    const int64_t *values;
    const bool *infinite;
} TropicalFixture;

static int64_t tropical_separated_minimum(const void *fixture, size_t axes, size_t rank)
{
    const TropicalFixture *f = fixture;
    int64_t best = INT64_MAX;
    for (size_t r = 0; r < rank; ++r) {
        int64_t value = 0;
        for (size_t i = 0; i < axes; ++i) {
            const size_t j = 2 * (r * axes + i);
            int64_t local = f->values[j];
            if (!f->infinite[j + 1] && f->values[j + 1] < local)
                local = f->values[j + 1];
            value += local;
        }
        if (value < best)
            best = value;
    }
    return best;
}

static int64_t tropical_enumerate(const void *fixture, size_t axes, size_t rank)
{
    const TropicalFixture *f = fixture;
    int64_t best = INT64_MAX;
    for (uint64_t point = 0; point < (UINT64_C(1) << axes); ++point)
        for (size_t r = 0; r < rank; ++r) {
            int64_t value = 0;
            bool feasible = true;
            for (size_t i = 0; i < axes; ++i) {
                const size_t j = 2 * (r * axes + i) + (size_t)((point >> i) & 1);
                if (f->infinite[j]) {
                    feasible = false;
                    break;
                }
                value += f->values[j];
            }
            if (feasible && value < best)
                best = value;
        }
    return best;
}

enum { TROPICAL_AXES = 128, TROPICAL_RANK = 4 };

static void tropical_case(size_t axes, size_t rank, unsigned width, uint32_t seed)
{
    const double started = now();
    const size_t count = 2 * axes * rank;
    uint64_t ids[TROPICAL_AXES], arities[TROPICAL_AXES];
    int64_t coefficients[2 * TROPICAL_AXES * TROPICAL_RANK];
    bool infinite[2 * TROPICAL_AXES * TROPICAL_RANK] = {false};
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    for (size_t i = 0; i < axes; ++i) {
        ids[i] = 5 + 3 * i;
        arities[i] = 2;
    }
    size_t absent = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t word = matrix_word(&random);
        infinite[i] = (i & 1) && (word >> 30) == 0;
        coefficients[i] = (word & 128) ? -(int64_t)(word & largest) : (int64_t)(word & largest);
        absent += infinite[i];
    }
    coefficients[0] = -(INT64_C(1) << (width - 1));
    const MeshTropicalI64Input model = {{ids, arities, axes, rank, coefficients, count}, infinite, count};
    const TropicalFixture fixture = {coefficients, infinite};
    const double construction = now() - started;
    const size_t bytes = 2 * axes * sizeof(uint64_t) + count * (sizeof(int64_t) + sizeof(bool));
    char label[164];
    snprintf(label, sizeof label, "tropical_minimum n=%zu rank=%zu width=%u seed=%u infinite=%zu logical=2^%zu",
             axes, rank, width, (unsigned)seed, absent, axes);
    const MeshAttr mode = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "min"};
    ScalarCase sample = {label, "S34.tropical.extrema.v1", {"function.extrema", &mode, 1}, &fixture,
                         axes, rank, bytes, PROCESS_BYTES, sizeof(int64_t), construction, 0,
                         tropical_separated_minimum, axes <= 16 ? tropical_enumerate : NULL, NULL, 0};
    run_process_case(&sample, "function.cp_tropical@1", &model, sizeof model);
}

static int64_t dag_propagate(const void *fixture, size_t vertices, size_t unused)
{
    const MeshNumericDagInput *graph = fixture;
    (void)unused;
    int64_t *totals = calloc(vertices, sizeof *totals);
    if (!totals)
        exit(1);
    totals[0] = 1;
    for (size_t i = 0; i < graph->edge_count; ++i) {
        const MeshNumericDagEdge *edge = &graph->edges[i];
        totals[edge->to] += totals[edge->from] * *edge->weight.numerator.limbs;
    }
    const int64_t result = totals[vertices - 1];
    free(totals);
    return result;
}

static int64_t dag_enumerate(const void *fixture, size_t unused, size_t branches)
{
    const MeshNumericDagInput *graph = fixture;
    (void)unused;
    const uint64_t paths = UINT64_C(1) << branches;
    int64_t result = 0;
    for (uint64_t path = 0; path < paths; ++path) {
        uint64_t decisions = path;
        int64_t weight = 1;
        for (size_t i = 0; i < graph->edge_count;) {
            const MeshNumericDagEdge *edge = &graph->edges[i++];
            if (i < graph->edge_count && graph->edges[i].from == edge->from) {
                if (decisions & 1)
                    edge = &graph->edges[i];
                decisions >>= 1;
                ++i;
            }
            weight *= *edge->weight.numerator.limbs;
        }
        result += weight;
    }
    return result;
}

static void dag_case(size_t n, size_t branches, unsigned width, uint32_t seed)
{
    const double start = now();
    const size_t count = n - 1 + branches, source = 0, sink_index = n - 1;
    MeshNumericDagEdge *edges = malloc(count * sizeof *edges);
    if (!edges)
        exit(1);
    uint32_t random = seed;
    const uint32_t one = 1, leading = UINT32_C(1) << (width - 1);
    const uint32_t first_weight = leading + matrix_word(&random) % leading;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput heavy = {.numerator = {1, 1, &first_weight}};
    edges[0] = (MeshNumericDagEdge){0, 1, heavy};
    size_t at = 1, vertex = 1;
    for (size_t b = 0; b < branches; ++b) {
        const size_t lo = 1 + b * (n - 2) / branches;
        const size_t end = 1 + (b + 1) * (n - 2) / branches;
        const size_t split = lo + matrix_word(&random) % (end - lo);
        for (; vertex <= split; ++vertex)
            edges[at++] = (MeshNumericDagEdge){vertex, vertex + 1, unit};
        edges[at++] = (MeshNumericDagEdge){split, split + 1, unit};
    }
    for (; vertex < n - 1; ++vertex)
        edges[at++] = (MeshNumericDagEdge){vertex, vertex + 1, unit};
    if (at != count)
        exit(2);
    const MeshNumericDagInput model = {MESH_DOMAIN_NAT, n, count, 1, 1, edges, &source, &sink_index};
    const double construction = now() - start;
    const uint64_t paths = UINT64_C(1) << branches;
    if (dag_propagate(&model, n, 0) != (int64_t)(paths * first_weight))
        exit(2);
    const bool enumerate = paths * count <= (UINT64_C(1) << 18);
    const size_t bytes = count * sizeof *edges + sizeof one + sizeof first_weight + 2 * sizeof(size_t);
    char label[160], skipped[80];
    snprintf(label, sizeof label, "dag_paths vertices=%zu edges=%zu branches=%zu width=%u seed=%u logical_paths=%" PRIu64,
             n, count, branches, width, (unsigned)seed, paths);
    snprintf(skipped, sizeof skipped, "not_run_analytic_%" PRIu64 "_paths", paths);
    ScalarCase sample = {label, "S35.numeric_dag.path_total.v1", {.operation_id = "graph.path_total"}, &model,
                         n, branches, bytes, PROCESS_BYTES, (n + 1) * sizeof(int64_t), construction, 0,
                         dag_propagate, enumerate ? dag_enumerate : NULL, skipped, 0};
    run_process_case(&sample, "graph.dag@1/numeric-input", &model, sizeof model);
    free(edges);
}

typedef struct {
    const uint64_t *coefficients, *initial;
    uint64_t index;
} RecurrenceFixture;

static int64_t recurrence_iterate(const void *fixture, size_t order, size_t structure)
{
    const RecurrenceFixture *f = fixture;
    (void)structure;
    uint64_t window[RECURRENCE_MAX_ORDER];
    memcpy(window, f->initial, order * sizeof *window);
    for (uint64_t i = order; i <= f->index; ++i) {
        const size_t first = (size_t)(i % order);
        uint64_t sum = 0;
        for (size_t j = 0; j < order; ++j)
            sum += f->coefficients[j] * window[(first + j) % order];
        window[first] = sum % RECURRENCE_MODULUS;
    }
    return (int64_t)window[f->index % order];
}

/* Convolve and reduce by x^order - sum(c[j] * x^j). At this modulus and
 * maximum order, every sum of unreduced products fits in uint64_t. */
static void recurrence_poly_product(const uint64_t *a, const uint64_t *b, const uint64_t *c,
                                    size_t order, uint64_t *out)
{
    uint64_t terms[2 * RECURRENCE_MAX_ORDER - 1] = {0};
    for (size_t i = 0; i < order; ++i)
        for (size_t j = 0; j < order; ++j)
            terms[i + j] += a[i] * b[j];
    for (size_t i = 2 * order - 1; i > order; --i) {
        const size_t degree = i - 1;
        const uint64_t leading = terms[degree] % RECURRENCE_MODULUS;
        for (size_t j = 0; j < order; ++j)
            terms[degree - order + j] += leading * c[j];
    }
    for (size_t j = 0; j < order; ++j)
        out[j] = terms[j] % RECURRENCE_MODULUS;
}

static int64_t recurrence_power(const void *fixture, size_t order, size_t structure)
{
    const RecurrenceFixture *f = fixture;
    (void)structure;
    uint64_t power[RECURRENCE_MAX_ORDER] = {0}, acc[RECURRENCE_MAX_ORDER] = {1};
    if (order == 1)
        power[0] = f->coefficients[0];
    else
        power[1] = 1;
    for (uint64_t k = f->index; k; k >>= 1) {
        if (k & 1)
            recurrence_poly_product(acc, power, f->coefficients, order, acc);
        if (k > 1)
            recurrence_poly_product(power, power, f->coefficients, order, power);
    }
    uint64_t result = 0;
    for (size_t j = 0; j < order; ++j)
        result += acc[j] * f->initial[j];
    return (int64_t)(result % RECURRENCE_MODULUS);
}

static void recurrence_case(size_t order, uint64_t index, unsigned width, uint32_t seed)
{
    enum { EXPLICIT_INDEX_LIMIT = 4096 };
    uint64_t coeffs[RECURRENCE_MAX_ORDER], initial[RECURRENCE_MAX_ORDER];
    const double t0 = now();
    const uint32_t mask = (UINT32_C(1) << width) - 1;
    uint32_t state = seed;
    for (size_t i = 0; i < order; ++i) {
        coeffs[i] = 1 + (matrix_word(&state) >> 16) % mask;
        initial[i] = (matrix_word(&state) >> 16) & mask;
    }
    coeffs[0] = (mask + 1) / 2;
    const RecurrenceFixture f = {coeffs, initial, index};
    const MeshModularRecurrenceInput model = {order, RECURRENCE_MODULUS, coeffs, initial};
    const MeshAttr at = {.key = "n", .kind = MESH_ATTR_U64, .as.u64 = index};
    const double construction = now() - t0;
    char label[192];
    snprintf(label, sizeof label,
             "recurrence order=%zu index=%" PRIu64 " modulus=%u width=%u seed=%u logical_terms=%" PRIu64
             " explicit_index_limit=%u",
             order, index, (unsigned)RECURRENCE_MODULUS, width, (unsigned)seed, index + 1,
             (unsigned)EXPLICIT_INDEX_LIMIT);
    ScalarCase sample = {label, "S30", {"sequence.term", &at, 1}, &f, order, 0,
                         2 * order * sizeof *coeffs + sizeof index, PROCESS_BYTES,
                         (4 * RECURRENCE_MAX_ORDER - 1) * sizeof(uint64_t) + sizeof(int64_t),
                         construction, 0, recurrence_power, index <= EXPLICIT_INDEX_LIMIT ? recurrence_iterate : NULL,
                         "not_run_analytic_index_above_limit", 0};
    run_process_case(&sample, "sequence.linear_recurrence@1/modular-input", &model, sizeof model);
}

typedef struct {
    const size_t *transitions;
    const uint8_t *accept;
    const uint64_t *word;
    size_t states, start, length;
    uint64_t repeats;
} AutomatonFixture;

static size_t automaton_step(const AutomatonFixture *f, size_t state)
{
    for (size_t j = 0; j < f->length; ++j)
        state = f->transitions[f->word[j] * f->states + state];
    return state;
}

static size_t automaton_walk(const AutomatonFixture *f, size_t state, uint64_t repeats)
{
    for (; repeats; --repeats)
        state = automaton_step(f, state);
    return state;
}

static int64_t automaton_explicit(const void *fixture, size_t states, size_t structure)
{
    const AutomatonFixture *f = fixture;
    (void)states;
    (void)structure;
    return f->accept[automaton_walk(f, f->start, f->repeats)];
}

static int64_t automaton_cycle(const void *fixture, size_t states, size_t structure)
{
    const AutomatonFixture *f = fixture;
    if (f->repeats <= states)
        return automaton_explicit(f, states, structure);
    size_t slow = automaton_step(f, f->start), fast = automaton_step(f, slow);
    while (slow != fast) {
        slow = automaton_step(f, slow);
        fast = automaton_step(f, automaton_step(f, fast));
    }
    size_t prefix = 0;
    for (slow = f->start; slow != fast; ++prefix) {
        slow = automaton_step(f, slow);
        fast = automaton_step(f, fast);
    }
    size_t period = 1;
    for (fast = automaton_step(f, slow); slow != fast; ++period)
        fast = automaton_step(f, fast);
    return f->accept[automaton_walk(f, slow, (f->repeats - prefix) % period)];
}

static void automaton_case(size_t states, size_t alphabet, size_t length, uint64_t repeats, uint32_t seed)
{
    enum { EXPLICIT_SYMBOL_LIMIT = 65536, MAX_WORD_LENGTH = 16 };
    uint64_t word[MAX_WORD_LENGTH];
    const double t0 = now();
    size_t *transitions = calloc(states * alphabet, sizeof *transitions);
    uint8_t *accept = malloc(states * sizeof *accept);
    if (!transitions || !accept)
        exit(1);
    uint32_t random = seed;
    for (size_t symbol = 0; symbol < alphabet; ++symbol) {
        size_t *map = transitions + symbol * states;
        for (size_t i = 0; i < states; ++i)
            map[i] = i;
        for (size_t remaining = states; remaining > 1; --remaining) {
            const size_t j = (matrix_word(&random) >> 8) % remaining;
            const size_t last = map[remaining - 1];
            map[remaining - 1] = map[j];
            map[j] = last;
        }
    }
    for (size_t i = 0; i < states; ++i)
        accept[i] = (matrix_word(&random) >> 17) & 1;
    for (size_t j = 0; j < length; ++j)
        word[j] = (matrix_word(&random) >> 17) % alphabet;
    const size_t start = (matrix_word(&random) >> 8) % states;
    const AutomatonFixture f = {transitions, accept, word, states, start, length, repeats};
    const MeshDeterministicAutomatonInput model = {states, alphabet, start, transitions, accept};
    const MeshAttr attrs[] = {
        {.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, length}},
        {.key = "repeat", .kind = MESH_ATTR_U64, .as.u64 = repeats},
    };
    const double construction = now() - t0;
    char label[192];
    snprintf(label, sizeof label,
             "automaton states=%zu alphabet=%zu word=%zu repeats=%" PRIu64 " width=1 seed=%u logical_symbols=%" PRIu64
             " explicit_symbol_limit=%u", states, alphabet, length, repeats, (unsigned)seed,
             repeats * length, (unsigned)EXPLICIT_SYMBOL_LIMIT);
    const size_t bytes = states * (alphabet * sizeof *transitions + sizeof *accept) + length * sizeof *word;
    ScalarCase sample = {label, "S31", {"automata.repeat_word", attrs, 2}, &f, states, alphabet,
                         bytes, PROCESS_BYTES, sizeof(int64_t), construction, 0, automaton_cycle,
                         repeats <= EXPLICIT_SYMBOL_LIMIT / length ? automaton_explicit : NULL,
                         "not_run_analytic_symbols_above_limit", 0};
    run_process_case(&sample, "automata.weighted@1", &model, sizeof model);
    free(accept);
    free(transitions);
}

enum { PGF_MAX_GROUPS = 128, PGF_MAX_CUTOFF = 32, PGF_EXPLICIT_TRIALS = 8192 };

typedef struct {
    const MeshBernoulliGroup *groups;
    uint64_t trials;
} PgfFixture;

static uint64_t uint_power(uint64_t base, uint64_t exponent)
{
    uint64_t out = 1;
    for (; exponent; --exponent)
        out *= base;
    return out;
}

static int64_t pgf_grouped(const void *fixture, size_t groups, size_t cutoff)
{
    const PgfFixture *f = fixture;
    uint64_t distribution[PGF_MAX_CUTOFF + 1] = {1}, shift = 0;
    for (size_t g = 0; g < groups; ++g) {
        const MeshBernoulliGroup row = f->groups[g];
        if (!row.numerator)
            continue;
        if (row.numerator == row.denominator) {
            shift += row.repeat;
            continue;
        }
        uint64_t next[PGF_MAX_CUTOFF + 1] = {0}, choose = 1;
        for (size_t j = 0; j <= cutoff && j <= row.repeat; ++j) {
            const uint64_t term = choose * uint_power(row.numerator, j) *
                                  uint_power(row.denominator - row.numerator, row.repeat - j);
            for (size_t i = 0; i <= cutoff - j; ++i)
                next[i + j] += term * distribution[i];
            choose = choose * (row.repeat - j) / (j + 1);
        }
        memcpy(distribution, next, sizeof distribution);
    }
    uint64_t result = 0;
    if (shift <= cutoff)
        for (size_t j = 0; j <= cutoff - shift; ++j)
            result += distribution[j];
    return (int64_t)result;
}

typedef struct {
    uint64_t failure, success;
} TrialWeights;

static int64_t pgf_explicit(const void *fixture, size_t groups, size_t cutoff)
{
    const PgfFixture *f = fixture;
    TrialWeights *rows = malloc((size_t)f->trials * sizeof *rows);
    if (!rows)
        exit(1);
    size_t count = 0;
    for (size_t g = 0; g < groups; ++g) {
        const MeshBernoulliGroup row = f->groups[g];
        for (uint64_t j = 0; j < row.repeat; ++j)
            rows[count++] = (TrialWeights){row.denominator - row.numerator, row.numerator};
    }
    uint64_t distribution[PGF_MAX_CUTOFF + 1] = {1};
    for (size_t i = 0; i < count; ++i) {
        for (size_t j = cutoff; j > 0; --j)
            distribution[j] = rows[i].failure * distribution[j] + rows[i].success * distribution[j - 1];
        distribution[0] *= rows[i].failure;
    }
    uint64_t result = 0;
    for (size_t j = 0; j <= cutoff; ++j)
        result += distribution[j];
    free(rows);
    return (int64_t)result;
}

static void pgf_case(size_t groups, size_t uncertain, size_t cutoff, unsigned bits, uint64_t failures, uint32_t seed)
{
    MeshBernoulliGroup data[PGF_MAX_GROUPS];
    const double t0 = now();
    const uint64_t divisor = UINT64_C(1) << bits, forced = 1 + seed % 2;
    uint32_t random = seed;
    for (size_t i = 0; i < uncertain; ++i)
        data[i] = (MeshBernoulliGroup){2, 1 | ((matrix_word(&random) >> 16) & (divisor - 1)), divisor};
    data[uncertain] = (MeshBernoulliGroup){forced, 1, 1};
    const size_t zero_groups = groups - uncertain - 1;
    for (size_t i = 0; i < zero_groups; ++i)
        data[uncertain + 1 + i] = (MeshBernoulliGroup){failures / zero_groups + (i < failures % zero_groups), 0, 1};
    const uint64_t trials = 2 * uncertain + forced + failures;
    const PgfFixture fixture = {data, trials};
    const MeshBernoulliPgfInput model = {groups, data};
    const MeshAttr k = {.key = "k", .kind = MESH_ATTR_U64, .as.u64 = cutoff};
    const double construction = now() - t0;
    const size_t bytes = groups * sizeof *data + sizeof k.as.u64;
    const uint64_t explicit_bytes = bytes + trials * sizeof(TrialWeights) +
                                    (PGF_MAX_CUTOFF + 1) * sizeof(uint64_t);
    const bool enumerate = trials <= PGF_EXPLICIT_TRIALS && explicit_bytes <= PROCESS_BYTES;
    const char *skip = explicit_bytes > PROCESS_BYTES ? "refused_by_byte_cap" : "not_run_analytic_trials_above_limit";
    char label[256];
    snprintf(label, sizeof label,
             "bernoulli groups=%zu uncertain=%zu cutoff=%zu width=%u seed=%u certain_successes=%" PRIu64
             " logical_trials=%" PRIu64 " explicit_required_bytes=%" PRIu64,
             groups, uncertain, cutoff, bits, (unsigned)seed, forced, trials, explicit_bytes);
    ScalarCase sample = {label, "S38", {"distribution.cdf_prefix", &k, 1}, &fixture, groups, cutoff,
                         bytes, PROCESS_BYTES, 2 * (PGF_MAX_CUTOFF + 1) * sizeof(uint64_t),
                         construction, 0, pgf_grouped, enumerate ? pgf_explicit : NULL,
                         skip, UINT64_C(1) << (2 * uncertain * bits)};
    run_process_case(&sample, "distribution.bernoulli_pgf@1", &model, sizeof model);
}

enum { MARKOV_MAX_STATES = 24, MARKOV_EXPLICIT_STEPS = 4096 };

typedef struct {
    const uint64_t *transitions;
    const int64_t *rewards;
    uint64_t steps, denominator;
    size_t start;
} MarkovFixture;

static int64_t markov_reward(const uint64_t *distribution, const int64_t *rewards, size_t n)
{
    int64_t result = 0;
    for (size_t i = 0; i < n; ++i)
        result += (int64_t)distribution[i] * rewards[i];
    return result;
}

static int64_t markov_sequential(const void *fixture, size_t states, size_t support)
{
    const MarkovFixture *f = fixture;
    (void)support;
    uint64_t distribution[MARKOV_MAX_STATES] = {0};
    distribution[f->start] = 1;
    for (uint64_t step = 0; step < f->steps; ++step) {
        uint64_t next[MARKOV_MAX_STATES] = {0};
        for (size_t i = 0; i < states; ++i)
            for (size_t j = 0; j < states; ++j)
                next[j] += distribution[i] * f->transitions[i * states + j];
        memcpy(distribution, next, states * sizeof *distribution);
    }
    return markov_reward(distribution, f->rewards, states);
}

static void cyclic_multiply(const uint64_t *a, const uint64_t *b, size_t states, uint64_t *out)
{
    uint64_t product[MARKOV_MAX_STATES] = {0};
    for (size_t i = 0; i < states; ++i)
        for (size_t j = 0; j < states; ++j)
            product[(i + j) % states] += a[i] * b[j];
    memcpy(out, product, states * sizeof *out);
}

static int64_t markov_cyclic(const void *fixture, size_t states, size_t support)
{
    const MarkovFixture *f = fixture;
    if (support == 1 && f->denominator == 1) {
        size_t offset = 0;
        while (!f->transitions[offset])
            ++offset;
        return f->rewards[(f->start + (f->steps % states) * offset) % states];
    }
    uint64_t distribution[MARKOV_MAX_STATES] = {0}, power[MARKOV_MAX_STATES];
    distribution[f->start] = 1;
    memcpy(power, f->transitions, states * sizeof *power);
    for (uint64_t steps = f->steps; steps; steps >>= 1) {
        if (steps & 1)
            cyclic_multiply(distribution, power, states, distribution);
        if (steps > 1)
            cyclic_multiply(power, power, states, power);
    }
    return markov_reward(distribution, f->rewards, states);
}

static void markov_case(size_t states, size_t support, uint64_t steps, unsigned bits, uint32_t seed)
{
    const double t0 = now();
    const uint64_t denominator = UINT64_C(1) << bits;
    uint64_t matrix[MARKOV_MAX_STATES * MARKOV_MAX_STATES] = {0};
    uint64_t matrix_den[MARKOV_MAX_STATES * MARKOV_MAX_STATES];
    uint64_t initial[MARKOV_MAX_STATES] = {0}, one[MARKOV_MAX_STATES];
    uint64_t magnitude[MARKOV_MAX_STATES], negative[MARKOV_MAX_STATES];
    int64_t reward[MARKOV_MAX_STATES];
    uint32_t random = seed;
    const size_t start = (matrix_word(&random) >> 16) % states;
    initial[start] = 1;
    for (size_t i = 0; i < states; ++i) {
        one[i] = 1;
        magnitude[i] = 1 + ((matrix_word(&random) >> 16) & 511u);
        negative[i] = matrix_word(&random) >> 31;
        reward[i] = negative[i] ? -(int64_t)magnitude[i] : (int64_t)magnitude[i];
    }
    for (size_t i = 0; i < states * states; ++i)
        matrix_den[i] = denominator;
    uint64_t available = denominator;
    const size_t offset = (matrix_word(&random) >> 16) % states;
    for (size_t j = 0; j < support; ++j) {
        const size_t remaining = support - j - 1;
        const uint64_t entry = !remaining ? available : j == 0 ? 1 :
                               1 + (matrix_word(&random) >> 16) % (available - remaining);
        for (size_t i = 0; i < states; ++i)
            matrix[i * states + (i + offset + j) % states] = entry;
        available -= entry;
    }
    const MeshMarkovRationalInput model = {states, initial, one, matrix, matrix_den};
    const MarkovFixture fixture = {matrix, reward, steps, denominator, start};
    const MeshAttr attrs[] = {
        {.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = steps},
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {magnitude, states}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {one, states}},
        {.key = "negative", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {negative, states}},
    };
    const double construction = now() - t0;
    const size_t bytes = (2 * states * states + 4 * states + 1) * sizeof(uint64_t) + states * sizeof(int64_t);
    char label[192];
    snprintf(label, sizeof label,
             "markov states=%zu support=%zu steps=%" PRIu64 " probability_bits=%u seed=%u logical_updates=%" PRIu64,
             states, support, steps, bits, (unsigned)seed, steps * states * states);
    ScalarCase sample = {label, "S37", {"distribution.expectation", attrs, 4}, &fixture, states, support,
                         bytes, PROCESS_BYTES, 3 * MARKOV_MAX_STATES * sizeof(uint64_t),
                         construction, 0, markov_cyclic, steps <= MARKOV_EXPLICIT_STEPS ? markov_sequential : NULL,
                         "not_run_analytic_steps_above_limit", UINT64_C(1) << (bits * steps)};
    run_process_case(&sample, "distribution.markov@1", &model, sizeof model);
}

enum { STATS_MAX_DIMENSION = 24, STATS_MAX_PAIRS = 4 };

/* Center the rows before summing products. The fixture's symmetric pairs
 * and scaled deviations make both the mean and covariance integral. */
static void centered_moments(const int64_t *rows, const uint64_t *repeats, size_t groups,
                             size_t dimension, int64_t *output)
{
    int64_t total_weight = 0;
    for (size_t g = 0; g < groups; ++g)
        total_weight += repeats ? (int64_t)repeats[g] : 1;
    for (size_t i = 0; i < dimension; ++i) {
        int64_t sum = 0;
        for (size_t g = 0; g < groups; ++g)
            sum += (repeats ? (int64_t)repeats[g] : 1) * rows[g * dimension + i];
        if (sum % total_weight)
            exit(2);
        output[i] = sum / total_weight;
    }
    for (size_t i = 0; i < dimension; ++i)
        for (size_t j = 0; j < dimension; ++j) {
            int64_t sum = 0;
            for (size_t g = 0; g < groups; ++g) {
                const int64_t *row = rows + g * dimension;
                sum += (repeats ? (int64_t)repeats[g] : 1) * (row[i] - output[i]) * (row[j] - output[j]);
            }
            if (sum % total_weight)
                exit(2);
            output[dimension + i * dimension + j] = sum / total_weight;
        }
}

static void check_moments_i64(MeshContext *ctx, const MeshValue *value, const int64_t *expected, size_t dimension)
{
    const size_t lengths[] = {dimension, dimension * dimension};
    for (size_t i = 0; i < 2; ++i) {
        MeshValue *vector = NULL;
        MeshBlob blob = {0};
        CHECK(mesh_tuple_get(ctx, value, i, &vector));
        CHECK(mesh_value_export(ctx, vector, "array/row-major-i64", NULL, 0, &blob));
        if (blob.size != lengths[i] * sizeof *expected ||
            memcmp(blob.data, expected + (i ? dimension : 0), blob.size))
            exit(2);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(vector);
    }
}

static void stats_case(size_t dimension, size_t pairs, unsigned width, uint64_t copies, uint32_t seed)
{
    int64_t rows[2 * STATS_MAX_PAIRS * STATS_MAX_DIMENSION];
    uint64_t weights[2 * STATS_MAX_PAIRS], repeats[2 * STATS_MAX_PAIRS];
    const size_t groups = 2 * pairs, length = dimension * (1 + dimension);
    const size_t input_bytes = groups * (dimension * sizeof *rows + sizeof *weights + sizeof *repeats);
    const size_t output_bytes = length * sizeof(int64_t);
    const uint64_t records = copies * groups;
    const uint64_t explicit_bytes = records * dimension * sizeof *rows + input_bytes + output_bytes;
    const bool expand = explicit_bytes <= PROCESS_BYTES;
    double t0 = now();
    uint32_t random = seed;
    const int64_t scale = pairs == 1 ? 1 : 2;
    const uint32_t half = UINT32_C(1) << (width - 1);
    for (size_t i = 0; i < dimension; ++i) {
        const int64_t center = i ? (int64_t)((matrix_word(&random) >> 16) % half) - half / 2 : 0;
        for (size_t p = 0; p < pairs; ++p) {
            int64_t delta = (int64_t)((matrix_word(&random) >> 16) % half) * scale / 2;
            delta -= delta % scale;
            if (matrix_word(&random) & 128u)
                delta = -delta;
            if (!i && !p)
                delta = half;
            rows[(2 * p) * dimension + i] = center + delta;
            rows[(2 * p + 1) * dimension + i] = center - delta;
        }
    }
    for (size_t g = 0; g < groups; ++g) {
        weights[g] = 1;
        repeats[g] = copies;
    }
    const double construction = now() - t0;
    const MeshStatsInput model = {dimension, groups, rows, weights, repeats};
    const MeshRequest request = {.operation_id = "distribution.moments12"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = PROCESS_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *summary = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    t0 = now();
    CHECK(mesh_value_import(ctx, "stats.weighted_summary@1", &model, sizeof model, &summary));
    const double import = now() - t0;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    const MeshValue *args[] = {summary};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId in, out;
    t0 = now();
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &in));
    CHECK(mesh_graph_add(graph, &request, &in, 1, &out));
    CHECK(mesh_graph_set_outputs(graph, &out, 1));
    CHECK(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan));
    const double planning = now() - t0;
    const size_t planning_work = mesh_context_usage(ctx).charged_work - import_work;
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    printf("route=%s\n", (const char *)explanation.data);
    mesh_blob_release(ctx, &explanation);
    int64_t expected[STATS_MAX_DIMENSION * (1 + STATS_MAX_DIMENSION)];
    int64_t actual[STATS_MAX_DIMENSION * (1 + STATS_MAX_DIMENSION)];
    centered_moments(rows, repeats, groups, dimension, expected);
    double structured[REPS], emit_rows[REPS], scan[REPS], calls[3][REPS], exports[3][REPS];
    size_t work[3] = {0};
    for (size_t i = 0; i < REPS; ++i) {
        t0 = now();
        centered_moments(rows, repeats, groups, dimension, actual);
        structured[i] = now() - t0;
        if (memcmp(actual, expected, output_bytes))
            exit(2);
        if (expand) {
            t0 = now();
            int64_t *expanded = malloc((size_t)records * dimension * sizeof *expanded);
            if (!expanded)
                exit(1);
            for (size_t g = 0; g < groups; ++g)
                for (size_t r = 0; r < (size_t)copies; ++r)
                    memcpy(expanded + (g * (size_t)copies + r) * dimension,
                           rows + g * dimension, dimension * sizeof *rows);
            emit_rows[i] = now() - t0;
            t0 = now();
            centered_moments(expanded, NULL, (size_t)records, dimension, actual);
            scan[i] = now() - t0;
            if (memcmp(actual, expected, output_bytes))
                exit(2);
            free(expanded);
        }
        for (size_t method = 0; method < 3; ++method) {
            MeshValue *result = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            t0 = now();
            if (method == 0) CHECK(mesh_call_specialist(ctx, "S39", &request, args, 1, NULL, &result));
            else if (method == 1) CHECK(mesh_call(ctx, &request, args, 1, NULL, &result));
            else CHECK(mesh_plan_run(ctx, plan, args, 1, &result, 1));
            calls[method][i] = now() - t0;
            work[method] = mesh_context_usage(ctx).charged_work - before;
            t0 = now();
            check_moments_i64(ctx, result, expected, dimension);
            exports[method][i] = now() - t0;
            mesh_value_release(result);
        }
    }
    MeshValueInfo info;
    CHECK(mesh_value_describe(summary, &info));
    const MeshAccounting usage = mesh_context_usage(ctx);
    if (usage.peak_bytes > PROCESS_BYTES - input_bytes || input_bytes + output_bytes > PROCESS_BYTES)
        exit(2);
    int64_t checksum = 0;
    for (size_t i = 0; i < length; ++i)
        checksum += expected[i];
    printf("stats dimension=%zu groups=%zu width=%u copies=%" PRIu64 " seed=%u logical_records=%" PRIu64
           " input_bytes=%zu stored_bytes=%zu peak_bytes=%zu structured_peak_bytes=%zu"
           " explicit_required_bytes=%" PRIu64 " cap_bytes=%d output=%zu_i64:%zu checksum=%" PRId64
           " construction_us=%.3f import_us=%.3f plan_us=%.3f"
           " import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu",
           dimension, groups, width, copies, (unsigned)seed, records, input_bytes, info.stored_bytes,
           usage.peak_bytes, input_bytes + output_bytes, explicit_bytes, PROCESS_BYTES, length, output_bytes,
           checksum, construction * 1e6, import * 1e6, planning * 1e6, import_work, planning_work,
           work[0], work[1], work[2]);
    report("structured", structured);
    if (expand) {
        report("explicit_construction", emit_rows);
        report("explicit_scan", scan);
    } else {
        printf(" explicit=refused_by_byte_cap");
    }
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *decode[] = {"direct_export", "routed_export", "reuse_export"};
    for (size_t method = 0; method < 3; ++method) {
        report(methods[method], calls[method]);
        report(decode[method], exports[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(summary);
    CHECK(mesh_context_destroy(ctx));
}

enum { SYMBOLIC_AXES = 128, SYMBOLIC_TERMS = 16, SYMBOLIC_WORDS = 2, SYMBOLIC_BYTES = 4 * 1024 * 1024 };

typedef struct {
    uint64_t mask[SYMBOLIC_WORDS];
    int64_t coefficient;
} SymbolicTerm;

typedef struct {
    SymbolicTerm terms[2][SYMBOLIC_TERMS];
    size_t count[2];
} SymbolicFixture;

static int compare_masks(const void *a, const void *b)
{
    const SymbolicTerm *left = a, *right = b;
    for (size_t word = 0; word < SYMBOLIC_WORDS; ++word) {
        if (left->mask[word] != right->mask[word])
            return left->mask[word] < right->mask[word] ? -1 : 1;
    }
    return 0;
}

static bool has_support(const SymbolicTerm *terms, size_t count, const SymbolicTerm *term)
{
    for (size_t i = 0; i < count; ++i)
        if (!compare_masks(&terms[i], term))
            return true;
    return false;
}

static SymbolicTerm random_support(size_t axes, size_t degree, uint32_t *state)
{
    SymbolicTerm term = {0};
    for (size_t inserted = 0; inserted < degree;) {
        const size_t bit = (matrix_word(state) >> 12) % axes;
        const uint64_t flag = UINT64_C(1) << (bit % 64);
        inserted += (term.mask[bit / 64] & flag) == 0;
        term.mask[bit / 64] |= flag;
    }
    return term;
}

static void make_symbolic_terms(SymbolicFixture *f, size_t axes, size_t degree, unsigned width, uint32_t seed)
{
    uint32_t state = seed;
    const uint32_t max = (UINT32_C(1) << width) - 1;
    for (size_t operand = 0; operand < 2; ++operand) {
        SymbolicTerm *terms = f->terms[operand];
        /* A shared subset makes the spectrum inner mean nontrivial. */
        const size_t common = operand ? f->count[0] / 2 : 0;
        for (size_t i = 0; i < f->count[operand]; ++i) {
            SymbolicTerm term = {0};
            if (i < common)
                term = f->terms[0][i];
            else if (i) {
                do {
                    const size_t k = i == 1 && !operand ? degree : 1 + (matrix_word(&state) >> 12) % degree;
                    term = random_support(axes, k, &state);
                } while (has_support(terms, i, &term) || (operand && has_support(f->terms[0], f->count[0], &term)));
            }
            const uint32_t draw = matrix_word(&state);
            const int64_t magnitude = i == 0 ? (max + 1) / 2 : 1 + (draw >> 16) % max;
            term.coefficient = (draw & 128u) ? -magnitude : magnitude;
            terms[i] = term;
        }
    }
    for (size_t operand = 0; operand < 2; ++operand)
        qsort(f->terms[operand], f->count[operand], sizeof f->terms[operand][0], compare_masks);
}

static size_t mask_weight(uint64_t mask)
{
    size_t bits = 0;
    for (; mask; mask &= mask - 1)
        ++bits;
    return bits;
}

static int64_t boolean_mean(const void *fixture, size_t axes, size_t scale)
{
    const SymbolicFixture *f = fixture;
    (void)axes;
    int64_t sum = 0;
    for (size_t i = 0; i < f->count[0]; ++i) {
        const SymbolicTerm term = f->terms[0][i];
        const size_t degree = mask_weight(term.mask[0]) + mask_weight(term.mask[1]);
        sum += term.coefficient * (INT64_C(1) << (scale - degree));
    }
    return sum;
}

static int64_t boolean_enumerate(const void *fixture, size_t axes, size_t scale)
{
    const SymbolicFixture *f = fixture;
    int64_t sum = 0;
    for (uint64_t x = 0; x < (UINT64_C(1) << axes); ++x)
        for (size_t i = 0; i < f->count[0]; ++i)
            if ((x & f->terms[0][i].mask[0]) == f->terms[0][i].mask[0])
                sum += f->terms[0][i].coefficient;
    const int64_t divisor = INT64_C(1) << (axes - scale);
    if (sum % divisor)
        exit(2);
    return sum / divisor;
}

static int64_t walsh_inner(const void *fixture, size_t axes, size_t structure)
{
    const SymbolicFixture *f = fixture;
    (void)axes;
    (void)structure;
    size_t left = 0, right = 0;
    int64_t mean = 0;
    while (left < f->count[0] && right < f->count[1]) {
        const SymbolicTerm *a = &f->terms[0][left], *b = &f->terms[1][right];
        const int order = compare_masks(a, b);
        if (order == 0)
            mean += a->coefficient * b->coefficient;
        left += order <= 0;
        right += order >= 0;
    }
    return mean;
}

static int64_t walsh_enumerate(const void *fixture, size_t axes, size_t structure)
{
    const SymbolicFixture *f = fixture;
    (void)structure;
    const uint64_t limit = UINT64_C(1) << axes;
    int64_t sum = 0;
    for (uint64_t x = 0; x < limit; ++x) {
        int64_t points[2] = {0};
        for (size_t operand = 0; operand < 2; ++operand)
            for (size_t i = 0; i < f->count[operand]; ++i) {
                const SymbolicTerm term = f->terms[operand][i];
                points[operand] += mask_weight(x & term.mask[0]) % 2 ? -term.coefficient : term.coefficient;
            }
        sum += points[0] * points[1];
    }
    if (sum % (int64_t)limit)
        exit(2);
    return sum / (int64_t)limit;
}

static void symbolic_case(size_t axes, size_t left, size_t right, size_t degree, unsigned width, uint32_t seed)
{
    const size_t words = (axes + 63) / 64, operands = right ? 2 : 1;
    const double t0 = now();
    SymbolicFixture f = {.count = {left, right}};
    make_symbolic_terms(&f, axes, degree, width, seed);
    uint64_t ids[SYMBOLIC_AXES], numerators[SYMBOLIC_AXES], denominators[SYMBOLIC_AXES];
    for (size_t i = 0; i < axes; ++i) {
        ids[i] = 3 * i + 7;
        numerators[i] = 1;
        denominators[i] = 2;
    }
    uint64_t masks[2][SYMBOLIC_TERMS * SYMBOLIC_WORDS];
    uint32_t magnitudes[2][SYMBOLIC_TERMS];
    MeshNumberInput coefficients[2][SYMBOLIC_TERMS] = {0};
    MeshSymbolicInput model[2];
    for (size_t operand = 0; operand < operands; ++operand) {
        for (size_t i = 0; i < f.count[operand]; ++i) {
            const SymbolicTerm term = f.terms[operand][i];
            memcpy(masks[operand] + i * words, term.mask, words * sizeof *term.mask);
            magnitudes[operand][i] = (uint32_t)(term.coefficient < 0 ? -term.coefficient : term.coefficient);
            coefficients[operand][i].numerator = (MeshIntegerInput){term.coefficient < 0 ? -1 : 1,
                                                                     1, &magnitudes[operand][i]};
        }
        model[operand] = (MeshSymbolicInput){axes, f.count[operand], ids, masks[operand], coefficients[operand],
                                             MESH_DOMAIN_Z};
    }
    const MeshAttr probs[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {numerators, axes}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {denominators, axes}},
    };
    const double construction = now() - t0;
    const size_t bytes = ((right ? 1 : 3) * axes) * sizeof(uint64_t) +
                         (left + right) * (sizeof(SymbolicTerm) + words * sizeof(uint64_t) +
                                           sizeof(uint32_t) + sizeof(MeshNumberInput));
    char label[160];
    if (right)
        snprintf(label, sizeof label, "walsh n=%zu left=%zu right=%zu degree_cap=%zu width=%u seed=%u logical=2^%zu",
                 axes, left, right, degree, width, (unsigned)seed, axes);
    else
        snprintf(label, sizeof label, "polynomial n=%zu terms=%zu degree_cap=%zu width=%u seed=%u logical=2^%zu",
                 axes, left, degree, width, (unsigned)seed, axes);
    const MeshRequest request = right ? (MeshRequest){.operation_id = "function.inner_mean"}
                                      : (MeshRequest){"distribution.expectation", probs, 2};
    const char *format = right ? "function.walsh@1" : "polynomial.boolean_sparse@1";
    const ScalarOracle dense = right ? walsh_enumerate : boolean_enumerate;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = SYMBOLIC_BYTES - bytes;
    MeshContext *ctx = NULL;
    MeshValue *value[2] = {NULL, NULL};
    CHECK(mesh_context_create(&config, &ctx));
    const double t1 = now();
    for (size_t i = 0; i < operands; ++i)
        CHECK(mesh_value_import(ctx, format, &model[i], sizeof model[i], &value[i]));
    const double import = now() - t1;
    const MeshValue *args[] = {value[0], value[1]};
    const ScalarCase sample = {label, right ? "S24" : "S23", request, &f, axes, degree,
                               bytes, SYMBOLIC_BYTES, sizeof(int64_t), construction, import,
                               right ? walsh_inner : boolean_mean, axes <= 16 ? dense : NULL, NULL,
                               right ? 0 : UINT64_C(1) << degree};
    compare_scalar_inputs(ctx, args, operands, &sample);
    for (size_t i = 0; i < operands; ++i)
        mesh_value_release(value[i]);
    CHECK(mesh_context_destroy(ctx));
}

enum { DYADIC_TERMS = 32 };

typedef struct {
    uint64_t exponents[DYADIC_TERMS], words;
    uint32_t digits[2][DYADIC_TERMS];
} DyadicFixture;

static int64_t separated_dyadic_compare(const void *fixture, size_t terms, size_t unused)
{
    const DyadicFixture *f = fixture;
    (void)unused;
    /* The two inputs use the same disjoint coefficient windows. */
    for (size_t i = terms; i > 0; --i) {
        const uint32_t a = f->digits[0][i - 1], b = f->digits[1][i - 1];
        if (a != b)
            return a > b ? 1 : -1;
    }
    return 0;
}

static int64_t expanded_dyadic_compare(const void *fixture, size_t terms, size_t unused)
{
    const DyadicFixture *f = fixture;
    (void)unused;
    const size_t words = (size_t)f->words;
    uint32_t *expanded = calloc(2 * words, sizeof *expanded);
    if (!expanded)
        exit(1);
    for (size_t operand = 0; operand < 2; ++operand) {
        uint32_t *number = expanded + operand * words;
        for (size_t i = 0; i < terms; ++i) {
            const size_t at = (size_t)(f->exponents[i] / 32);
            const uint64_t shifted = (uint64_t)f->digits[operand][i] << (f->exponents[i] % 32);
            number[at] |= (uint32_t)shifted;
            if (shifted >> 32)
                number[at + 1] |= (uint32_t)(shifted >> 32);
        }
    }
    int64_t result = 0;
    for (size_t i = words; i > 0; --i) {
        const uint32_t a = expanded[i - 1], b = expanded[words + i - 1];
        if (a != b) {
            result = a > b ? 1 : -1;
            break;
        }
    }
    free(expanded);
    return result;
}

static void dyadic_case(uint64_t highest, size_t terms, unsigned width, uint32_t seed)
{
    const uint64_t bits = highest + width;
    const size_t input_bytes = terms * (sizeof(uint64_t) + 2 * (sizeof(uint32_t) + sizeof(MeshDyadicTermInput)));
    double t0 = now();
    DyadicFixture f = {.words = (bits + 31) / 32};
    MeshDyadicTermInput typed[2][DYADIC_TERMS];
    const uint32_t max = (UINT32_C(1) << width) - 1;
    uint32_t random = seed;
    for (size_t i = 0; i < terms; ++i) {
        f.exponents[i] = i == terms - 1 ? highest : 64 * i;
        const uint32_t digit = i == terms - 1 ? (max + 1) / 2 : 1 + matrix_word(&random) % max;
        f.digits[0][i] = f.digits[1][i] = digit;
        if (i <= (terms - 1) / 2)
            f.digits[(seed + i) % 2][i] = digit == max ? digit - 1 : digit + 1;
        for (size_t operand = 0; operand < 2; ++operand)
            typed[operand][i] = (MeshDyadicTermInput){f.exponents[i], {1, 1, &f.digits[operand][i]}};
    }
    const MeshDyadicCountInput model[] = {{terms, typed[0]}, {terms, typed[1]}};
    const double construction = now() - t0;
    const uint64_t explicit_bytes = input_bytes + 2 * f.words * sizeof(uint32_t) + sizeof(int64_t);
    const bool expand = explicit_bytes <= SYMBOLIC_BYTES;
    char label[176];
    snprintf(label, sizeof label,
             "dyadic_compare terms=%zu exponent=%" PRIu64 " width=%u seed=%u logical_bits=%" PRIu64
             " explicit_required_bytes=%" PRIu64,
             terms, highest, width, (unsigned)seed, bits, explicit_bytes);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = SYMBOLIC_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *b = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    t0 = now();
    CHECK(mesh_value_import(ctx, "count.dyadic_sparse@1", &model[0], sizeof model[0], &a));
    CHECK(mesh_value_import(ctx, "count.dyadic_sparse@1", &model[1], sizeof model[1], &b));
    const double import = now() - t0;
    const MeshValue *args[] = {a, b};
    const ScalarCase sample = {label, "S08", {"count.compare", NULL, 0}, &f, terms, 0,
                               input_bytes, SYMBOLIC_BYTES, sizeof(int64_t), construction, import,
                               separated_dyadic_compare, expand ? expanded_dyadic_compare : NULL,
                               "refused_by_byte_cap", 0};
    compare_scalar_inputs(ctx, args, 2, &sample);
    mesh_value_release(a);
    mesh_value_release(b);
    CHECK(mesh_context_destroy(ctx));
}

enum { UNIVARIATE_TERMS = 16 };

typedef struct {
    uint64_t exponents[UNIVARIATE_TERMS];
    int64_t coefficients[UNIVARIATE_TERMS];
    uint64_t degree;
    bool unit;
} UnivariateFixture;

static int64_t sparse_polynomial_value(const void *fixture, size_t terms, size_t unused)
{
    const UnivariateFixture *f = fixture;
    (void)unused;
    int64_t value = 0;
    for (size_t i = 0; i < terms; ++i) {
        const uint64_t exponent = f->exponents[i];
        if (f->unit)
            value += exponent & 1 ? -f->coefficients[i] : f->coefficients[i];
        else
            value += f->coefficients[i] * (int64_t)uint_power(3, exponent) *
                     (INT64_C(1) << (f->degree - exponent));
    }
    return value;
}

static int64_t dense_polynomial_value(const void *fixture, size_t terms, size_t unused)
{
    const UnivariateFixture *f = fixture;
    (void)unused;
    const size_t degree = (size_t)f->degree;
    int64_t *coefficients = calloc(degree + 1, sizeof *coefficients);
    if (!coefficients)
        exit(1);
    for (size_t i = 0; i < terms; ++i)
        coefficients[f->exponents[i]] = f->coefficients[i];
    int64_t value = coefficients[degree];
    if (f->unit) {
        for (size_t i = degree; i > 0; --i)
            value = coefficients[i - 1] - value;
    } else {
        int64_t scale = 1;
        for (size_t i = degree; i > 0; --i) {
            scale *= 2;
            value = 3 * value + coefficients[i - 1] * scale;
        }
    }
    free(coefficients);
    return value;
}

static void univariate_case(uint64_t degree, size_t terms, unsigned width, bool unit, uint32_t seed)
{
    const double t0 = now();
    UnivariateFixture f = {.degree = degree, .unit = unit};
    uint32_t magnitudes[UNIVARIATE_TERMS];
    MeshPolynomialTermInput typed[UNIVARIATE_TERMS] = {0};
    const uint32_t max = (UINT32_C(1) << width) - 1;
    uint32_t random = seed;
    for (size_t i = 0; i < terms; ++i) {
        const uint64_t lower = degree * i / (terms - 1);
        if (i && i + 1 < terms) {
            const uint64_t upper = degree * (i + 1) / (terms - 1);
            f.exponents[i] = lower + (matrix_word(&random) >> 8) % (upper - lower);
        } else {
            f.exponents[i] = lower;
        }
        const uint32_t draw = matrix_word(&random);
        const int sign = draw & 128u ? -1 : 1;
        magnitudes[i] = i + 1 == terms ? (max + 1) / 2 : 1 + (draw >> 16) % max;
        f.coefficients[i] = sign * (int64_t)magnitudes[i];
        typed[i] = (MeshPolynomialTermInput){f.exponents[i], {.numerator = {sign, 1, &magnitudes[i]}}};
    }
    const MeshUnivariateInput polynomial = {MESH_DOMAIN_Z, terms, typed};
    const uint32_t point_magnitude = unit ? 1 : 3, two = 2;
    const MeshNumberInput point = {.numerator = {unit ? -1 : 1, 1, &point_magnitude},
                                  .denominator = unit ? (MeshIntegerInput){0} : (MeshIntegerInput){1, 1, &two}};
    const double construction = now() - t0;
    const size_t input_bytes = terms * (sizeof *f.exponents + sizeof *f.coefficients +
                                        sizeof *magnitudes + sizeof *typed) +
                               sizeof point + sizeof point_magnitude + (unit ? 0 : sizeof two);
    const uint64_t explicit_bytes = (degree + 1) * sizeof(int64_t) + input_bytes + sizeof(int64_t) + CANONICAL_BYTES;
    const bool expand = explicit_bytes <= SYMBOLIC_BYTES;
    char label[192];
    snprintf(label, sizeof label,
             "univariate degree=%" PRIu64 " terms=%zu width=%u point=%s seed=%u dense_coefficients=%" PRIu64
             " explicit_required_bytes=%" PRIu64,
             degree, terms, width, unit ? "-1" : "3/2", (unsigned)seed, degree + 1, explicit_bytes);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = SYMBOLIC_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL, *x = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double t1 = now();
    CHECK(mesh_value_import(ctx, "polynomial.univariate@1", &polynomial, sizeof polynomial, &value));
    CHECK(mesh_value_import(ctx, "scalar.rational@1", &point, sizeof point, &x));
    const double import = now() - t1;
    const MeshValue *args[] = {value, x};
    const ScalarCase sample = {label, "S25", {.operation_id = "polynomial.evaluate"}, &f, terms, 0, input_bytes,
                               SYMBOLIC_BYTES, sizeof(int64_t), construction, import, sparse_polynomial_value,
                               expand ? dense_polynomial_value : NULL, "refused_by_byte_cap",
                               unit ? 1 : UINT64_C(1) << degree};
    compare_scalar_inputs(ctx, args, 2, &sample);
    mesh_value_release(x);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

enum { CONTINUOUS_AXES = 64, CONTINUOUS_RANK = 4 };

typedef struct {
    const uint64_t *degrees;
    const int64_t *coefficients;
} ContinuousFixture;

static int64_t separable_box_integral(const void *fixture, size_t axes, size_t rank)
{
    const ContinuousFixture *f = fixture;
    int64_t total = 0;
    for (size_t r = 0; r < rank; ++r) {
        int64_t product = 1;
        for (size_t axis = 0; axis < axes; ++axis) {
            const int64_t *coefficient = f->coefficients + 2 * (r * axes + axis);
            const int64_t divisor = (int64_t)f->degrees[axis] + 1;
            if (coefficient[1] % divisor)
                exit(2);
            product *= coefficient[0] + coefficient[1] / divisor;
        }
        total += product;
    }
    return total;
}

static int64_t dense_box_integral(const void *fixture, size_t axes, size_t rank)
{
    const ContinuousFixture *f = fixture;
    const size_t count = (size_t)1 << axes;
    int64_t *coefficients = calloc(count, sizeof *coefficients);
    if (!coefficients)
        exit(1);
    for (size_t r = 0; r < rank; ++r)
        for (size_t mask = 0; mask < count; ++mask) {
            int64_t coefficient = 1;
            for (size_t axis = 0; axis < axes; ++axis)
                coefficient *= f->coefficients[2 * (r * axes + axis) + ((mask >> axis) & 1)];
            coefficients[mask] += coefficient;
        }
    int64_t total = 0;
    for (size_t mask = 0; mask < count; ++mask) {
        int64_t divisor = 1;
        for (size_t axis = 0; axis < axes; ++axis)
            if ((mask >> axis) & 1)
                divisor *= (int64_t)f->degrees[axis] + 1;
        if (coefficients[mask] % divisor)
            exit(2);
        total += coefficients[mask] / divisor;
    }
    free(coefficients);
    return total;
}

static void continuous_case(size_t axes, size_t rank, uint64_t degree_cap, unsigned width, uint32_t seed)
{
    const size_t count = axes * rank;
    const double t0 = now();
    uint64_t ids[CONTINUOUS_AXES], degrees[CONTINUOUS_AXES];
    MeshNumberInput low[CONTINUOUS_AXES] = {0}, high[CONTINUOUS_AXES] = {0};
    uint32_t random = seed;
    const uint32_t one = 1;
    for (size_t axis = 0; axis < axes; ++axis) {
        ids[axis] = 3 * axis + 4;
        degrees[axis] = axis ? 1 + (matrix_word(&random) >> 16) % degree_cap : degree_cap;
        high[axis].numerator = (MeshIntegerInput){1, 1, &one};
    }
    int64_t raw[2 * CONTINUOUS_AXES * CONTINUOUS_RANK];
    uint32_t magnitudes[2 * CONTINUOUS_AXES * CONTINUOUS_RANK];
    MeshPolynomialTermInput typed[2 * CONTINUOUS_AXES * CONTINUOUS_RANK] = {0};
    MeshUnivariateInput factors[CONTINUOUS_AXES * CONTINUOUS_RANK];
    for (size_t i = 0; i < count; ++i) {
        const size_t axis = i % axes;
        const int64_t slope = (matrix_word(&random) & 128u) ? -2 : 2;
        const int64_t sign = (matrix_word(&random) & 128u) ? -1 : 1;
        const int64_t constant = axis ? sign - slope : sign * (INT64_C(1) << (width - 1));
        raw[2 * i] = constant;
        raw[2 * i + 1] = ((int64_t)degrees[axis] + 1) * slope;
        for (size_t j = 0; j < 2; ++j) {
            const size_t index = 2 * i + j;
            const int64_t value = raw[index];
            magnitudes[index] = (uint32_t)(value < 0 ? -value : value);
            typed[index] = (MeshPolynomialTermInput){j ? degrees[axis] : 0,
                                                     {.numerator = {value < 0 ? -1 : 1, 1, &magnitudes[index]}}};
        }
        factors[i] = (MeshUnivariateInput){MESH_DOMAIN_Q, 2, typed + 2 * i};
    }
    const MeshContinuousCpInput polynomial = {MESH_DOMAIN_Q, axes, rank, ids, factors, count, NULL, NULL};
    const MeshNumericVectorInput lower = {MESH_DOMAIN_Q, axes, ids, low}, upper = {MESH_DOMAIN_Q, axes, ids, high};
    const ContinuousFixture fixture = {degrees, raw};
    const double construction = now() - t0;
    const size_t input_bytes = axes * (sizeof *ids + sizeof *degrees + sizeof *low + sizeof *high) +
                               count * (sizeof *factors + 2 * (sizeof *raw + sizeof *magnitudes + sizeof *typed)) +
                               sizeof one;
    const size_t dense_limit = (SYMBOLIC_BYTES - input_bytes - sizeof(int64_t) - CANONICAL_BYTES) / sizeof(int64_t);
    const bool expand = axes < sizeof(size_t) * CHAR_BIT && ((size_t)1 << axes) <= dense_limit;
    char label[192];
    snprintf(label, sizeof label,
             "continuous_cp n=%zu rank=%zu degree_cap=%" PRIu64 " width=%u seed=%u logical=2^%zu"
             " explicit_coefficient_bytes=%zu*2^%zu",
             axes, rank, degree_cap, width, (unsigned)seed, axes, sizeof(int64_t), axes);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = SYMBOLIC_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL, *a = NULL, *b = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double t1 = now();
    CHECK(mesh_value_import(ctx, "function.continuous_cp@1", &polynomial, sizeof polynomial, &value));
    CHECK(mesh_value_import(ctx, "vector.number@1", &lower, sizeof lower, &a));
    CHECK(mesh_value_import(ctx, "vector.number@1", &upper, sizeof upper, &b));
    const double import = now() - t1;
    const MeshValue *args[] = {value, a, b};
    const ScalarCase sample = {label, "S26", {.operation_id = "calculus.box_integral"}, &fixture, axes, rank,
                               input_bytes, SYMBOLIC_BYTES, sizeof(int64_t), construction, import, separable_box_integral,
                               expand ? dense_box_integral : NULL, "refused_by_byte_cap", 1};
    compare_scalar_inputs(ctx, args, 3, &sample);
    mesh_value_release(b);
    mesh_value_release(a);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

enum { NEWTON_NODES = 256 };

typedef struct {
    int64_t nodes[NEWTON_NODES], coefficients[NEWTON_NODES];
} NewtonFixture;

static int64_t nested_newton_value(const void *fixture, size_t count, size_t unused)
{
    const NewtonFixture *f = fixture;
    (void)unused;
    while (count > 1 && !f->coefficients[count - 1])
        --count;
    int64_t value = f->coefficients[count - 1], scale = 1;
    for (size_t i = count - 1; i > 0; --i) {
        scale *= 2;
        value = value * (3 - 2 * f->nodes[i - 1]) + scale * f->coefficients[i - 1];
    }
    return value;
}

static int64_t monomial_newton_value(const void *fixture, size_t count, size_t degree)
{
    const NewtonFixture *f = fixture;
    int64_t *coefficients = calloc(count, sizeof *coefficients);
    int64_t basis[8] = {1};
    if (!coefficients)
        exit(1);
    coefficients[0] = f->coefficients[0];
    for (size_t i = 1; i <= degree; ++i) {
        for (size_t j = i; j > 0; --j)
            basis[j] = basis[j - 1] - f->nodes[i - 1] * basis[j];
        basis[0] *= -f->nodes[i - 1];
        for (size_t j = 0; j <= i; ++j)
            coefficients[j] += f->coefficients[i] * basis[j];
    }
    int64_t value = 0;
    for (size_t i = 0; i < count; ++i)
        if (coefficients[i])
            value += coefficients[i] * (int64_t)uint_power(3, i) * (INT64_C(1) << (degree - i));
    free(coefficients);
    return value;
}

static void newton_case(size_t count, size_t degree, unsigned width, uint32_t seed)
{
    const double began = now();
    NewtonFixture fixture = {0};
    uint32_t node_magnitude[NEWTON_NODES], coefficient_magnitude[NEWTON_NODES] = {0};
    MeshNumberInput nodes[NEWTON_NODES] = {0}, coefficients[NEWTON_NODES] = {0};
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    for (size_t i = 0; i < count; ++i) {
        const int node_sign = i % 2 ? -1 : 1;
        node_magnitude[i] = (uint32_t)(i + 2);
        fixture.nodes[i] = node_sign * (int64_t)node_magnitude[i];
        nodes[i].numerator = (MeshIntegerInput){node_sign, 1, &node_magnitude[i]};
        if (i <= degree) {
            const int sign = (matrix_word(&random) >> 7) & 1 ? -1 : 1;
            coefficient_magnitude[i] = i == degree ? (largest + 1) / 2 : 1 + matrix_word(&random) % largest;
            fixture.coefficients[i] = sign * (int64_t)coefficient_magnitude[i];
            coefficients[i].numerator = (MeshIntegerInput){sign, 1, &coefficient_magnitude[i]};
        }
    }
    const uint32_t two = 2, three = 3;
    const MeshNumberInput at = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}};
    const MeshNewtonPolynomialInput code = {MESH_DOMAIN_Q, count, nodes, coefficients};
    const double construction = now() - began;
    const size_t bytes = count * 2 * (sizeof(MeshNumberInput) + sizeof(uint32_t) + sizeof(int64_t)) +
                         sizeof at + sizeof two + sizeof three;
    const size_t dense_bytes = bytes + (count + 9) * sizeof(int64_t) + CANONICAL_BYTES;
    char label[180];
    snprintf(label, sizeof label, "newton nodes=%zu degree=%zu width=%u point=3/2 seed=%u monomial_required_bytes=%zu",
             count, degree, width, (unsigned)seed, dense_bytes);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = SYMBOLIC_BYTES - bytes;
    MeshContext *ctx = NULL;
    MeshValue *poly = NULL, *x = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "polynomial.newton@1", &code, sizeof code, &poly));
    CHECK(mesh_value_import(ctx, "scalar.rational@1", &at, sizeof at, &x));
    const double import = now() - import_start;
    const MeshValue *args[] = {poly, x};
    const ScalarCase sample = {label, "S40", {.operation_id = "polynomial.evaluate"}, &fixture, count, degree, bytes,
                               SYMBOLIC_BYTES, sizeof(int64_t), construction, import, nested_newton_value,
                               dense_bytes <= SYMBOLIC_BYTES ? monomial_newton_value : NULL, "refused_by_byte_cap",
                               UINT64_C(1) << degree};
    compare_scalar_inputs(ctx, args, 2, &sample);
    mesh_value_release(x);
    mesh_value_release(poly);
    CHECK(mesh_context_destroy(ctx));
}

enum { MODULAR_PRIME = 998244353, MODULAR_BYTES = 4 * 1024 * 1024, DIRECT_PRODUCTS = 1 << 18 };

static uint32_t modular_product(uint32_t a, uint32_t b)
{
    return (uint32_t)((uint64_t)a * b % MODULAR_PRIME);
}

static uint32_t modular_power(uint32_t a, uint32_t exponent)
{
    uint32_t value = 1;
    for (; exponent; exponent >>= 1) {
        if (exponent & 1)
            value = modular_product(value, a);
        a = modular_product(a, a);
    }
    return value;
}

static void conventional_ntt(uint32_t *data, size_t length, bool inverse)
{
    /* Decimation in frequency starts with the farthest pairs. */
    const uint32_t generator = inverse ? modular_power(3, MODULAR_PRIME - 2) : 3;
    for (size_t span = length; span > 1; span /= 2) {
        const size_t half = span / 2;
        const uint32_t step = modular_power(generator, (MODULAR_PRIME - 1) / (uint32_t)span);
        for (size_t start = 0; start < length; start += span) {
            uint32_t twiddle = 1;
            for (size_t j = start; j < start + half; ++j) {
                const uint32_t a = data[j], b = data[j + half];
                const uint32_t sum = a + b;
                data[j] = sum >= MODULAR_PRIME ? sum - MODULAR_PRIME : sum;
                const uint32_t difference = a >= b ? a - b : a + MODULAR_PRIME - b;
                data[j + half] = modular_product(difference, twiddle);
                twiddle = modular_product(twiddle, step);
            }
        }
    }
    size_t reversed = 0;
    for (size_t i = 1; i < length; ++i) {
        size_t bit = length / 2;
        for (; reversed & bit; bit /= 2)
            reversed ^= bit;
        reversed ^= bit;
        if (i < reversed) {
            const uint32_t value = data[i];
            data[i] = data[reversed];
            data[reversed] = value;
        }
    }
    if (inverse) {
        const uint32_t scale = modular_power((uint32_t)length, MODULAR_PRIME - 2);
        for (size_t i = 0; i < length; ++i)
            data[i] = modular_product(data[i], scale);
    }
}

static void dense_modular_convolution(const MeshModularSignalInput signals[2], uint32_t *output)
{
    const size_t n = signals[0].length, m = signals[1].length;
    memset(output, 0, (n + m - 1) * sizeof *output);
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < m; ++j) {
            const uint64_t product = (uint64_t)signals[0].coefficients[i] * signals[1].coefficients[j];
            output[i + j] = (uint32_t)((product + output[i + j]) % MODULAR_PRIME);
        }
}

static void structured_modular_convolution(const MeshModularSignalInput signals[2], size_t padded, uint32_t *output)
{
    if ((uint64_t)signals[0].length * signals[1].length <= 4096) {
        dense_modular_convolution(signals, output);
        return;
    }
    uint32_t *left = calloc(2 * padded, sizeof *left);
    if (!left)
        exit(1);
    uint32_t *right = left + padded;
    memcpy(left, signals[0].coefficients, signals[0].length * sizeof *left);
    memcpy(right, signals[1].coefficients, signals[1].length * sizeof *right);
    conventional_ntt(left, padded, false);
    conventional_ntt(right, padded, false);
    for (size_t k = 0; k < padded; ++k)
        left[k] = modular_product(left[k], right[k]);
    conventional_ntt(left, padded, true);
    memcpy(output, left, (signals[0].length + signals[1].length - 1) * sizeof *left);
    free(left);
}

static uint32_t modular_polynomial_value(const uint32_t *coefficients, size_t n, uint32_t point)
{
    uint32_t value = 0;
    for (size_t k = n; k > 0; --k) {
        const uint32_t scaled = modular_product(value, point) + coefficients[k - 1];
        value = scaled >= MODULAR_PRIME ? scaled - MODULAR_PRIME : scaled;
    }
    return value;
}

typedef void (*ArrayOracle)(const void *, void *);
typedef struct {
    const char *description, *specialist, *target, *output_type, *enumeration_skip;
    MeshRequest request;
    const void *fixture, *expected;
    size_t output_count, output_bytes, input_bytes, byte_budget, structured_bytes, explicit_bytes;
    uint64_t checksum;
    double construction, import;
    ArrayOracle structured, enumerate;
} ArrayCase;

static void compare_array_inputs(MeshContext *ctx, const MeshValue *const *args, size_t count,
                                 const ArrayCase *sample, const MeshPolicy *policy)
{
    if (count > 2 || sample->structured_bytes > sample->byte_budget ||
        (sample->enumerate && sample->explicit_bytes > sample->byte_budget))
        exit(2);
    void *actual = malloc(sample->output_bytes);
    if (!actual)
        exit(1);
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId nodes[2], out;
    double t0 = now();
    CHECK(mesh_graph_create(ctx, &graph));
    for (size_t i = 0; i < count; ++i)
        CHECK(mesh_graph_input(graph, i, &nodes[i]));
    CHECK(mesh_graph_add(graph, &sample->request, nodes, count, &out));
    CHECK(mesh_graph_set_outputs(graph, &out, 1));
    CHECK(mesh_plan_compile(ctx, graph, args, count, policy, &plan));
    const double planning = now() - t0;
    const size_t planning_work = mesh_context_usage(ctx).charged_work - import_work;
    size_t stored_bytes = 0;
    for (size_t i = 0; i < count; ++i) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(args[i], &info));
        stored_bytes += info.stored_bytes;
    }
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    printf("route=%s\n", (const char *)explanation.data);
    mesh_blob_release(ctx, &explanation);

    double conventional[REPS], explicit_time[REPS], calls[3][REPS], exports[3][REPS];
    size_t work[3] = {0};
    for (size_t k = 0; k < REPS; ++k) {
        t0 = now();
        sample->structured(sample->fixture, actual);
        conventional[k] = now() - t0;
        if (memcmp(actual, sample->expected, sample->output_bytes))
            exit(2);
        if (sample->enumerate) {
            t0 = now();
            sample->enumerate(sample->fixture, actual);
            explicit_time[k] = now() - t0;
            if (memcmp(actual, sample->expected, sample->output_bytes))
                exit(2);
        }
        for (size_t method = 0; method < 3; ++method) {
            MeshValue *value = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            t0 = now();
            if (method == 0)
                CHECK(mesh_call_specialist(ctx, sample->specialist, &sample->request, args, count, policy, &value));
            else if (method == 1)
                CHECK(mesh_call(ctx, &sample->request, args, count, policy, &value));
            else
                CHECK(mesh_plan_run(ctx, plan, args, count, &value, 1));
            calls[method][k] = now() - t0;
            work[method] = mesh_context_usage(ctx).charged_work - before;
            MeshBlob blob = {0};
            t0 = now();
            CHECK(mesh_value_export(ctx, value, sample->target, NULL, 0, &blob));
            exports[method][k] = now() - t0;
            if (blob.size != sample->output_bytes || memcmp(blob.data, sample->expected, blob.size))
                exit(2);
            mesh_blob_release(ctx, &blob);
            mesh_value_release(value);
        }
    }
    const size_t peak = mesh_context_usage(ctx).peak_bytes;
    if (peak > sample->byte_budget - sample->input_bytes)
        exit(2);
    printf("%s input_bytes=%zu stored_bytes=%zu peak_bytes=%zu structured_peak_bytes=%zu explicit_required_bytes=%zu"
           " cap_bytes=%zu output=%zu_%s:%zu checksum=%" PRIu64 " construction_us=%.3f import_us=%.3f plan_us=%.3f"
           " import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu",
           sample->description, sample->input_bytes, stored_bytes, peak, sample->structured_bytes,
           sample->explicit_bytes, sample->byte_budget, sample->output_count, sample->output_type, sample->output_bytes,
           sample->checksum, sample->construction * 1e6, sample->import * 1e6, planning * 1e6,
           import_work, planning_work, work[0], work[1], work[2]);
    report("structured", conventional);
    if (sample->enumerate)
        report("enumeration", explicit_time);
    else
        printf(" enumeration=%s", sample->enumeration_skip);
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *decodes[] = {"direct_export", "routed_export", "reuse_export"};
    for (size_t method = 0; method < 3; ++method) {
        report(methods[method], calls[method]);
        report(decodes[method], exports[method]);
    }
    puts("");

    free(actual);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
}

static void gf2_witness_backsolve(const void *fixture, void *out)
{
    const MeshConstraintsInput *model = fixture;
    const size_t words = (model->cols + 63) / 64, stride = words + 1;
    uint64_t *augmented = malloc(model->rows * stride * sizeof *augmented);
    if (!augmented)
        exit(1);
    for (size_t row = 0; row < model->rows; ++row) {
        memcpy(augmented + row * stride, model->matrix + row * words, words * sizeof *augmented);
        augmented[row * stride + words] = packed_bit(model->bias, row);
    }
    size_t pivots[GF2_AXES], rank = 0;
    for (size_t col = 0; col < model->cols && rank < model->rows; ++col) {
        size_t pivot = rank;
        while (pivot < model->rows && !packed_bit(augmented + pivot * stride, col))
            ++pivot;
        if (pivot == model->rows)
            continue;
        uint64_t *basis = augmented + rank * stride, *candidate = augmented + pivot * stride;
        for (size_t w = 0; w < stride; ++w) {
            const uint64_t saved = basis[w];
            basis[w] = candidate[w];
            candidate[w] = saved;
        }
        for (size_t row = rank + 1; row < model->rows; ++row) {
            uint64_t *target = augmented + row * stride;
            if (packed_bit(target, col))
                for (size_t w = col / 64; w < stride; ++w)
                    target[w] ^= basis[w];
        }
        pivots[rank++] = col;
    }
    for (size_t row = rank; row < model->rows; ++row)
        if (augmented[row * stride + words])
            exit(2);
    uint64_t solution[GF2_WORDS] = {0};
    for (size_t r = rank; r-- > 0;) {
        const uint64_t *row = augmented + r * stride;
        unsigned value = (unsigned)row[words];
        for (size_t w = pivots[r] / 64; w < words; ++w)
            value ^= parity_word(row[w] & solution[w]);
        packed_put(solution, pivots[r], value);
    }
    uint64_t *result = out;
    for (size_t i = 0; i < model->cols; ++i)
        result[i] = packed_bit(solution, i);
    free(augmented);
}

static void gf2_witness_enumerate(const void *fixture, void *out)
{
    const MeshConstraintsInput *model = fixture;
    const uint64_t limit = UINT64_C(1) << model->cols;
    for (uint64_t point = 0; point < limit; ++point) {
        bool satisfies = true;
        for (size_t row = 0; row < model->rows && satisfies; ++row)
            satisfies = parity_word(point & model->matrix[row]) == packed_bit(model->bias, row);
        if (satisfies) {
            uint64_t *result = out;
            for (size_t col = 0; col < model->cols; ++col)
                result[col] = packed_bit(&point, col);
            return;
        }
    }
    exit(2);
}

static void gf2_witness_case(size_t rows, size_t cols, size_t rank, unsigned fill, uint32_t seed)
{
    const double started = now();
    const size_t words = (cols + 63) / 64, rhs_words = (rows + 63) / 64;
    uint64_t axes[GF2_AXES], labels[GF2_AXES], rhs[GF2_WORDS] = {0}, answer[GF2_AXES] = {0};
    uint64_t *coefficients = calloc(rows * words, sizeof *coefficients);
    if (!coefficients)
        exit(1);
    uint32_t random = seed;
    for (size_t i = 0; i < cols; ++i)
        axes[i] = 100 + 3 * i;
    for (size_t i = 0; i < rows; ++i)
        labels[i] = 1000 + 5 * i;
    /* Each pivot fixes one low-order bit when the higher free bits are
     * zero. Row mixing and permutation preserve that canonical solution. */
    for (size_t pivot = 0; pivot < rank; ++pivot) {
        uint64_t *row = coefficients + pivot * words;
        packed_put(row, pivot, 1);
        answer[pivot] = (matrix_word(&random) >> 31) != 0;
        for (size_t c = rank; c < cols; ++c)
            packed_put(row, c, (matrix_word(&random) >> 24) < fill);
    }
    for (size_t i = rank; i < rows; ++i)
        for (size_t source = 0; source < rank; ++source)
            if ((matrix_word(&random) >> 24) < fill)
                for (size_t w = 0; w < words; ++w)
                    coefficients[i * words + w] ^= coefficients[source * words + w];
    for (size_t i = rows; i > 1;) {
        --i;
        const size_t j = matrix_word(&random) % (i + 1);
        for (size_t w = 0; w < words; ++w) {
            const uint64_t saved = coefficients[i * words + w];
            coefficients[i * words + w] = coefficients[j * words + w];
            coefficients[j * words + w] = saved;
        }
    }
    uint64_t checksum = 0;
    for (size_t i = 0; i < cols; ++i)
        checksum = checksum * 33u + answer[i];
    for (size_t i = 0; i < rows; ++i) {
        unsigned bit = 0;
        for (size_t c = 0; c < rank; ++c)
            bit ^= packed_bit(coefficients + i * words, c) && answer[c] != 0;
        packed_put(rhs, i, bit);
    }
    const MeshConstraintsInput model = {rows, cols, axes, labels, coefficients, rhs};
    const double construction = now() - started;
    const size_t bytes = (rows + cols + rows * words + rhs_words) * sizeof(uint64_t);
    const size_t output_bytes = cols * sizeof *answer;
    const size_t structured_bytes = bytes + rows * (words + 1) * sizeof(uint64_t) +
                                    sizeof(size_t) * GF2_AXES + sizeof(uint64_t) * GF2_WORDS + output_bytes;
    const char *explicit_skip = "not_run_analytic_assignment_domain";
    char label[192];
    snprintf(label, sizeof label, "binary_witness rows=%zu cols=%zu rank=%zu fill=%u width=1 seed=%u"
             " logical=2^%zu", rows, cols, rank, fill, (unsigned)seed, cols);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 2000000000;
    config.budget.live_bytes = PROCESS_BYTES - bytes;
    MeshContext *ctx = NULL;
    MeshValue *system = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "bool.constraints@1", &model, sizeof model, &system));
    const double import = now() - import_start;
    const MeshValue *args[] = {system};
    const ArrayCase sample = {label, "S11.constraints.witness.v1", "array/row-major-u64", "u64", explicit_skip,
                              {.operation_id = "constraints.witness"}, &model, answer, cols, output_bytes, bytes,
                              PROCESS_BYTES, structured_bytes, bytes + output_bytes, checksum, construction, import,
                              gf2_witness_backsolve, cols <= 16 ? gf2_witness_enumerate : NULL};
    compare_array_inputs(ctx, args, 1, &sample, NULL);
    mesh_value_release(system);
    CHECK(mesh_context_destroy(ctx));
    free(coefficients);
}

static void benchmark_binary_witnesses(void)
{
    const size_t shapes[][3] = {{4, 4, 2}, {9, 8, 4}, {12, 16, 8}, {32, 64, 24}, {97, 129, 48}, {192, 256, 128}};
    const size_t ranks[] = {8, 24, 40};
    const unsigned fills[] = {32, 80, 144};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof shapes / sizeof *shapes; ++i)
            gf2_witness_case(shapes[i][0], shapes[i][1], shapes[i][2], 80, seed);
        for (size_t i = 0; i < sizeof ranks / sizeof *ranks; ++i)
            for (size_t j = 0; j < sizeof fills / sizeof *fills; ++j)
                gf2_witness_case(48, 65, ranks[i], fills[j], seed);
    }
}

typedef struct {
    const int64_t *u, *v, *y;
    size_t rows, cols, rank;
    int64_t penalty;
} RidgeFixture;

static void ridge_reduced(const void *fixture, void *result)
{
    const RidgeFixture *f = fixture;
    int64_t gu[UPDATE_RANK] = {0}, gv[UPDATE_RANK] = {0}, rhs[UPDATE_RANK] = {0};
    for (size_t i = 0; i < f->rows; ++i) {
        const size_t group = i % f->rank;
        const int64_t u = f->u[i * f->rank + group];
        gu[group] += u * u;
        rhs[group] += u * f->y[i];
    }
    for (size_t i = 0; i < f->cols; ++i) {
        const size_t group = i % f->rank;
        const int64_t v = f->v[i * f->rank + group];
        gv[group] += v * v;
    }
    for (size_t i = 0; i < f->rank; ++i) {
        const int64_t divisor = f->penalty + gu[i] * gv[i];
        if (rhs[i] % divisor)
            exit(2);
        rhs[i] /= divisor;
    }
    int64_t *weights = result;
    for (size_t i = 0; i < f->cols; ++i) {
        const size_t group = i % f->rank;
        weights[i] = f->v[i * f->rank + group] * rhs[group];
    }
}

static void ridge_dense(const void *fixture, void *result)
{
    const RidgeFixture *f = fixture;
    const size_t n = f->rows, m = f->cols, rank = f->rank;
    int64_t *full = malloc((n * m + m * m + m) * sizeof *full);
    if (!full)
        exit(1);
    int64_t *gram = full + n * m, *rhs = gram + m * m;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < m; ++j) {
            const size_t group = i % rank;
            full[i * m + j] = group == j % rank ? f->u[i * rank + group] * f->v[j * rank + group] : 0;
        }
    for (size_t i = 0; i < m; ++i) {
        rhs[i] = 0;
        for (size_t k = 0; k < n; ++k)
            rhs[i] += full[k * m + i] * f->y[k];
        for (size_t j = 0; j <= i; ++j) {
            int64_t sum = i == j ? f->penalty : 0;
            for (size_t k = 0; k < n; ++k)
                sum += full[k * m + i] * full[k * m + j];
            gram[i * m + j] = gram[j * m + i] = sum;
        }
    }
    certified_dense_solve(gram, rhs, m, result);
    free(full);
}

static void ridge_case(size_t n, size_t m, size_t rank, unsigned width, uint32_t seed)
{
    const double started = now();
    const size_t v = n * rank, y = v + m * rank, lambda = y + n, count = lambda + 1;
    MatrixInput input = matrix_input(count);
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    int64_t gv[UPDATE_RANK] = {0}, coefficients[UPDATE_RANK] = {0};
    for (size_t i = 0; i < rank; ++i)
        coefficients[i] = (int64_t)((matrix_word(&random) >> 16) % 5) - 2;
    if (!coefficients[0])
        coefficients[0] = 1;
    for (size_t i = 0; i < m; ++i) {
        const uint32_t word = matrix_word(&random);
        const int64_t magnitude = i ? 1 + (word >> 16) % largest : (largest + 1) / 2;
        const size_t group = i % rank;
        matrix_assign(input, v + i * rank + group, word & 128 ? -magnitude : magnitude);
        gv[group] += magnitude * magnitude;
    }
    if (n % rank)
        exit(2);
    matrix_assign(input, lambda, (int64_t)(n / rank));
    for (size_t i = 0; i < n; ++i) {
        const int sign = matrix_word(&random) & 128 ? -1 : 1;
        const size_t group = i % rank;
        matrix_assign(input, i * rank + group, sign);
        matrix_assign(input, y + i, sign * (gv[group] + 1) * coefficients[group]);
    }
    const MeshRidgeDesignInput model = {MESH_DOMAIN_Q, n, m, rank, input.entries, input.entries + v,
                                        input.entries + y, input.entries[lambda]};
    const RidgeFixture fixture = {input.raw, input.raw + v, input.raw + y, n, m, rank, input.raw[lambda]};
    const double construction = now() - started;
    const size_t bytes = count * (sizeof *input.raw + sizeof *input.entries + sizeof *input.magnitudes);
    const size_t output_bytes = m * sizeof(int64_t);
    const size_t structured = bytes + output_bytes + 3 * UPDATE_RANK * sizeof(int64_t);
    const size_t explicit_bytes = bytes + output_bytes + (n * m + m * m + m) * sizeof(int64_t) +
                                  m * (m + 1) * sizeof(double);
    int64_t *expected = malloc(output_bytes);
    if (!expected)
        exit(1);
    int64_t checksum = 0;
    for (size_t i = 0; i < m; ++i) {
        const size_t group = i % rank;
        expected[i] = input.raw[v + i * rank + group] * coefficients[group];
        checksum += expected[i];
    }
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = LOW_RANK_SOLVE_BYTES - bytes;
    config.budget.output_bytes = 3 * REPS * output_bytes + 8192;
    config.budget.work_units = SIZE_MAX / 2;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double t0 = now();
    CHECK(mesh_value_import(ctx, "linear.design_low_rank@1", &model, sizeof model, &value));
    const double import = now() - t0;
    const MeshValue *args[] = {value};
    char label[176];
    snprintf(label, sizeof label, "ridge_solve rows=%zu cols=%zu rank=%zu width=%u seed=%u logical_cells=%zu",
             n, m, rank, width, (unsigned)seed, n * m);
    const ArrayCase sample = {label, "S50.ridge.v1", "array/row-major-i64", "i64", "refused_by_byte_cap",
                              {.operation_id = "optimization.ridge_solve"}, &fixture, expected, m, output_bytes,
                              bytes, LOW_RANK_SOLVE_BYTES, structured, explicit_bytes, (uint64_t)checksum, construction,
                              import, ridge_reduced, explicit_bytes <= LOW_RANK_SOLVE_BYTES ? ridge_dense : NULL};
    compare_array_inputs(ctx, args, 1, &sample, NULL);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
    free(expected);
    release_matrix_input(input);
}

typedef struct {
    const MeshModularSignalInput *signals;
    size_t padded;
} ConvolutionFixture;

static void convolution_structured(const void *fixture, void *result)
{
    const ConvolutionFixture *f = fixture;
    structured_modular_convolution(f->signals, f->padded, result);
}

static void convolution_dense(const void *fixture, void *result)
{
    const ConvolutionFixture *f = fixture;
    dense_modular_convolution(f->signals, result);
}

static void convolution_case(size_t n, size_t m, unsigned width, uint32_t seed)
{
    const double started = now();
    const size_t output_count = n + m - 1, bytes = (n + m) * sizeof(uint32_t);
    const size_t output_bytes = output_count * sizeof(uint32_t);
    const uint64_t products = (uint64_t)n * m;
    size_t padded = 1;
    while (padded < output_count)
        padded *= 2;
    const size_t structured_bytes = bytes + output_bytes + (products <= 4096 ? 0 : 2 * padded * sizeof(uint32_t));
    const size_t explicit_bytes = bytes + output_bytes;
    if (structured_bytes > MODULAR_BYTES || explicit_bytes > MODULAR_BYTES)
        exit(2);
    uint32_t *coefficients = malloc(bytes);
    if (!coefficients)
        exit(1);
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    for (size_t k = 0; k < n + m; ++k)
        coefficients[k] = 1 + matrix_word(&random) % largest;
    coefficients[0] = coefficients[n] = (largest + 1) / 2;
    const MeshModularSignalInput signals[] = {{n, coefficients}, {m, coefficients + n}};
    const double construction = now() - started;
    uint32_t *expected = malloc(output_bytes);
    if (!expected)
        exit(1);
    structured_modular_convolution(signals, padded, expected);
    const uint32_t probes[] = {0, 1, MODULAR_PRIME - 1, 1 + random % (MODULAR_PRIME - 1)};
    for (size_t k = 0; k < sizeof probes / sizeof *probes; ++k) {
        const uint32_t a = modular_polynomial_value(signals[0].coefficients, n, probes[k]);
        const uint32_t b = modular_polynomial_value(signals[1].coefficients, m, probes[k]);
        if (modular_polynomial_value(expected, output_count, probes[k]) != modular_product(a, b))
            exit(2);
    }
    uint64_t checksum = 0;
    for (size_t i = 0; i < output_count; ++i)
        checksum += expected[i];
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = MODULAR_BYTES - bytes;
    config.budget.output_bytes = 3 * REPS * output_bytes + 8192;
    MeshContext *ctx = NULL;
    MeshValue *inputs[2] = {NULL, NULL};
    CHECK(mesh_context_create(&config, &ctx));
    double t0 = now();
    for (size_t i = 0; i < 2; ++i)
        CHECK(mesh_value_import(ctx, "signal.modular@1", &signals[i], sizeof signals[i], &inputs[i]));
    const double import = now() - t0;
    const MeshValue *args[] = {inputs[0], inputs[1]};
    char label[192], skip[80];
    snprintf(label, sizeof label, "modular_convolution left=%zu right=%zu width=%u seed=%u padded=%zu dense_products=%" PRIu64,
             n, m, width, (unsigned)seed, padded, products);
    snprintf(skip, sizeof skip, "not_run_analytic_%" PRIu64 "_products", products);
    const ConvolutionFixture fixture = {signals, padded};
    const ArrayCase sample = {label, "S41.convolve.v1", "array/u32", "u32", skip, {.operation_id = "signal.convolve"},
                              &fixture, expected, output_count, output_bytes, bytes, MODULAR_BYTES, structured_bytes,
                              explicit_bytes, checksum, construction, import, convolution_structured,
                              products <= DIRECT_PRODUCTS ? convolution_dense : NULL};
    compare_array_inputs(ctx, args, 2, &sample, NULL);
    mesh_value_release(inputs[1]);
    mesh_value_release(inputs[0]);
    CHECK(mesh_context_destroy(ctx));
    free(expected);
    free(coefficients);
}

typedef struct {
    const MeshGraphCsrInput *graph;
    size_t source, words;
} ReachabilityFixture;

static bool reach_mark(uint64_t *bits, size_t vertex)
{
    const uint64_t bit = UINT64_C(1) << (vertex % 64);
    const bool visited = (bits[vertex / 64] & bit) != 0;
    bits[vertex / 64] |= bit;
    return !visited;
}

static void reach_sparse(const void *fixture, void *result)
{
    const ReachabilityFixture *f = fixture;
    const MeshGraphCsrInput *graph = f->graph;
    uint64_t *bits = result;
    size_t *queue = malloc(graph->vertex_count * sizeof *queue);
    if (!queue)
        exit(1);
    memset(bits, 0, f->words * sizeof *bits);
    reach_mark(bits, f->source);
    queue[0] = f->source;
    size_t tail = 1;
    for (size_t i = 0; i < tail; ++i) {
        const size_t from = queue[i];
        for (size_t j = graph->offsets[from]; j < graph->offsets[from + 1]; ++j) {
            const size_t v = graph->destinations[j];
            if (reach_mark(bits, v))
                queue[tail++] = v;
        }
    }
    free(queue);
}

static void reach_dense(const void *fixture, void *result)
{
    const ReachabilityFixture *f = fixture;
    const MeshGraphCsrInput *graph = f->graph;
    const size_t n = graph->vertex_count;
    uint8_t *adjacency = calloc(n * n, sizeof *adjacency);
    size_t *queue = malloc(n * sizeof *queue);
    if (!adjacency || !queue)
        exit(1);
    for (size_t v = 0; v < n; ++v)
        for (size_t j = graph->offsets[v]; j < graph->offsets[v + 1]; ++j)
            adjacency[v * n + graph->destinations[j]] = 1;
    uint64_t *bits = result;
    memset(bits, 0, f->words * sizeof *bits);
    reach_mark(bits, f->source);
    queue[0] = f->source;
    size_t tail = 1;
    for (size_t i = 0; i < tail; ++i) {
        const uint8_t *row = adjacency + queue[i] * n;
        for (size_t v = 0; v < n; ++v)
            if (row[v] && reach_mark(bits, v))
                queue[tail++] = v;
    }
    free(queue);
    free(adjacency);
}

static void reachability_case(size_t n, size_t groups, size_t fanout, uint32_t seed)
{
    const double started = now();
    const size_t edge_count = n * fanout, block = n / groups;
    const size_t words = (n + 63) / 64, output_bytes = words * sizeof(uint64_t);
    const size_t bytes = (n + 1 + edge_count) * sizeof(size_t);
    size_t *offsets = malloc(bytes), *permutation = malloc(n * sizeof *permutation);
    if (!offsets || !permutation)
        exit(1);
    size_t *destinations = offsets + n + 1;
    for (size_t i = 0; i < n; ++i) {
        offsets[i] = i * fanout;
        permutation[i] = i;
    }
    offsets[n] = edge_count;
    uint32_t random = seed;
    for (size_t i = n; i > 1; --i) {
        const size_t j = matrix_word(&random) % i, v = permutation[i - 1];
        permutation[i - 1] = permutation[j];
        permutation[j] = v;
    }
    for (size_t g = 0; g < groups; ++g) {
        const size_t *members = permutation + g * block;
        for (size_t i = 0; i < block; ++i) {
            size_t *row = destinations + members[i] * fanout;
            row[0] = members[(i + 1) % block];
            const size_t rotation = matrix_word(&random) % block;
            for (size_t j = 1; j < fanout; ++j) {
                const size_t step = 2 + (rotation + j - 1) % (block - 2);
                row[j] = members[(i + step) % block];
            }
        }
    }
    const size_t group_start = (seed % groups) * block;
    const size_t source = permutation[group_start + matrix_word(&random) % block];
    const MeshGraphCsrInput model = {n, edge_count, offsets, destinations};
    const double construction = now() - started;
    uint64_t *expected = calloc(words, sizeof *expected);
    if (!expected)
        exit(1);
    for (size_t i = 0; i < block; ++i)
        reach_mark(expected, permutation[group_start + i]);
    free(permutation);

    const size_t structured = bytes + output_bytes + n * sizeof(size_t);
    const size_t explicit_bytes = structured + n * n;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = PROCESS_BYTES - bytes;
    config.budget.output_bytes = 3 * REPS * output_bytes + 8192;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "graph.csr@1", &model, sizeof model, &value));
    const double import = now() - import_start;
    const MeshAttr attr = {.key = "source", .kind = MESH_ATTR_U64, .as.u64 = source};
    const ReachabilityFixture fixture = {&model, source, words};
    const MeshValue *args[] = {value};
    char label[192];
    snprintf(label, sizeof label,
             "graph_reach vertices=%zu edges=%zu groups=%zu fanout=%zu width=1 seed=%u source=%zu dense_cells=%zu",
             n, edge_count, groups, fanout, (unsigned)seed, source, n * n);
    const ArrayCase sample = {label, "S36.csr.reachability.v1", "array/row-major-u64", "u64", "refused_by_byte_cap",
                              {"graph.reachability", &attr, 1}, &fixture, expected, words, output_bytes, bytes,
                              PROCESS_BYTES, structured, explicit_bytes, block, construction, import, reach_sparse,
                              explicit_bytes <= PROCESS_BYTES ? reach_dense : NULL};
    compare_array_inputs(ctx, args, 1, &sample, NULL);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
    free(expected);
    free(offsets);
}
