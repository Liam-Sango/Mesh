/* Compare each field and the signed lift with direct integer products. */
#include <mesh/formats/vector.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>

#define FIRST "S78.convolution.p2013265921.v1"
#define SECOND "S78.convolution.p1811939329.v1"
#define SIGNED "S78.convolution.integer.v1"

static MeshValue *vector(MeshContext *ctx, size_t n, const int64_t *a, const uint64_t *ids)
{
    MeshNumberInput cells[19] = {0};
    uint32_t digits[19][2];
    assert(n <= 19);
    for (size_t i = 0; i < n; ++i) {
        if (!a[i])
            continue;
        uint64_t v = a[i] < 0 ? UINT64_C(0) - (uint64_t)a[i] : (uint64_t)a[i];
        digits[i][0] = (uint32_t)v;
        digits[i][1] = (uint32_t)(v >> 32);
        cells[i].numerator = (MeshIntegerInput){a[i] < 0 ? -1 : 1, digits[i][1] ? 2 : 1, digits[i]};
    }
    const MeshNumericVectorInput input = {MESH_DOMAIN_Z, n, ids, cells};
    MeshValue *out = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &out) == MESH_OK);
    return out;
}

static void check(MeshContext *ctx, const int64_t *a, size_t n, const int64_t *b, size_t m,
                  const uint64_t *ids, MeshApiStatus expected)
{
    static const char *const pins[] = {FIRST, SECOND, SIGNED};
    static const char *const operations[] = {"signal.convolve_p2013265921", "signal.convolve_p1811939329",
                                              "signal.convolve_integer"};
    const int64_t primes[] = {2013265921, 1811939329};
    MeshValue *x = vector(ctx, n, a, ids), *y = vector(ctx, m, b, NULL);
    const MeshValue *args[] = {x, y};
    const size_t before = mesh_context_usage(ctx).live_bytes;
    for (size_t f = 0; f < 3; ++f) {
        MeshValue *out = x;
        const MeshRequest req = {.operation_id = operations[f]};
        MeshApiStatus s = mesh_call_specialist(ctx, pins[f], &req, args, 2, NULL, &out);
        assert(s == (f < 2 && expected == MESH_GUARANTEE ? MESH_OK : expected));
        if (s == MESH_OK) {
            for (size_t k = 0; k < n + m - 1; ++k) {
                int64_t sum = 0;
                for (size_t j = 0; j < n && j <= k; ++j)
                    if (k - j < m)
                        sum += a[j] * b[k - j];
                if (f < 2)
                    sum = (sum % primes[f] + primes[f]) % primes[f];
                const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = k}};
                const MeshRequest entry = {"vector.entry", &index, 1};
                const MeshValue *input[] = {out};
                MeshValue *v = NULL;
                int64_t got;
                assert(mesh_call(ctx, &entry, input, 1, NULL, &v) == MESH_OK);
                assert(mesh_value_get_i64(ctx, v, &got) == MESH_OK && got == sum);
                mesh_value_release(v);
            }
            mesh_value_release(out);
        } else
            assert(out == x);
        assert(mesh_context_usage(ctx).live_bytes == before);
    }
    mesh_value_release(y);
    mesh_value_release(x);
}

int main(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const int64_t a[] = {-200000000, 0, 3, -7, 200000000, 1, -13, 19, -27};
    const int64_t b[] = {2, -6, 11, -200000000, 3, -1, 0, 0, 7, 2, 1, 3, 0, 6, -5, 15, 2, 2, -3};
    check(ctx, a, 9, b, 8, NULL, MESH_OK);
    check(ctx, a, 9, b, 19, NULL, MESH_OK);
    const int64_t half = INT64_C(2013265921) * 1811939329 / 2;
    const int64_t wide[] = {half, half + 1}, negative = -1;
    check(ctx, wide, 1, &negative, 1, NULL, MESH_OK);
    check(ctx, wide + 1, 1, &negative, 1, NULL, MESH_GUARANTEE);
    const uint64_t wrong[] = {1, 0};
    check(ctx, wide, 2, &negative, 1, wrong, MESH_INVALID);
    check(ctx, a, 0, b, 1, NULL, MESH_INVALID);
    /* A zero factor gives a zero bound even for a multi-limb input. */
    const uint32_t limbs[] = {7, 0, 1};
    const MeshNumberInput big = {.numerator = {1, 3, limbs}};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Z, 1, NULL, &big};
    MeshValue *large = NULL, *zero = vector(ctx, 1, (int64_t[]){0}, NULL), *result = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &large) == MESH_OK);
    const MeshValue *args[] = {large, zero};
    const MeshRequest product = {.operation_id = "signal.convolve_integer"};
    assert(mesh_call_specialist(ctx, SIGNED, &product, args, 2, NULL, &result) == MESH_OK);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest get = {"vector.entry", &index, 1};
    MeshValue *v = NULL;
    args[0] = result;
    int64_t got;
    assert(mesh_call(ctx, &get, args, 1, NULL, &v) == MESH_OK);
    assert(mesh_value_get_i64(ctx, v, &got) == MESH_OK && got == 0);
    mesh_value_release(v);
    mesh_value_release(result);
    mesh_value_release(zero);
    mesh_value_release(large);
    /* Squaring a negative box produces a triangle, including the
     * last coefficient that would alias under a length-1024 transform. */
    MeshNumberInput box[1024];
    const uint32_t scale = 1000000;
    for (size_t i = 0; i < 1024; ++i)
        box[i] = (MeshNumberInput){.numerator = {-1, 1, &scale}};
    const MeshNumericVectorInput signal = {MESH_DOMAIN_Z, 1024, NULL, box};
    MeshValue *samples = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &signal, sizeof signal, &samples) == MESH_OK);
    args[0] = args[1] = samples;
    result = NULL;
    assert(mesh_call(ctx, &product, args, 2, NULL, &result) == MESH_OK);
    mesh_value_release(samples);
    MeshBlob triangle = {0};
    assert(mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &triangle) == MESH_OK);
    assert(triangle.size == 2047 * sizeof(int64_t));
    const int64_t *entries = triangle.data;
    for (size_t i = 0; i < 2047; ++i)
        assert(entries[i] == (int64_t)(i < 1024 ? i + 1 : 2047 - i) * scale * scale);
    mesh_blob_release(ctx, &triangle);
    mesh_value_release(result);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " FIRST " inputs=3,3 domain=3 case=schoolbook checks=45");
    puts("registration_oracle " SECOND " inputs=3,3 domain=3 case=schoolbook checks=45");
    puts("registration_oracle " SIGNED " inputs=3,3 domain=3 case=signed-lift checks=44");
    puts("registration_oracle " SIGNED " inputs=3,3 domain=3 case=box-triangle checks=2047");
    return 0;
}
