#ifndef MESH_BENCHMARK_DSC_GRID_H
#define MESH_BENCHMARK_DSC_GRID_H

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mesh/mesh.h>
#include <mesh/formats/arithmetic.h>
#include <mesh/formats/vector.h>
#include "harness/timing.h"

typedef struct {
    const char *pin, *operation, *method, *scope;
} DscRoute;

static const char *const dsc_scales[] = {"small", "medium", "large"};

/* Nine-bit legacy tables and seven-element subset vectors, respectively. */
enum { DSC_MAX_ANSWER = 512, DSC_MAX_VECTOR = 128 };

static inline void dsc_require(bool pass, const char *action)
{
    if (!pass) {
        fprintf(stderr, "discrete registration grid: %s\n", action);
        exit(EXIT_FAILURE);
    }
}

static inline void dsc_ok(MeshContext *ctx, MeshApiStatus status, const char *action)
{
    if (status != MESH_OK) {
        fprintf(stderr, "discrete registration grid: %s: %s (%s)\n",
                action, mesh_status_string(status), mesh_context_diagnostic(ctx).message);
        exit(EXIT_FAILURE);
    }
}

static inline bool dsc_selected(const DscRoute *route)
{
    const char *pins = getenv("MESH_BENCH_PINS");
    if (!pins || !*pins)
        return true;
    for (const char *start = pins; *start;) {
        const size_t length = strcspn(start, ",");
        if (strlen(route->pin) == length && !memcmp(start, route->pin, length))
            return true;
        start += length + (start[length] != '\0');
    }
    return false;
}

static inline MeshContext *dsc_context(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = SIZE_MAX;
    config.budget.output_bytes = SIZE_MAX;
    config.budget.max_coefficient_bits = SIZE_MAX;
    MeshContext *ctx = NULL;
    dsc_require(mesh_context_create(&config, &ctx) == MESH_OK, "create context");
    return ctx;
}

static inline MeshValue *dsc_import(MeshContext *ctx, const char *format, const void *data, size_t bytes)
{
    MeshValue *value = NULL;
    dsc_ok(ctx, mesh_value_import(ctx, format, data, bytes, &value), format);
    return value;
}

static inline MeshValue *dsc_support(MeshContext *ctx, const char *pin, const char *operation,
                                     const MeshAttr *attrs, size_t count,
                                     const MeshValue *const *inputs, size_t arity)
{
    const MeshRequest request = {operation, attrs, count};
    MeshValue *value = NULL;
    dsc_ok(ctx, grid_support_value(ctx, pin, &request, inputs, arity, NULL, &value), pin);
    return value;
}

static inline MeshValue *dsc_measure(MeshContext *ctx, const DscRoute *route, size_t scale,
                                     const MeshAttr *attrs, size_t count,
                                     const MeshValue *const *inputs, size_t arity)
{
    const MeshRequest request = {route->operation, attrs, count};
    MeshValue *value = NULL;
#ifdef MESH_BENCH_PROBE
    mesh_bench_variant(dsc_scales[scale]);
#else
    (void)scale;
#endif
    dsc_ok(ctx, mesh_call_specialist(ctx, route->pin, &request, inputs, arity, NULL, &value), route->pin);
    return value;
}

static inline MeshAttr dsc_u64(const char *key, uint64_t v)
{
    return (MeshAttr){key, MESH_ATTR_U64, {.u64 = v}};
}

static inline MeshAttr dsc_list(const char *key, const uint64_t *v, size_t n)
{
    return (MeshAttr){key, MESH_ATTR_U64_LIST, {.u64_list = {v, n}}};
}

static inline MeshBlob dsc_export(MeshContext *ctx, const MeshValue *value, const char *format)
{
    MeshBlob blob = {0};
    dsc_ok(ctx, mesh_value_export(ctx, value, format, NULL, 0, &blob), format);
    return blob;
}

static inline MeshValue *dsc_child(MeshContext *ctx, const MeshValue *value, size_t index)
{
    MeshValue *out = NULL;
    dsc_ok(ctx, mesh_tuple_get(ctx, value, index, &out), "read tuple child");
    return out;
}

static inline void dsc_arity(const MeshValue *value, size_t expected)
{
    size_t count;
    dsc_require(mesh_tuple_size(value, &count) == MESH_OK && count == expected, "wrong tuple size");
}

static inline int64_t dsc_read_integer(MeshContext *ctx, const MeshValue *value)
{
    int64_t actual;
    dsc_ok(ctx, mesh_value_get_i64(ctx, value, &actual), "read integer");
    return actual;
}

static inline int64_t dsc_child_integer(MeshContext *ctx, const MeshValue *value, size_t index)
{
    MeshValue *child = dsc_child(ctx, value, index);
    const int64_t actual = dsc_read_integer(ctx, child);
    mesh_value_release(child);
    return actual;
}

static inline void dsc_integer(MeshContext *ctx, const MeshValue *value, int64_t expected)
{
    dsc_require(dsc_read_integer(ctx, value) == expected, "integer differs from reference");
}

static inline void dsc_data(MeshContext *ctx, const MeshValue *value, const char *format,
                            const void *expected, size_t bytes)
{
    MeshBlob blob = dsc_export(ctx, value, format);
    dsc_require(blob.size == bytes && (!bytes || !memcmp(blob.data, expected, bytes)),
                "decoded data differs from reference");
    mesh_blob_release(ctx, &blob);
}

static inline void dsc_fraction(MeshContext *ctx, const MeshValue *value, int64_t num, int64_t den)
{
    int64_t a = den, b = num < 0 ? -num : num;
    while (b) {
        const int64_t r = a % b;
        a = b;
        b = r;
    }
    num /= a;
    den /= a;
    char text[80];
    if (den == 1)
        snprintf(text, sizeof text, "%" PRId64, num);
    else
        snprintf(text, sizeof text, "%" PRId64 "/%" PRId64, num, den);
    dsc_data(ctx, value, "text/canonical", text, strlen(text));
}

static inline void dsc_numbers(const int64_t *values, size_t count, MeshNumberInput *inputs, uint32_t *words)
{
    for (size_t i = 0; i < count; ++i) {
        const int64_t number = values[i];
        words[i] = (uint32_t)(number < 0 ? -number : number);
        inputs[i] = (MeshNumberInput){.numerator = {
            number < 0 ? -1 : (number > 0), number != 0, number ? &words[i] : NULL,
        }};
    }
}

static inline MeshValue *dsc_import_q_vector(MeshContext *ctx, const int64_t *values, size_t count)
{
    dsc_require(count <= DSC_MAX_VECTOR, "oversized vector input");
    MeshNumberInput inputs[DSC_MAX_VECTOR];
    uint32_t words[DSC_MAX_VECTOR];
    dsc_numbers(values, count, inputs, words);
    const MeshNumericVectorInput vector = {MESH_DOMAIN_Q, count, NULL, inputs};
    return dsc_import(ctx, "vector.number@1", &vector, sizeof vector);
}

static inline void dsc_read_vector(MeshContext *ctx, const MeshValue *value, int64_t *out, size_t count)
{
    MeshValueInfo info;
    dsc_ok(ctx, mesh_value_describe(value, &info), "describe numeric vector");
    dsc_require(info.logical_axis_count_known && info.logical_axis_count == count, "wrong numeric vector length");
    for (size_t i = 0; i < count; ++i) {
        const MeshAttr attr = dsc_u64("index", i);
        MeshValue *entry = dsc_support(ctx, "mesh.vector.entry.v1", "vector.entry", &attr, 1, &value, 1);
        out[i] = dsc_read_integer(ctx, entry);
        mesh_value_release(entry);
    }
}

static inline void dsc_bits(uint64_t point, size_t n, uint64_t *bits)
{
    for (size_t i = 0; i < n; ++i)
        bits[i] = (point >> i) & 1u;
}

static inline uint64_t dsc_packed(const uint64_t *bits, size_t n)
{
    uint64_t point = 0;
    for (size_t i = 0; i < n; ++i) {
        dsc_require(bits[i] <= 1, "nonbinary coordinate");
        point |= bits[i] << i;
    }
    return point;
}

static inline uint64_t dsc_read_bits(MeshContext *ctx, const MeshValue *value, size_t n)
{
    MeshBlob blob = dsc_export(ctx, value, "array/row-major-u64");
    dsc_require(blob.size == n * sizeof(uint64_t), "wrong bit vector length");
    const uint64_t result = dsc_packed(blob.data, n);
    mesh_blob_release(ctx, &blob);
    return result;
}

typedef void (*DscReference)(const void *input, size_t operation, int64_t *answer);

static inline uint64_t dsc_batch(DscReference run, const void *input, size_t operation, size_t batch,
                                 const int64_t *expected, size_t count, BenchWindow *window)
{
    dsc_require(count <= DSC_MAX_ANSWER, "oversized timed result");
    int64_t answer[DSC_MAX_ANSWER];
    const uint64_t start = bench_time_ns();
    for (size_t j = 0; j < batch; ++j) {
        run(input, operation, answer);
        BENCH_KEEP(answer);
    }
    const uint64_t end = bench_time_ns();
    dsc_require(end >= start && !memcmp(answer, expected, count * sizeof *answer), "unstable reference");
    if (window)
        *window = (BenchWindow){start, end};
    return end - start;
}

static inline void dsc_report(const DscRoute *route, size_t scale, const char *axis, size_t size,
                              DscReference run, const void *input, size_t operation,
                              const int64_t *expected, size_t count, size_t scratch_bytes)
{
    uint64_t elapsed[BENCH_TIMING_REPS];
    BenchWindow windows[BENCH_TIMING_REPS];
    size_t batch = 1;
    for (;;) {
        const size_t next = bench_timing_batch(batch, dsc_batch(run, input, operation, batch, expected, count, NULL));
        if (next == batch)
            break;
        batch = next;
    }
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        elapsed[i] = dsc_batch(run, input, operation, batch, expected, count, &windows[i]);
    grid_timing_windows(route->pin, windows);
    GRID_CAPACITY(route->pin, dsc_scales[scale], scratch_bytes + count * sizeof *expected, {
        int64_t answer[DSC_MAX_ANSWER];
        run(input, operation, answer);
        BENCH_KEEP(answer);
    });
    printf("mesh_reference {\"pin\":\"%s\",\"scale\":\"%s\",\"axis\":\"%s\",\"size\":%zu,"
           "\"method\":\"%s\",\"scope\":\"%s\",\"reference_bytes\":%zu,\"elapsed_ns\":[",
           route->pin, dsc_scales[scale], axis, size, route->method, route->scope,
           scratch_bytes + count * sizeof *expected);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%" PRIu64, i ? "," : "", elapsed[i]);
    fputs("],\"iterations\":[", stdout);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%zu", i ? "," : "", batch);
    puts("]}");
}

#endif
