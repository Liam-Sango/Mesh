#ifndef MESH_TEST_PROPERTY_CASES_H
#define MESH_TEST_PROPERTY_CASES_H

#include <mesh/formats/vector.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t seed;
    uint32_t state;
    size_t index;
    const char *name;
} PropertyCase;

/* A fixed-width LCG. Use the upper bits so sign and parity vary across draws. */
static inline uint32_t property_draw(PropertyCase *test, uint32_t count)
{
    test->state = test->state * UINT32_C(1664525) + UINT32_C(1013904223);
    return (test->state >> 16) % count;
}

static inline void property_fail(const PropertyCase *test, const char *operation, const char *detail)
{
    fprintf(stderr, "%s seed=0x%08" PRIx32 " case=%zu %s: %s\n",
            test->name, test->seed, test->index, operation, detail);
    exit(EXIT_FAILURE);
}

static inline void property_check(const PropertyCase *test, bool condition,
                                  const char *operation, const char *detail)
{
    if (!condition)
        property_fail(test, operation, detail);
}

static inline void property_status(const PropertyCase *test, MeshContext *ctx,
                                   const char *operation, MeshApiStatus actual, MeshApiStatus expected)
{
    if (actual != expected) {
        const MeshDiagnostic d = mesh_context_diagnostic(ctx);
        char detail[320];
        snprintf(detail, sizeof detail, "expected %s, got %s (node=%" PRIu32 ", %s)",
                 mesh_status_string(expected), mesh_status_string(actual), d.node,
                 d.message ? d.message : "");
        property_fail(test, operation, detail);
    }
}

static inline MeshContext *property_context(const PropertyCase *test, size_t work)
{
    MeshContext *ctx = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = work;
    property_status(test, NULL, "mesh_context_create", mesh_context_create(&config, &ctx), MESH_OK);
    return ctx;
}

static inline void property_destroy(const PropertyCase *test, MeshContext *ctx)
{
    property_status(test, NULL, "mesh_context_destroy", mesh_context_destroy(ctx), MESH_OK);
}

static inline MeshValue *property_import(const PropertyCase *test, MeshContext *ctx,
                                        const char *format, const void *input, size_t size)
{
    MeshValue *value = NULL;
    property_status(test, ctx, format, mesh_value_import(ctx, format, input, size, &value), MESH_OK);
    return value;
}

static inline MeshValue *property_vector(const PropertyCase *test, MeshContext *ctx,
                                        MeshDomain domain, const int64_t *values,
                                        const uint32_t *denominators, size_t count)
{
    uint32_t limbs[128][2];
    MeshNumberInput numbers[128] = {0};
    property_check(test, count <= sizeof numbers / sizeof *numbers, "test vector", "too many cells");
    for (size_t i = 0; i < count; ++i) {
        if (!values[i])
            continue;
        const uint64_t magnitude = values[i] < 0 ? UINT64_C(0) - (uint64_t)values[i] : (uint64_t)values[i];
        limbs[i][0] = (uint32_t)magnitude;
        limbs[i][1] = (uint32_t)(magnitude >> 32);
        numbers[i].numerator = (MeshIntegerInput){values[i] < 0 ? -1 : 1, limbs[i][1] ? 2 : 1, limbs[i]};
        if (denominators && denominators[i] > 1)
            numbers[i].denominator = (MeshIntegerInput){1, 1, denominators + i};
    }
    const MeshNumericVectorInput input = {domain, count, NULL, numbers};
    return property_import(test, ctx, "vector.number@1", &input, sizeof input);
}

static inline MeshValue *property_call(const PropertyCase *test, MeshContext *ctx,
                                      const char *pin, const MeshRequest *request,
                                      const MeshValue *const *inputs, size_t count,
                                      const MeshPolicy *policy, MeshApiStatus expected)
{
    MeshValue *sentinel = count ? (MeshValue *)inputs[0] : NULL;
    MeshValue *result = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = pin
        ? mesh_call_specialist(ctx, pin, request, inputs, count, policy, &result)
        : mesh_call(ctx, request, inputs, count, policy, &result);
    property_status(test, ctx, pin ? pin : request->operation_id, status, expected);
    if (status == MESH_OK) {
        property_check(test, result != NULL, request->operation_id, "missing result");
        return result;
    }
    const MeshAccounting after = mesh_context_usage(ctx);
    property_check(test, result == sentinel, request->operation_id, "published result on failure");
    property_check(test, after.live_bytes == before.live_bytes &&
                         after.emitted_bytes == before.emitted_bytes,
                   request->operation_id, "failure changed live storage or emitted bytes");
    return NULL;
}

static inline MeshValue *property_entry(const PropertyCase *test, MeshContext *ctx,
                                       const MeshValue *vector, uint64_t index, const MeshPolicy *policy)
{
    const MeshAttr at = {"index", MESH_ATTR_U64, {.u64 = index}};
    const MeshRequest request = {"vector.entry", &at, 1};
    return property_call(test, ctx, NULL, &request, &vector, 1, policy, MESH_OK);
}

static inline MeshValueInfo property_expect_metadata(const PropertyCase *test, const MeshValue *value,
                                                     const char *format, MeshDomain domain, MeshPrecision precision)
{
    MeshValueInfo info;
    property_status(test, NULL, "mesh_value_describe", mesh_value_describe(value, &info), MESH_OK);
    property_check(test, !strcmp(info.format_id, format) && info.domain == domain &&
                         info.guarantee == precision, format, "unexpected result metadata");
    return info;
}

static inline void property_expect_exact_vector(const PropertyCase *test, const MeshValue *value,
                                                 MeshDomain domain, size_t length)
{
    const MeshValueInfo info = property_expect_metadata(test, value, "vector.number@1", domain, MESH_PRECISION_EXACT);
    if (!info.logical_axis_count_known || info.logical_axis_count != length) {
        char detail[120];
        if (info.logical_axis_count_known)
            snprintf(detail, sizeof detail, "expected length %zu, got %" PRIu64, length, info.logical_axis_count);
        else
            snprintf(detail, sizeof detail, "expected length %zu, got unknown length", length);
        property_fail(test, "vector.number@1", detail);
    }
}

static inline void property_expect_fraction(const PropertyCase *test, MeshContext *ctx, const MeshValue *value,
                                            int64_t numerator, int64_t denominator, size_t entry)
{
    int64_t a = numerator % denominator, b = denominator;
    if (a < 0)
        a = -a;
    while (a) {
        const int64_t rem = b % a;
        b = a;
        a = rem;
    }
    numerator /= b;
    denominator /= b;
    char expected[64];
    if (denominator == 1)
        snprintf(expected, sizeof expected, "%" PRId64, numerator);
    else
        snprintf(expected, sizeof expected, "%" PRId64 "/%" PRId64, numerator, denominator);
    MeshBlob blob = {0};
    property_status(test, ctx, "text/canonical",
                    mesh_value_export(ctx, value, "text/canonical", NULL, 0, &blob), MESH_OK);
    if (blob.size != strlen(expected) || memcmp(blob.data, expected, blob.size)) {
        char detail[192];
        snprintf(detail, sizeof detail, "entry=%zu expected %s, got %.96s",
                 entry, expected, (const char *)blob.data);
        property_fail(test, "text/canonical", detail);
    }
    mesh_blob_release(ctx, &blob);
}

static inline void property_expect_entry(const PropertyCase *test, MeshContext *ctx, const MeshValue *vector,
                                         size_t index, int64_t numerator, int64_t denominator)
{
    MeshValue *value = property_entry(test, ctx, vector, index, NULL);
    property_expect_fraction(test, ctx, value, numerator, denominator, index);
    mesh_value_release(value);
}

static inline void property_expect_integers(const PropertyCase *test, MeshContext *ctx, const MeshValue *value,
                                            const int64_t *expected, size_t count)
{
    MeshBlob blob = {0};
    property_status(test, ctx, "array/row-major-i64",
                    mesh_value_export(ctx, value, "array/row-major-i64", NULL, 0, &blob), MESH_OK);
    property_check(test, blob.size == count * sizeof *expected, "array/row-major-i64", "unexpected result length");
    for (size_t i = 0; i < count; ++i) {
        int64_t actual;
        memcpy(&actual, (const char *)blob.data + i * sizeof actual, sizeof actual);
        if (actual != expected[i]) {
            char detail[120];
            snprintf(detail, sizeof detail, "entry=%zu expected %" PRId64 ", got %" PRId64,
                     i, expected[i], actual);
            property_fail(test, "array/row-major-i64", detail);
        }
    }
    mesh_blob_release(ctx, &blob);
}

static inline void property_expect_live(const PropertyCase *test, MeshContext *ctx, size_t live)
{
    property_check(test, mesh_context_usage(ctx).live_bytes == live, "mesh_context_usage", "live storage changed");
}

#endif
