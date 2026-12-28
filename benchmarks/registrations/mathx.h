#ifndef MESH_REGISTRATION_MATHX_H
#define MESH_REGISTRATION_MATHX_H

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mesh/formats/vector.h>
#include "harness/timing.h"

typedef struct {
    int64_t numerator, denominator;
} MathxRat;

typedef struct {
    uint32_t numerator[2], denominator[2];
} MathxLimbs;

typedef struct {
    const char *pin, *operation, *method;
} MathxRoute;

static const char *const mathx_scales[] = {"small", "medium", "large"};

static inline void mathx_require(bool condition, const char *action)
{
    if (!condition) {
        fprintf(stderr, "math comparison: %s\n", action);
        exit(1);
    }
}

static inline void mathx_check(MeshContext *ctx, MeshApiStatus status, const char *action)
{
    if (status != MESH_OK) {
        fprintf(stderr, "math comparison %s: %s (%s)\n", action, mesh_status_string(status),
                ctx ? mesh_context_diagnostic(ctx).message : "");
        exit(1);
    }
}

static inline MeshContext *mathx_context(void)
{
    MeshContext *ctx = NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.budget.max_coefficient_bits = SIZE_MAX;
    mathx_check(NULL, mesh_context_create(&cfg, &ctx), "create context");
    return ctx;
}

static inline uint64_t mathx_magnitude(int64_t value)
{
    return value < 0 ? (uint64_t)(-(value + 1)) + 1 : (uint64_t)value;
}

static inline int64_t mathx_gcd(int64_t a, int64_t b)
{
    uint64_t first = mathx_magnitude(a), second = mathx_magnitude(b);
    while (second) {
        const uint64_t remainder = first % second;
        first = second;
        second = remainder;
    }
    return (int64_t)first;
}

static inline MathxRat mathx_rat(int64_t numerator, int64_t denominator)
{
    mathx_require(denominator != 0, "singular rational reference");
    const int64_t divisor = mathx_gcd(numerator, denominator);
    return (MathxRat){numerator / divisor * (denominator < 0 ? -1 : 1),
                      denominator / divisor * (denominator < 0 ? -1 : 1)};
}

static inline MathxRat mathx_int(int64_t value)
{
    return (MathxRat){value, 1};
}

static inline MathxRat mathx_add(MathxRat a, MathxRat b)
{
    const int64_t gcd = mathx_gcd(a.denominator, b.denominator);
    return mathx_rat(a.numerator * (b.denominator / gcd) + b.numerator * (a.denominator / gcd),
                     a.denominator * (b.denominator / gcd));
}

static inline MathxRat mathx_neg(MathxRat a)
{
    return (MathxRat){-a.numerator, a.denominator};
}

static inline MathxRat mathx_mul(MathxRat a, MathxRat b)
{
    const int64_t left = mathx_gcd(a.numerator, b.denominator);
    const int64_t right = mathx_gcd(b.numerator, a.denominator);
    return (MathxRat){(a.numerator / left) * (b.numerator / right), (a.denominator / right) * (b.denominator / left)};
}

static inline MathxRat mathx_div(MathxRat a, MathxRat b)
{
    return mathx_mul(a, mathx_rat(b.denominator, b.numerator));
}

static inline MathxRat mathx_pow(MathxRat a, size_t exponent)
{
    MathxRat result = mathx_int(1);
    for (size_t i = 0; i < exponent; ++i)
        result = mathx_mul(result, a);
    return result;
}

static inline long double mathx_real(MathxRat a)
{
    return (long double)a.numerator / a.denominator;
}

static inline MeshIntegerInput mathx_integer_input(int64_t value, uint32_t limbs[2])
{
    const uint64_t magnitude = mathx_magnitude(value);
    limbs[0] = (uint32_t)magnitude;
    limbs[1] = (uint32_t)(magnitude >> 32);
    return (MeshIntegerInput){(value > 0) - (value < 0), limbs[1] ? 2u : value != 0, value ? limbs : NULL};
}

static inline MeshNumberInput mathx_number(MathxRat value, MathxLimbs *limbs)
{
    return (MeshNumberInput){.numerator = mathx_integer_input(value.numerator, limbs->numerator),
                             .denominator = mathx_integer_input(value.denominator, limbs->denominator)};
}

static inline MeshValue *mathx_import(MeshContext *ctx, const char *format, const void *data, size_t size)
{
    MeshValue *result = NULL;
    mathx_check(ctx, mesh_value_import(ctx, format, data, size, &result), format);
    return result;
}

static inline MeshValue *mathx_scalar(MeshContext *ctx, MathxRat value)
{
    MathxLimbs limbs;
    const MeshNumberInput number = mathx_number(value, &limbs);
    return mathx_import(ctx, "scalar.rational@1", &number, sizeof number);
}

static inline MeshValue *mathx_interval(MeshContext *ctx, double lower, double upper)
{
    const MeshInterval input = {lower, upper};
    return mathx_import(ctx, "scalar.interval@1", &input, sizeof input);
}

static inline MeshValue *mathx_vector(MeshContext *ctx, MeshDomain domain, size_t n, const MathxRat *entries)
{
    MeshNumberInput *numbers = calloc(n, sizeof *numbers);
    MathxLimbs *limbs = calloc(n, sizeof *limbs);
    mathx_require(numbers && limbs, "allocate input vector");
    for (size_t i = 0; i < n; ++i) {
        if (domain == MESH_DOMAIN_INTERVAL) {
            const double point = (double)mathx_real(entries[i]);
            numbers[i].interval = (MeshInterval){point, point};
        } else {
            numbers[i] = mathx_number(entries[i], &limbs[i]);
            if (domain != MESH_DOMAIN_Q)
                numbers[i].denominator = (MeshIntegerInput){0};
        }
    }
    const MeshNumericVectorInput input = {domain, n, NULL, numbers};
    MeshValue *result = mathx_import(ctx, "vector.number@1", &input, sizeof input);
    free(limbs);
    free(numbers);
    return result;
}

static inline MeshPolicy mathx_policy(bool enclosed)
{
    MeshPolicy policy = mesh_policy_default();
    if (enclosed)
        policy.precision = MESH_PRECISION_ENCLOSED;
    return policy;
}

static inline MeshValue *mathx_call(MeshContext *ctx, const char *pin, const char *operation,
                                     const MeshAttr *attrs, size_t num_attrs, const MeshValue *const *args,
                                     size_t arity, bool enclosed)
{
    MeshValue *result = NULL;
    const MeshPolicy policy = mathx_policy(enclosed);
    const MeshRequest request = {operation, attrs, num_attrs};
    const MeshApiStatus status = pin ? mesh_call_specialist(ctx, pin, &request, args, arity, &policy, &result)
                                    : mesh_call(ctx, &request, args, arity, &policy, &result);
    mathx_check(ctx, status, pin ? pin : operation);
    return result;
}

static inline void mathx_variant(size_t scale)
{
#ifdef MESH_BENCH_PROBE
    mesh_bench_variant(mathx_scales[scale]);
#else
    (void)scale;
#endif
}

static inline void mathx_expect_rat(MeshContext *ctx, const MeshValue *actual, MathxRat expected)
{
    MeshBlob text = {0};
    char want[72];
    if (expected.denominator == 1)
        snprintf(want, sizeof want, "%" PRId64, expected.numerator);
    else
        snprintf(want, sizeof want, "%" PRId64 "/%" PRId64, expected.numerator, expected.denominator);
    mathx_check(ctx, mesh_value_export(ctx, actual, "text/canonical", NULL, 0, &text), "export number");
    if (strcmp(text.data, want))
        fprintf(stderr, "number is %s, expected %s\n", (const char *)text.data, want);
    mathx_require(!strcmp(text.data, want), "rational result differs from reference");
    mesh_blob_release(ctx, &text);
}

static inline void mathx_expect_interval(MeshContext *ctx, const MeshValue *actual,
                                         long double lower, long double upper, long double tolerance)
{
    MeshInterval observed;
    mathx_check(ctx, mesh_value_get_interval(ctx, actual, &observed), "read enclosure");
    if (!(observed.lower <= lower && observed.upper >= upper &&
          lower - observed.lower <= tolerance && observed.upper - upper <= tolerance))
        fprintf(stderr, "enclosure is [%.17g, %.17g], expected [%.20Lg, %.20Lg]\n",
                observed.lower, observed.upper, lower, upper);
    mathx_require(observed.lower <= lower && observed.upper >= upper &&
                  lower - observed.lower <= tolerance && observed.upper - upper <= tolerance,
                  "enclosure differs from reference");
}

static inline MeshValue *mathx_entry(MeshContext *ctx, const MeshValue *vector, size_t i, bool enclosed)
{
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
    return mathx_call(ctx, NULL, "vector.entry", &index, 1, &vector, 1, enclosed);
}

static inline void mathx_expect_vector(MeshContext *ctx, const MeshValue *result, const MathxRat *expected,
                                       size_t count, bool enclosed)
{
    MeshAxisGroup axis;
    for (size_t i = 0; i < count; ++i) {
        mathx_check(ctx, mesh_value_axis_group(result, "domain", i, &axis), "vector axis");
        mathx_require(axis.id_base == i && axis.count == 1, "vector coordinate differs");
        MeshValue *entry = mathx_entry(ctx, result, i, enclosed);
        if (enclosed)
            mathx_expect_interval(ctx, entry, mathx_real(expected[i]), mathx_real(expected[i]), 1e-10L);
        else
            mathx_expect_rat(ctx, entry, expected[i]);
        mesh_value_release(entry);
    }
    mathx_require(mesh_value_axis_group(result, "domain", count, &axis) == MESH_RANGE,
                  "vector contains additional coordinates");
}

typedef void (*MathxReference)(const void *problem, void *answer);

static inline uint64_t mathx_batch(MathxReference reference, const void *problem, const void *expected,
                                    void *answer, size_t answer_bytes, size_t batch, BenchWindow *window)
{
    const uint64_t start = bench_time_ns();
    for (size_t i = 0; i < batch; ++i) {
        reference(problem, answer);
        BENCH_KEEP(*(const unsigned char *)answer);
    }
    const uint64_t finish = bench_time_ns();
    mathx_require(finish >= start && !memcmp(answer, expected, answer_bytes), "unstable reference computation");
    if (window)
        *window = (BenchWindow){start, finish};
    return finish - start;
}

static inline void mathx_report(const MathxRoute *route, size_t scale, const char *axis, size_t size,
                                MathxReference reference, const void *problem, const void *expected, void *answer,
                                size_t answer_bytes, size_t scratch_bytes)
{
    uint64_t elapsed[BENCH_TIMING_REPS];
    BenchWindow windows[BENCH_TIMING_REPS];
    size_t batch = 1;
    for (;;) {
        const size_t next = bench_timing_batch(batch, mathx_batch(reference, problem, expected, answer,
                                                                answer_bytes, batch, NULL));
        if (next == batch)
            break;
        batch = next;
    }
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        elapsed[i] = mathx_batch(reference, problem, expected, answer, answer_bytes, batch, &windows[i]);
#ifdef GRID_CAPACITY
    grid_timing_windows(route->pin, windows);
    GRID_CAPACITY(route->pin, mathx_scales[scale], answer_bytes + scratch_bytes,
                  reference(problem, answer); BENCH_KEEP(*(const unsigned char *)answer));
#endif
    printf("mesh_reference {\"pin\":\"%s\",\"scale\":\"%s\",\"axis\":\"%s\",\"size\":%zu,"
           "\"method\":\"%s\",\"scope\":\"decoded operands to mathematical result\","
           "\"reference_bytes\":%zu,\"elapsed_ns\":[",
           route->pin, mathx_scales[scale], axis, size, route->method, answer_bytes + scratch_bytes);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%" PRIu64, i ? "," : "", elapsed[i]);
    fputs("],\"iterations\":[", stdout);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%zu", i ? "," : "", batch);
    puts("]}");
}

#endif
