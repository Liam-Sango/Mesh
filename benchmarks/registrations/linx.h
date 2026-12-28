#ifndef MESH_REGISTRATION_LINX_H
#define MESH_REGISTRATION_LINX_H

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mesh/mesh.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>
#include "harness/timing.h"

#define LX_COUNT(a) (sizeof(a) / sizeof(*(a)))
#define LX_U64(key, value) ((MeshAttr){key, MESH_ATTR_U64, {.u64 = value}})
#define LX_LIST(key, array, count) ((MeshAttr){key, MESH_ATTR_U64_LIST, {.u64_list = {array, count}}})

typedef struct {
    const char *pin, *operation, *method;
} LxRoute;

enum { LX_MAX_CELLS = 1024, LX_MAX_COORDINATES = 32, LX_MAX_IMPORT = 128, LX_MAX_SYSTEM = 16 };

typedef void (*LxReference)(const void *, size_t, double *);

static const char *const lx_scales[] = {"small", "medium", "large"};

static inline void lx_require(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "linear registration grid: %s\n", what);
        exit(EXIT_FAILURE);
    }
}

static inline void lx_ok(MeshContext *ctx, MeshApiStatus status, const char *what)
{
    if (status != MESH_OK) {
        fprintf(stderr, "linear registration grid %s: %s (%s)\n", what, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
        exit(EXIT_FAILURE);
    }
}

static inline MeshContext *lx_context(void)
{
    MeshContext *ctx = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.max_coefficient_bits = SIZE_MAX;
    lx_ok(ctx, mesh_context_create(&config, &ctx), "create context");
    return ctx;
}

static inline MeshValue *lx_import(MeshContext *ctx, const char *format, const void *data, size_t bytes)
{
    MeshValue *result = NULL;
    lx_ok(ctx, mesh_value_import(ctx, format, data, bytes, &result), format);
    return result;
}

static inline MeshValue *lx_call(MeshContext *ctx, const char *pin, const char *operation,
                                 const MeshAttr *attrs, size_t attr_count,
                                 const MeshValue *a, const MeshValue *b, const MeshValue *c)
{
    const MeshRequest request = {operation, attrs, attr_count};
    const MeshValue *args[] = {a, b, c};
    const size_t arity = c ? 3 : b ? 2 : 1;
    MeshPolicy policy = mesh_policy_default();
    policy.allow_dense = true;
    policy.compact_only = false;
    if (!strcmp(operation, "linear.rayleigh"))
        policy.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *result = NULL;
    MeshApiStatus status = pin ? mesh_call_specialist(ctx, pin, &request, args, arity, &policy, &result)
                               : mesh_call(ctx, &request, args, arity, &policy, &result);
    lx_ok(ctx, status, pin ? pin : operation);
    return result;
}

static inline void lx_numbers(const double *x, size_t n, MeshNumberInput *numbers, uint32_t *limbs)
{
    /* Fixture inputs use integers and dyadic fractions. */
    for (size_t i = 0; i < n; ++i) {
        unsigned denominator = 1;
        double numerator = x[i];
        while (trunc(numerator) != numerator && denominator < 65536) {
            denominator *= 2;
            numerator *= 2;
        }
        lx_require(trunc(numerator) == numerator && fabs(numerator) <= UINT32_MAX,
                   "fixture value does not fit the dyadic input encoding");
        limbs[2 * i] = (uint32_t)fabs(numerator);
        limbs[2 * i + 1] = denominator;
        numbers[i] = (MeshNumberInput){
            .numerator = {numerator < 0 ? -1 : numerator > 0, numerator != 0,
                          numerator ? limbs + 2 * i : NULL},
            .denominator = {denominator != 1, denominator != 1,
                            denominator != 1 ? limbs + 2 * i + 1 : NULL}
        };
    }
}

static inline MeshValue *lx_vector(MeshContext *ctx, MeshDomain domain, const double *x, size_t n)
{
    MeshNumberInput numbers[LX_MAX_IMPORT];
    uint32_t limbs[2 * LX_MAX_IMPORT];
    lx_require(n <= LX_MAX_IMPORT, "oversized numeric vector fixture");
    lx_numbers(x, n, numbers, limbs);
    const MeshNumericVectorInput input = {domain, n, NULL, numbers};
    return lx_import(ctx, "vector.number@1", &input, sizeof input);
}

static inline MeshValue *lx_scalar(MeshContext *ctx, double x)
{
    MeshNumberInput number;
    uint32_t limbs[2];
    lx_numbers(&x, 1, &number, limbs);
    return lx_import(ctx, "scalar.rational@1", &number, sizeof number);
}

static inline MeshCsrInput lx_csr_input(const double *x, size_t rows, size_t cols, size_t *offsets,
                                        size_t *columns, MeshNumberInput *values, uint32_t *limbs)
{
    double packed[LX_MAX_IMPORT];
    lx_require(rows <= LX_MAX_COORDINATES && cols <= LX_MAX_COORDINATES &&
               rows * cols <= LX_MAX_IMPORT, "oversized CSR fixture");
    size_t nnz = 0;
    offsets[0] = 0;
    for (size_t i = 0; i < rows; ++i) {
        for (size_t j = 0; j < cols; ++j)
            if (x[i * cols + j] != 0) {
                columns[nnz] = j;
                packed[nnz++] = x[i * cols + j];
            }
        offsets[i + 1] = nnz;
    }
    lx_numbers(packed, nnz, values, limbs);
    return (MeshCsrInput){MESH_DOMAIN_Q, rows, cols, nnz, offsets, columns,
                          rows + 1, nnz, values, nnz};
}

static inline MeshValue *lx_csr(MeshContext *ctx, const double *x, size_t rows, size_t cols)
{
    size_t offsets[LX_MAX_COORDINATES + 1], columns[LX_MAX_IMPORT];
    MeshNumberInput values[LX_MAX_IMPORT];
    uint32_t limbs[2 * LX_MAX_IMPORT];
    const MeshCsrInput input = lx_csr_input(x, rows, cols, offsets, columns, values, limbs);
    return lx_import(ctx, "linear.csr@1", &input, sizeof input);
}

static inline double lx_read(MeshContext *ctx, const MeshValue *scalar)
{
    MeshBlob blob = {0};
    lx_ok(ctx, mesh_value_export(ctx, scalar, "text/canonical", NULL, 0, &blob), "read scalar");
    char *end;
    const char *start = blob.data;
    double value = strtod(start, &end);
    lx_require(end != start, "unreadable scalar");
    if (*end == '/') {
        const char *denominator = end + 1;
        value /= strtod(denominator, &end);
        lx_require(end != denominator, "unreadable denominator");
    }
    lx_require(!*end && isfinite(value), "invalid scalar");
    mesh_blob_release(ctx, &blob);
    return value;
}

static inline double lx_entry(MeshContext *ctx, const MeshValue *value, size_t index)
{
    const MeshAttr attr = LX_U64("index", index);
    MeshValue *item = lx_call(ctx, NULL, "vector.entry", &attr, 1, value, NULL, NULL);
    const double answer = lx_read(ctx, item);
    mesh_value_release(item);
    return answer;
}

static inline void lx_equal(double actual, double expected)
{
    if (!(fabs(actual - expected) <= 1e-10 * fmax(1, fabs(expected)))) {
        fprintf(stderr, "linear registration grid: expected %.17g, got %.17g\n", expected, actual);
        exit(EXIT_FAILURE);
    }
}

static inline void lx_check_vector(MeshContext *ctx, const MeshValue *value, const double *x, size_t n)
{
    MeshValueInfo info;
    lx_ok(ctx, mesh_value_describe(value, &info), "vector description");
    lx_require(info.logical_axis_count_known && info.logical_axis_count == n, "wrong vector length");
    for (size_t i = 0; i < n; ++i) {
        MeshAxisGroup coordinate;
        lx_ok(ctx, mesh_value_axis_group(value, "domain", i, &coordinate), "vector coordinate");
        lx_require(coordinate.id_base == i && coordinate.count == 1, "wrong vector coordinate");
        lx_equal(lx_entry(ctx, value, i), x[i]);
    }
}

static inline void lx_check_matrix(MeshContext *ctx, const MeshValue *mat, const char *apply,
                                    const double *a, size_t rows, size_t cols)
{
    lx_require(rows <= LX_MAX_COORDINATES && cols <= LX_MAX_COORDINATES, "oversized matrix fixture");
    for (size_t j = 0; j < cols; ++j) {
        double unit[LX_MAX_COORDINATES], expected[LX_MAX_COORDINATES];
        for (size_t k = 0; k < cols; ++k)
            unit[k] = k == j;
        for (size_t i = 0; i < rows; ++i)
            expected[i] = a[i * cols + j];
        MeshValue *basis = lx_vector(ctx, MESH_DOMAIN_Q, unit, cols);
        MeshValue *column = lx_call(ctx, NULL, apply, NULL, 0, mat, basis, NULL);
        lx_check_vector(ctx, column, expected, rows);
        mesh_value_release(column);
        mesh_value_release(basis);
    }
}

static inline double lx_dot(const double *x, const double *y, size_t n)
{
    double result = 0;
    for (size_t i = 0; i < n; ++i)
        result += x[i] * y[i];
    return result;
}

static inline void lx_matvec(const double *a, const double *x, double *out, size_t rows, size_t cols)
{
    for (size_t i = 0; i < rows; ++i)
        out[i] = lx_dot(a + i * cols, x, cols);
}

static inline void lx_product(const double *a, const double *b, double *out, size_t m, size_t k, size_t n)
{
    for (size_t i = 0; i < m; ++i)
        for (size_t j = 0; j < n; ++j) {
            double total = 0;
            for (size_t p = 0; p < k; ++p)
                total += a[i * k + p] * b[p * n + j];
            out[i * n + j] = total;
        }
}

/* In-place partial-pivot Gaussian elimination on [A | RHS]. */
static inline double lx_eliminate(double *aug, size_t n, size_t stride)
{
    double determinant = 1;
    for (size_t j = 0; j < n; ++j) {
        size_t pivot = j;
        for (size_t i = j + 1; i < n; ++i)
            if (fabs(aug[i * stride + j]) > fabs(aug[pivot * stride + j]))
                pivot = i;
        lx_require(aug[pivot * stride + j] != 0, "singular reference system");
        if (pivot != j) {
            determinant = -determinant;
            for (size_t k = j; k < stride; ++k) {
                const double swap = aug[pivot * stride + k];
                aug[pivot * stride + k] = aug[j * stride + k];
                aug[j * stride + k] = swap;
            }
        }
        const double diag = aug[j * stride + j];
        determinant *= diag;
        for (size_t i = j + 1; i < n; ++i) {
            const double ratio = aug[i * stride + j] / diag;
            aug[i * stride + j] = 0;
            for (size_t k = j + 1; k < stride; ++k)
                aug[i * stride + k] -= ratio * aug[j * stride + k];
        }
    }
    return determinant;
}

static inline void lx_backsolve(const double *aug, size_t n, size_t stride, size_t column, double *out)
{
    for (size_t i = n; i-- > 0;) {
        double result = aug[i * stride + column];
        for (size_t j = i + 1; j < n; ++j)
            result -= aug[i * stride + j] * out[j];
        out[i] = result / aug[i * stride + i];
    }
}

static inline double lx_solve(const double *a, const double *b, size_t n, double *out)
{
    const size_t stride = n + (b != NULL);
    double aug[LX_MAX_SYSTEM * (LX_MAX_SYSTEM + 1)];
    lx_require(n <= LX_MAX_SYSTEM, "oversized dense solve fixture");
    for (size_t i = 0; i < n; ++i) {
        memcpy(aug + i * stride, a + i * n, n * sizeof *aug);
        if (b)
            aug[i * stride + n] = b[i];
    }
    const double determinant = lx_eliminate(aug, n, stride);
    if (b)
        lx_backsolve(aug, n, stride, n, out);
    return determinant;
}

static inline uint64_t lx_batch(LxReference reference, const void *data, size_t task,
                                size_t n, size_t iterations, const double *expected, BenchWindow *window)
{
    double answer[LX_MAX_CELLS];
    lx_require(n <= LX_MAX_CELLS, "oversized reference answer");
    const uint64_t start = bench_time_ns();
    for (size_t i = 0; i < iterations; ++i) {
        reference(data, task, answer);
        BENCH_KEEP(answer);
    }
    const uint64_t finish = bench_time_ns();
    lx_require(finish >= start && !memcmp(expected, answer, n * sizeof *answer), "unstable reference");
    if (window)
        *window = (BenchWindow){start, finish};
    return finish - start;
}

static inline void lx_report(const LxRoute *route, size_t scale, const char *axis, size_t size,
                             const char *scope, size_t reference_bytes, size_t checked,
                             LxReference reference, const void *data, size_t task,
                             const double *expected, size_t n)
{
    uint64_t samples[BENCH_TIMING_REPS];
    BenchWindow windows[BENCH_TIMING_REPS];
    size_t iterations = 1;
    for (;;) {
        const size_t next = bench_timing_batch(iterations,
                                               lx_batch(reference, data, task, n, iterations, expected, NULL));
        if (next == iterations)
            break;
        iterations = next;
    }
    for (size_t i = 0; i < LX_COUNT(samples); ++i)
        samples[i] = lx_batch(reference, data, task, n, iterations, expected, &windows[i]);
    grid_timing_windows(route->pin, windows);
    GRID_CAPACITY(route->pin, lx_scales[scale], reference_bytes, {
        double result[LX_MAX_CELLS];
        reference(data, task, result);
        BENCH_KEEP(result);
    });
    printf("mesh_reference {\"pin\":\"%s\",\"scale\":\"%s\",\"axis\":\"%s\",\"size\":%zu,"
           "\"method\":\"%s\",\"scope\":\"%s\",\"reference_bytes\":%zu,\"checked_entries\":%zu,"
           "\"elapsed_ns\":[", route->pin, lx_scales[scale], axis, size, route->method,
           scope, reference_bytes, checked);
    for (size_t i = 0; i < LX_COUNT(samples); ++i)
        printf("%s%" PRIu64, i ? "," : "", samples[i]);
    fputs("],\"iterations\":[", stdout);
    for (size_t i = 0; i < LX_COUNT(samples); ++i)
        printf("%s%zu", i ? "," : "", iterations);
    puts("]}");
}

static inline void lx_variant(size_t scale)
{
#ifdef MESH_BENCH_PROBE
    mesh_bench_variant(lx_scales[scale]);
#else
    (void)scale;
#endif
}

#endif
