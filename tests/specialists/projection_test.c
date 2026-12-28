#include "dense_poly_cases.h"

#define RESIDUAL "S83.projection.residual.v1"
#define APPLY "S83.projection.apply.v1"

int main(void)
{
    MeshContext *ctx = NULL;
    MeshConfig cfg = mesh_config_default();
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const MeshAttr rows = {"rows", MESH_ATTR_U64, {.u64 = 3}};
    const int a[] = {3,4,1,-2,5,6};
    MeshValue *matrix = coordinates(ctx, 6, a, NULL);
    MeshValue *basis = coordinates(ctx, 6, (int[]){0,1,0,0,1,0}, NULL);
    MeshValue *p = invoke(ctx, APPLY, "projection.apply", basis, matrix, &rows, MESH_OK);
    int error = 0;
    for (size_t i = 0; i < 6; ++i) {
        MeshValue *x = entry(ctx, p, i);
        int64_t val;
        assert(mesh_value_get_i64(ctx, x, &val) == MESH_OK);
        assert(val == (i / 2 == 1 ? 0 : a[i]));
        error += (int)((a[i] - val) * (a[i] - val));
        mesh_value_release(x);
    }
    assert(error == 5);
    expect_scalar(ctx, invoke(ctx, RESIDUAL, "projection.residual", basis, matrix, &rows, MESH_OK), "5");
    expect_scalar(ctx, invoke(ctx, RESIDUAL, "projection.residual", basis, p, &rows, MESH_OK), "0");
    mesh_value_release(p);
    mesh_value_release(basis);

    /* A rational rotation with nontrivial off-diagonal projector entries. */
    const uint32_t three = 3, four = 4, five = 5;
    const MeshNumberInput entries[] = {
        {.numerator = {1,1,&three}, .denominator = {1,1,&five}},
        {.numerator = {1,1,&four}, .denominator = {1,1,&five}},
        {.numerator = {0}}
    };
    const MeshNumericVectorInput q = {MESH_DOMAIN_Q, 3, NULL, entries};
    assert(mesh_value_import(ctx, "vector.number@1", &q, sizeof q, &basis) == MESH_OK);
    p = invoke(ctx, APPLY, "projection.apply", basis, matrix, &rows, MESH_OK);
    const char *expected[] = {"39/25","12/25","52/25","16/25","0","0"};
    for (size_t i = 0; i < 6; ++i)
        expect_scalar(ctx, entry(ctx, p, i), expected[i]);
    expect_scalar(ctx, invoke(ctx, RESIDUAL, "projection.residual", basis, matrix, &rows, MESH_OK), "418/5");
    mesh_value_release(p);
    mesh_value_release(basis);
    /* A small loss beside a unit component must survive subtraction. */
    const uint32_t one = 1, scale = 100000;
    const MeshNumberInput small[] = {
        {.numerator = {1,1,&one}},
        {.numerator = {1,1,&one}, .denominator = {1,1,&scale}},
        {.numerator = {0}}
    };
    const MeshNumericVectorInput narrow = {MESH_DOMAIN_Q, 3, NULL, small};
    MeshValue *signal = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &narrow, sizeof narrow, &signal) == MESH_OK);
    basis = coordinates(ctx, 3, (int[]){1,0,0}, NULL);
    expect_scalar(ctx, invoke(ctx, RESIDUAL, "projection.residual", basis, signal, &rows, MESH_OK),
                  "1/10000000000");
    mesh_value_release(signal);
    mesh_value_release(basis);
    basis = coordinates(ctx, 3, (int[]){1,0,0}, (uint64_t[]){0,2,1});
    invoke(ctx, RESIDUAL, "projection.residual", basis, matrix, &rows, MESH_INVALID);
    mesh_value_release(basis);
    basis = coordinates(ctx, 6, (int[]){1,1,0,0,0,0}, NULL);
    invoke(ctx, RESIDUAL, "projection.residual", basis, matrix, &rows, MESH_GUARANTEE);
    invoke(ctx, APPLY, "projection.apply", basis, matrix, &rows, MESH_GUARANTEE);
    invoke(ctx, APPLY, "projection.apply", basis, matrix, NULL, MESH_INVALID);
    mesh_value_release(basis);
    mesh_value_release(matrix);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " RESIDUAL " inputs=4,4 domain=4 case=direct-squared-distance checks=4");
    puts("registration_oracle " APPLY " inputs=4,4 domain=4 case=rational-projector checks=12");
    return 0;
}
