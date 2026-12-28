#include "dense_poly_cases.h"

#define SOLVE "S90.proximal.solve.v1"
#define OP "proximal.solve"

static void reject(MeshContext *ctx, MeshValue *v, const int *rows, size_t n, MeshApiStatus status)
{
    MeshValue *pieces = coordinates(ctx, n, rows, NULL);
    invoke(ctx, SOLVE, OP, v, pieces, NULL, status);
    mesh_value_release(pieces);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    /* Absolute value, two different active bounds, a singleton,
     * a curved interior and a kink at 2 with slopes 2 and 6. */
    const int data[] = {-4,2, 8,1, -3,2, 3,1, 1,2, 5,1};
    const int rows[] = {
        1,1,0,0,0,0,-1,0, 0,0,0,1,0,0,1,0,
        1,1,0,0,2,0,0,0,
        1,0,1,1,0,0,0,0,
        1,0,7,0,7,0,0,0,
        1,1,0,1,0,1,0,0,
        1,1,0,0,2,1,0,0, 0,0,2,1,0,2,2,-6
    };
    const char *expected[] = {"-7/2","-1", "2","6", "1","-8", "7","-4", "2/3","2/3", "2","3"};
    MeshValue *v = coordinates(ctx, 12, data, NULL);
    MeshValue *pieces = coordinates(ctx, 64, rows, NULL);
    MeshValue *result = invoke(ctx, SOLVE, OP, v, pieces, NULL, MESH_OK);
    for (size_t i = 0; i < 12; ++i)
        expect_scalar(ctx, entry(ctx, result, i), expected[i]);
    mesh_value_release(result);
    mesh_value_release(pieces);
    mesh_value_release(v);

    /* Independent soft-threshold oracle covering both threshold equalities. */
    pieces = coordinates(ctx, 16, rows, NULL);
    for (int k = -4; k <= 4; ++k) {
        const int z = k > 0 ? k - 1 : k < 0 ? k + 1 : 0;
        v = coordinates(ctx, 2, (int[]){k,1}, NULL);
        result = invoke(ctx, NULL, OP, v, pieces, NULL, MESH_OK);
        char buf[16];
        snprintf(buf, sizeof buf, "%d", z);
        expect_scalar(ctx, entry(ctx, result, 0), buf);
        snprintf(buf, sizeof buf, "%d", k - z);
        expect_scalar(ctx, entry(ctx, result, 1), buf);
        mesh_value_release(result);
        mesh_value_release(v);
    }

    const uint32_t one = 1, three = 3;
    const MeshNumberInput pair[] = {
        {.numerator = {1,1,&three}},
        {.numerator = {1,1,&one}, .denominator = {1,1,&three}}
    };
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 2, NULL, pair};
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &v) == MESH_OK);
    result = invoke(ctx, SOLVE, OP, v, pieces, NULL, MESH_OK);
    expect_scalar(ctx, entry(ctx, result, 0), "0");
    expect_scalar(ctx, entry(ctx, result, 1), "1");
    mesh_value_release(result);
    mesh_value_release(v);

    for (int rho = -1; rho <= 0; ++rho) {
        v = coordinates(ctx, 2, (int[]){2,rho}, NULL);
        invoke(ctx, SOLVE, OP, v, pieces, NULL, MESH_INVALID);
        mesh_value_release(v);
    }
    v = coordinates(ctx, 2, data, (uint64_t[]){1,0});
    invoke(ctx, SOLVE, OP, v, pieces, NULL, MESH_INVALID);
    mesh_value_release(v);
    mesh_value_release(pieces);

    /* Even when the first piece contains a root, validate the suffix. */
    v = coordinates(ctx, 2, data, NULL);
    int malformed[16];
    const size_t index[] = {0,1,2,3,8,9,10,10,13,14,15};
    const int replacement[] = {0,2,2,1,1,1,1,-1,-1,-2,1};
    for (size_t i = 0; i < sizeof index / sizeof *index; ++i) {
        memcpy(malformed, rows, sizeof malformed);
        malformed[index[i]] = replacement[i];
        reject(ctx, v, malformed, 16, i < 8 ? MESH_INVALID : MESH_GUARANTEE);
    }
    reject(ctx, v, rows, 15, MESH_INVALID);
    reject(ctx, v, (int[]){1,0,3,0,2,0,0,0}, 8, MESH_INVALID);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " SOLVE " inputs=4,4 domain=4 case=soft-threshold-and-subgradient checks=32");
    return 0;
}
