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
#include "../harness/timing.h"

#define CHECK(x)                                                                                           \
    do {                                                                                                   \
        MeshApiStatus s_ = (x);                                                                            \
        if (s_ != MESH_OK) {                                                                               \
            fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, __LINE__, #x, mesh_status_string(s_));            \
            exit(1);                                                                                       \
        }                                                                                                  \
    } while (0)
#define REPS BENCH_TIMING_REPS
enum { CANONICAL_BYTES = 64 };
static volatile int64_t sink;
static double now(void)
{
    return bench_timing_seconds();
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

/* Legacy reference kernels and their fixture adapters share the private types above. */
#include "../references/grouped.inc"
#include "../references/tensor.inc"
#include "../references/factors.inc"
#include "../references/matrices.inc"
#include "../references/processes.inc"
#include "../references/updates.inc"
#include "../references/discrete.inc"
#include "../references/linear.inc"
#include "../references/tropical.inc"
#include "../references/probability.inc"
#include "../references/statistics.inc"
#include "../references/symbolic.inc"
#include "../references/dyadic.inc"
#include "../references/polynomials.inc"
#include "../references/continuous.inc"
#include "../references/interpolation.inc"
#include "../references/modular.inc"
