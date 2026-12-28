#include <mesh/formats/tensor.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define COMPRESS "S81.rounding.compress.v1"
#define TRAIN "S81.rounding.train.v1"
#define LOSS "S81.rounding.error.v1"

static MeshValue *input(MeshContext *ctx, size_t n, const uint32_t *x)
{
    const uint64_t ids[] = {3, 5, 8}, dims[] = {2, 2, 2}, ranks[] = {1, 2, n == 2 ? 1 : 2, 1};
    MeshNumberInput cells[16] = {0};
    size_t count = n == 2 ? 8 : 16;
    for (size_t i = 0; i < count; ++i)
        if (x[i])
            cells[i].numerator = (MeshIntegerInput){1, 1, x + i};
    const MeshTtInput tt = {MESH_DOMAIN_Q, ids, dims, ranks, n, cells, count};
    MeshValue *a = NULL;
    assert(mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &a) == MESH_OK);
    return a;
}

static MeshValue *compress(MeshContext *ctx, MeshValue *a, uint64_t rank, int limit, MeshApiStatus expected)
{
    uint32_t abs_limit = (uint32_t)(limit < 0 ? -limit : limit);
    MeshNumberInput number = {0};
    if (limit)
        number.numerator = (MeshIntegerInput){limit < 0 ? -1 : 1, 1, &abs_limit};
    MeshValue *tol = NULL, *result = a;
    assert(mesh_value_import(ctx, "scalar.rational@1", &number, sizeof number, &tol) == MESH_OK);
    const MeshAttr attr = {"rank", MESH_ATTR_U64, {.u64 = rank}};
    const MeshRequest req = {"rounding.compress", &attr, 1};
    const MeshValue *args[] = {a, tol};
    size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, COMPRESS, &req, args, 2, NULL, &result) == expected);
    if (expected != MESH_OK)
        assert(result == a && mesh_context_usage(ctx).live_bytes == live);
    mesh_value_release(tol);
    return result;
}

static MeshValue *extract(MeshContext *ctx, MeshValue *p, bool train)
{
    const MeshRequest req = {.operation_id = train ? "rounding.train" : "rounding.error"};
    const MeshValue *args[] = {p};
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, train ? TRAIN : LOSS, &req, args, 1, NULL, &result) == MESH_OK);
    return result;
}

static void expect(MeshContext *ctx, MeshValue *value, const char *text)
{
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(!strcmp(blob.data, text));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(value);
}

static void entries(MeshContext *ctx, MeshValue *tt, size_t n, const char *const *expected)
{
    MeshValueInfo info;
    assert(mesh_value_describe(tt, &info) == MESH_OK && info.rank_upper == 1);
    for (size_t i = 0; i < ((size_t)1 << n); ++i) {
        uint64_t index[3];
        for (size_t k = 0; k < n; ++k)
            index[k] = (i >> (n - k - 1)) & 1;
        const MeshAttr indices = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {index, n}}};
        const MeshRequest eval = {"function.evaluate", &indices, 1};
        const MeshValue *args[] = {tt};
        MeshValue *entry = NULL;
        assert(mesh_call(ctx, &eval, args, 1, NULL, &entry) == MESH_OK);
        expect(ctx, entry, expected[i]);
    }
    mesh_value_release(tt);
}

/* A redundant width-eight bond between scalar modes. Retaining needs
 * no sweeps. Compressing reserves rotations of full right-vector blocks. */
static void redundant_bond(void)
{
    const uint64_t ids[] = {1, 2}, dims[] = {1, 1}, ranks[] = {1, 8, 1};
    const uint32_t one = 1;
    MeshNumberInput cells[16] = {0};
    for (size_t i = 0; i < 16; ++i)
        cells[i].numerator = (MeshIntegerInput){1, 1, &one};
    const MeshTtInput tt = {MESH_DOMAIN_Q, ids, dims, ranks, 2, cells, 16};
    for (size_t pass = 0; pass < 2; ++pass) {
        MeshContext *ctx = NULL;
        MeshConfig cfg = mesh_config_default();
        cfg.budget.work_units = pass ? SIZE_MAX : 1000000;
        assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
        MeshValue *a = NULL;
        assert(mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &a) == MESH_OK);
        if (!pass)
            compress(ctx, a, 1, 0, MESH_BUDGET);
        size_t before = mesh_context_usage(ctx).charged_work;
        MeshValue *p = compress(ctx, a, pass ? 1 : 9, 0, MESH_OK);
        if (pass)
            assert(mesh_context_usage(ctx).charged_work - before >= 4096 * (16 * 8 + 2 * 8 * 8 * 8));
        mesh_value_release(a);
        expect(ctx, extract(ctx, p, false), "0");
        mesh_value_release(p);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

/* Different physical dimensions and a rectangular internal core.
 * Two paths carry 1 and 6, so the rank-one proposal drops exactly 1. */
static void unequal_modes(MeshContext *ctx)
{
    const uint64_t axes[] = {7, 13, 21}, dims[] = {2, 3, 2}, ranks[] = {1, 2, 3, 1};
    const uint32_t one = 1, six = 6;
    MeshNumberInput cells[28] = {0};
    const size_t positions[] = {0, 3, 4, 4 + 9 + 6 + 2, 22};
    for (size_t i = 0; i < sizeof positions / sizeof positions[0]; ++i)
        cells[positions[i]].numerator = (MeshIntegerInput){1, 1, &one};
    cells[27].numerator = (MeshIntegerInput){1, 1, &six};
    const MeshTtInput tt = {MESH_DOMAIN_Q, axes, dims, ranks, 3, cells, 28};
    MeshValue *a = NULL;
    assert(mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &a) == MESH_OK);
    MeshValue *p = compress(ctx, a, 1, 1, MESH_OK);
    expect(ctx, extract(ctx, p, false), "1");
    MeshValue *b = extract(ctx, p, true);
    for (size_t i = 0; i < 12; ++i) {
        const uint64_t index[] = {i / 6, (i / 2) % 3, i % 2};
        const MeshAttr indices = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {index, 3}}};
        const MeshRequest eval = {"function.evaluate", &indices, 1};
        const MeshValue *args[] = {b};
        MeshValue *entry = NULL;
        assert(mesh_call(ctx, &eval, args, 1, NULL, &entry) == MESH_OK);
        expect(ctx, entry, i == 11 ? "6" : "0");
    }
    mesh_value_release(b);
    mesh_value_release(p);
    mesh_value_release(a);
}

int main(void)
{
    redundant_bond();
    MeshContext *ctx = NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    unequal_modes(ctx);
    /* The right core reverses the order of the two component norms. */
    const uint32_t diagonal[] = {2,0,0,1, 1,0,0,0,0,0,0,1, 1,0,0,7};
    MeshValue *a = input(ctx, 3, diagonal);
    compress(ctx, a, 0, 4, MESH_INVALID);
    compress(ctx, a, 1, -1, MESH_INVALID);
    compress(ctx, a, 1, 3, MESH_GUARANTEE);
    MeshValue *p = compress(ctx, a, 2, 0, MESH_OK);
    expect(ctx, extract(ctx, p, false), "0");
    mesh_value_release(p);
    p = compress(ctx, a, 1, 4, MESH_OK);
    mesh_value_release(a);
    expect(ctx, extract(ctx, p, false), "4");
    MeshValue *tt = extract(ctx, p, true);
    mesh_value_release(p);
    const char *points[] = {"0", "0", "0", "0", "0", "0", "0", "7"};
    entries(ctx, tt, 3, points);

    /* Singular values 4 and 2. Each output entry is 4*(3037000500/2^32)^2.
     * The exact loss 2*(3-entry)^2 + 2*(1-entry)^2 strictly exceeds 4. */
    const uint32_t mixed[] = {3,1,1,3, 1,0,0,1};
    a = input(ctx, 2, mixed);
    compress(ctx, a, 1, 4, MESH_GUARANTEE);
    p = compress(ctx, a, 1, 5, MESH_OK);
    mesh_value_release(a);
    expect(ctx, extract(ctx, p, false),
           "83076749736557242056570608222748305/20769187434139310514121985316880384");
    const char *x = "576460752312515625/288230376151711744";
    const char *values[] = {x, x, x, x};
    entries(ctx, extract(ctx, p, true), 2, values);
    mesh_value_release(p);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " COMPRESS " inputs=4,4 domain=4 case=rank-and-error-policy checks=10");
    puts("registration_oracle " TRAIN " inputs=4 domain=4 case=rounded-samples checks=24");
    puts("registration_oracle " LOSS " inputs=4 domain=4 case=exact-squared-error checks=6");
    return 0;
}
