#include <mesh/formats/vector.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

static MeshValue *vector(MeshContext *ctx, size_t n, const int *values)
{
    uint32_t limbs[8];
    MeshNumberInput entries[8] = {0};
    assert(n <= 8);
    for (size_t i = 0; i < n; ++i) {
        int x = values[i];
        limbs[i] = (uint32_t)(x < 0 ? -x : x);
        if (x)
            entries[i].numerator = (MeshIntegerInput){x < 0 ? -1 : 1, 1, limbs + i};
    }
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, n, NULL, entries};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &v) == MESH_OK);
    return v;
}

static MeshValue *call(MeshContext *ctx, const char *pin, const char *op, MeshValue *a,
                       MeshValue *b, const MeshAttr *attr, MeshApiStatus expected)
{
    MeshValue *result = a;
    const MeshValue *args[] = {a, b};
    size_t live = mesh_context_usage(ctx).live_bytes;
    const MeshRequest req = {op, attr, attr != NULL};
    assert(mesh_call_specialist(ctx, pin, &req, args, b ? 2 : 1, NULL, &result) == expected);
    if (expected == MESH_OK)
        return result;
    assert(result == a && mesh_context_usage(ctx).live_bytes == live);
    return NULL;
}

#define HM(OP, A, B, ATTR, STATUS) \
    call(ctx, "S82.hmatrix." #OP ".v1", "hmatrix." #OP, A, B, ATTR, STATUS)

static MeshValue *entry(MeshContext *ctx, MeshValue *v, size_t i)
{
    MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
    return call(ctx, "mesh.vector.entry.v1", "vector.entry", v, NULL, &index, MESH_OK);
}

static void check(MeshContext *ctx, MeshValue *a, MeshValue *x, size_t n, const int *expected)
{
    MeshValue *y = HM(matvec, a, x, NULL, MESH_OK);
    for (size_t i = 0; i < n; ++i) {
        MeshValue *cell = entry(ctx, y, i);
        int64_t value;
        assert(mesh_value_get_i64(ctx, cell, &value) == MESH_OK && value == expected[i]);
        mesh_value_release(cell);
    }
    mesh_value_release(y);
}

static void rational(MeshContext *ctx)
{
    const uint32_t wide[] = {0, 0, 1}, three = 3;
    const MeshNumberInput q = {.numerator = {1, 3, wide}, .denominator = {1, 1, &three}};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 1, NULL, &q};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &v) == MESH_OK);
    MeshAttr rank = {"rank", MESH_ATTR_U64, {.u64 = 1}};
    MeshValue *a = HM(factor, v, v, &rank, MESH_OK);
    mesh_value_release(v);
    MeshValue *one = vector(ctx, 1, (int[]){1});
    MeshValue *y = HM(matvec, a, one, NULL, MESH_OK);
    MeshValue *cell = entry(ctx, y, 0);
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, cell, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, "340282366920938463463374607431768211456/9"));
    mesh_blob_release(ctx, &text);
    mesh_value_release(cell);
    mesh_value_release(y);
    mesh_value_release(one);
    mesh_value_release(a);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    rational(ctx);
    MeshAttr cols = {"cols", MESH_ATTR_U64, {.u64 = 1}};
    MeshAttr rank = {"rank", MESH_ATTR_U64, {.u64 = 1}};
    MeshValue *v = vector(ctx, 2, (int[]){1, 3});
    MeshValue *u = vector(ctx, 2, (int[]){2, -1});
    MeshValue *w = vector(ctx, 3, (int[]){2, 0, 1});
    MeshValue *x = vector(ctx, 3, (int[]){1, 2, -1});
    MeshValue *left = HM(dense, v, NULL, &cols, MESH_OK);
    MeshValue *right = HM(factor, u, v, &rank, MESH_OK);
    cols.as.u64 = 3;
    MeshValue *bottom = HM(dense, w, NULL, &cols, MESH_OK);
    HM(dense, v, NULL, &cols, MESH_INVALID);
    HM(dense, v, NULL, NULL, MESH_INVALID);
    HM(hstack, bottom, left, NULL, MESH_INVALID);
    HM(vstack, left, right, NULL, MESH_INVALID);
    HM(add, left, right, NULL, MESH_INVALID);
    HM(multiply, left, right, NULL, MESH_INVALID);
    HM(matvec, right, x, NULL, MESH_INVALID);
    HM(matvec, right, v, &cols, MESH_INVALID);
    rank.as.u64 = 0;
    HM(factor, u, v, &rank, MESH_INVALID);
    rank.as.u64 = 2;
    HM(factor, u, w, &rank, MESH_INVALID);
    mesh_value_release(v);
    mesh_value_release(u);
    mesh_value_release(w);
    /* M = [[1,2,6],[3,-1,-3],[2,0,1]]. Release every child immediately. */
    MeshValue *top = HM(hstack, left, right, NULL, MESH_OK);
    mesh_value_release(left);
    mesh_value_release(right);
    check(ctx, top, x, 2, (int[]){-1, 4});
    MeshValue *m = HM(vstack, top, bottom, NULL, MESH_OK);
    mesh_value_release(top);
    mesh_value_release(bottom);
    check(ctx, m, x, 3, (int[]){-1, 4, 1});
    MeshValue *sum = HM(add, m, m, NULL, MESH_OK);
    check(ctx, sum, x, 3, (int[]){-2, 8, 2});
    MeshValue *square = HM(multiply, m, m, NULL, MESH_OK);
    check(ctx, square, x, 3, (int[]){13, -10, -1});
    /* Stack operators that already have private intermediate vectors.
     * Shared or incorrectly rebased scratch would cross-contaminate them. */
    MeshValue *wide = HM(hstack, square, square, NULL, MESH_OK);
    MeshValue *split = vector(ctx, 6, (int[]){1, 2, -1, 2, 4, -2});
    check(ctx, wide, split, 3, (int[]){39, -30, -3});
    mesh_value_release(split);
    mesh_value_release(wide);
    MeshValue *tall = HM(vstack, square, square, NULL, MESH_OK);
    check(ctx, tall, x, 6, (int[]){13, -10, -1, 13, -10, -1});
    mesh_value_release(tall);
    MeshValue *cube = HM(multiply, square, sum, NULL, MESH_OK);
    mesh_value_release(square);
    mesh_value_release(sum);
    check(ctx, cube, x, 3, (int[]){-26, 104, 50});
    mesh_value_release(cube);
    u = vector(ctx, 4, (int[]){1, 2, 3, -1});
    v = vector(ctx, 6, (int[]){1, 0, 0, 1, 2, 3});
    MeshValue *rect = HM(factor, u, v, &rank, MESH_OK);
    check(ctx, rect, x, 2, (int[]){-3, -2});
    MeshValue *product = HM(multiply, rect, m, NULL, MESH_OK);
    check(ctx, product, x, 2, (int[]){15, -4});
    mesh_value_release(product);
    mesh_value_release(m);
    mesh_value_release(rect);
    mesh_value_release(u);
    mesh_value_release(v);
    mesh_value_release(x);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S82.hmatrix.dense.v1 inputs=4 domain=4 case=rectangular-edges checks=2");
    puts("registration_oracle S82.hmatrix.factor.v1 inputs=4,4 domain=4 case=rank-two-and-wide checks=3");
    puts("registration_oracle S82.hmatrix.hstack.v1 inputs=4,4 domain=4 case=mixed-columns checks=5");
    puts("registration_oracle S82.hmatrix.vstack.v1 inputs=4,4 domain=4 case=mixed-rows checks=9");
    puts("registration_oracle S82.hmatrix.add.v1 inputs=4,4 domain=4 case=double-blocks checks=3");
    puts("registration_oracle S82.hmatrix.multiply.v1 inputs=4,4 domain=4 case=ordered-products checks=8");
    puts("registration_oracle S82.hmatrix.matvec.v1 inputs=4,4 domain=4 case=block-images checks=19");
    return 0;
}
