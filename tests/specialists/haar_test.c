#include <mesh/formats/vector.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define ANALYZE "S80.haar.analyze.v1"
#define SPARSE "S80.haar.sparse.v1"
#define RECONSTRUCT "S80.haar.reconstruct.v1"
#define POINT "S80.haar.point.v1"
#define THRESHOLD "S80.haar.threshold.v1"
#define ERROR_PIN "S80.haar.error.v1"

static MeshValue *vector(MeshContext *ctx, size_t n, const uint64_t *labels, const int *entries)
{
    uint32_t magnitudes[16];
    MeshNumberInput cells[16] = {0};
    assert(n <= 16);
    for (size_t i = 0; i < n; ++i) {
        int x = entries[i];
        magnitudes[i] = (uint32_t)(x < 0 ? -x : x);
        if (x)
            cells[i].numerator = (MeshIntegerInput){x < 0 ? -1 : 1, 1, magnitudes + i};
    }
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, n, labels, cells};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &v) == MESH_OK);
    return v;
}

static MeshValue *call(MeshContext *ctx, MeshValue *input, const char *pin, const char *operation,
                       const char *name, uint64_t value, MeshApiStatus expected)
{
    const MeshAttr attr = {name, MESH_ATTR_U64, {.u64 = value}};
    const MeshRequest request = {operation, name ? &attr : NULL, name != NULL};
    const MeshValue *args[] = {input};
    MeshValue *result = input;
    size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, pin, &request, args, 1, NULL, &result) == expected);
    if (expected == MESH_OK)
        return result;
    assert(result == input && mesh_context_usage(ctx).live_bytes == live);
    return NULL;
}

static int64_t integer(MeshContext *ctx, MeshValue *x)
{
    int64_t answer;
    assert(mesh_value_get_i64(ctx, x, &answer) == MESH_OK);
    mesh_value_release(x);
    return answer;
}

static void fraction(MeshContext *ctx, MeshValue *x, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, x, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
    mesh_value_release(x);
}

static int64_t sample(MeshContext *ctx, MeshValue *v, size_t i)
{
    return integer(ctx, call(ctx, v, "mesh.vector.entry.v1", "vector.entry", "index", i, MESH_OK));
}

static void round_trip(MeshContext *ctx, const int *values, size_t n)
{
    MeshValue *input = vector(ctx, n, NULL, values);
    MeshValue *h = call(ctx, input, ANALYZE, "haar.analyze", NULL, 0, MESH_OK);
    mesh_value_release(input);
    MeshValue *back = call(ctx, h, RECONSTRUCT, "haar.reconstruct", NULL, 0, MESH_OK);
    for (size_t i = 0; i < n; ++i) {
        assert(sample(ctx, back, i) == values[i]);
        assert(integer(ctx, call(ctx, h, POINT, "haar.point", "index", i, MESH_OK)) == values[i]);
    }
    mesh_value_release(back);
    mesh_value_release(h);
}

/* Compare the certificate to the measured sample error, including two
 * successive projections. A repeated cutoff cannot discard a detail twice. */
static void check_error(MeshContext *ctx)
{
    const int values[] = {1, 3, 5, 7};
    MeshValue *v = vector(ctx, 4, NULL, values);
    MeshValue *h = call(ctx, v, ANALYZE, "haar.analyze", NULL, 0, MESH_OK);
    mesh_value_release(v);
    const size_t limits[] = {0, 2, 2, 8};
    const int expected[] = {0, 4, 4, 20};
    for (size_t k = 0; k < 4; ++k) {
        MeshValue *next = call(ctx, h, THRESHOLD, "haar.threshold", "limit", limits[k], MESH_OK);
        mesh_value_release(h);
        h = next;
        MeshValue *back = call(ctx, h, RECONSTRUCT, "haar.reconstruct", NULL, 0, MESH_OK);
        int64_t measured = 0;
        for (size_t i = 0; i < 4; ++i) {
            int64_t error = values[i] - sample(ctx, back, i);
            measured += error * error;
        }
        assert(measured == expected[k]);
        assert(integer(ctx, call(ctx, h, ERROR_PIN, "haar.error", NULL, 0, MESH_OK)) == measured);
        mesh_value_release(back);
    }
    mesh_value_release(h);
}

static void sparse_checks(MeshContext *ctx)
{
    /* The first and last details touch different halves and levels.
     * No root sum is supplied. */
    const uint64_t labels[] = {1, 3};
    const int values[] = {1, -1};
    MeshValue *v = vector(ctx, 2, labels, values);
    MeshValue *h = call(ctx, v, SPARSE, "haar.sparse", "size", 4, MESH_OK);
    const char *expected[] = {"1/4", "1/4", "-3/4", "1/4"};
    MeshValue *back = call(ctx, h, RECONSTRUCT, "haar.reconstruct", NULL, 0, MESH_OK);
    for (size_t i = 0; i < 4; ++i) {
        fraction(ctx, call(ctx, h, POINT, "haar.point", "index", i, MESH_OK), expected[i]);
        fraction(ctx, call(ctx, back, "mesh.vector.entry.v1", "vector.entry", "index", i, MESH_OK),
                 expected[i]);
    }
    mesh_value_release(back);
    MeshValue *filtered = call(ctx, h, THRESHOLD, "haar.threshold", "limit", 1, MESH_OK);
    fraction(ctx, call(ctx, filtered, ERROR_PIN, "haar.error", NULL, 0, MESH_OK), "3/4");
    assert(integer(ctx, call(ctx, filtered, POINT, "haar.point", "index", 3, MESH_OK)) == 0);
    call(ctx, h, POINT, "haar.point", "index", 4, MESH_RANGE);
    call(ctx, h, POINT, "haar.point", NULL, 0, MESH_INVALID);
    call(ctx, h, THRESHOLD, "haar.threshold", NULL, 0, MESH_INVALID);
    mesh_value_release(filtered);
    mesh_value_release(h);
    call(ctx, v, SPARSE, "haar.sparse", "size", 3, MESH_INVALID);
    call(ctx, v, SPARSE, "haar.sparse", "size", 2, MESH_INVALID);
    call(ctx, v, ANALYZE, "haar.analyze", NULL, 0, MESH_INVALID);
    mesh_value_release(v);
    v = vector(ctx, 2, (const uint64_t[]){3, 1}, values);
    call(ctx, v, SPARSE, "haar.sparse", "size", 4, MESH_INVALID);
    mesh_value_release(v);

    /* Only the last sibling pair is nonzero, despite a million samples. */
    const size_t n = 1u << 20;
    v = vector(ctx, 1, (const uint64_t[]){n - 1}, (const int[]){6});
    h = call(ctx, v, SPARSE, "haar.sparse", "size", n, MESH_OK);
    mesh_value_release(v);
    assert(integer(ctx, call(ctx, h, POINT, "haar.point", "index", n - 1, MESH_OK)) == -3);
    assert(integer(ctx, call(ctx, h, POINT, "haar.point", "index", n - 2, MESH_OK)) == 3);
    assert(integer(ctx, call(ctx, h, POINT, "haar.point", "index", n - 3, MESH_OK)) == 0);
    mesh_value_release(h);
}

int main(void)
{
    MeshContext *ctx = NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const uint32_t limbs[] = {0, 0, 1};
    const MeshNumberInput wide = {.numerator = {1, 3, limbs}};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 1, NULL, &wide};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &v) == MESH_OK);
    MeshValue *h = call(ctx, v, ANALYZE, "haar.analyze", NULL, 0, MESH_OK);
    MeshValue *back = call(ctx, h, RECONSTRUCT, "haar.reconstruct", NULL, 0, MESH_OK);
    fraction(ctx, call(ctx, back, "mesh.vector.entry.v1", "vector.entry", "index", 0, MESH_OK),
             "18446744073709551616");
    mesh_value_release(back);
    mesh_value_release(h);
    mesh_value_release(v);
    v = vector(ctx, 0, NULL, NULL);
    h = call(ctx, v, SPARSE, "haar.sparse", "size", 8, MESH_OK);
    assert(integer(ctx, call(ctx, h, POINT, "haar.point", "index", 4, MESH_OK)) == 0);
    mesh_value_release(h);
    mesh_value_release(v);
    const int values[] = {1, -2, 0, 9, -11, 12, 12, 1, 0, 0, 2, 3, 5, -1, -1, -6};
    for (size_t n = 1; n <= 16; n *= 2)
        round_trip(ctx, values, n);
    MeshValue *bad = vector(ctx, 3, NULL, values);
    call(ctx, bad, ANALYZE, "haar.analyze", NULL, 0, MESH_INVALID);
    mesh_value_release(bad);
    check_error(ctx);
    sparse_checks(ctx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle mesh.vector.entry.v1 inputs=4 domain=4 case=wide-dyadic-sample checks=1");
    puts("registration_oracle " ANALYZE " inputs=4 domain=4 case=dyadic-roundtrip checks=31");
    puts("registration_oracle " SPARSE " inputs=4 domain=4 case=specified-details checks=7");
    puts("registration_oracle " RECONSTRUCT " inputs=4 domain=4 case=sample-recovery checks=35");
    puts("registration_oracle " POINT " inputs=4 domain=4 case=path-sums checks=38");
    puts("registration_oracle " THRESHOLD " inputs=4 domain=4 case=repeated-cutoff checks=5");
    puts("registration_oracle " ERROR_PIN " inputs=4 domain=4 case=measured-squared-error checks=5");
    return 0;
}
