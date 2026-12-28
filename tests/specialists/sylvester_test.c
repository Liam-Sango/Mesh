/* Exercise both nonsymmetric transforms, including the right inverse. */
#include "dense_poly_cases.h"

static MeshValue *prepare(MeshContext *ctx, size_t n, const int *data, MeshApiStatus expected)
{
    MeshValue *v = coordinates(ctx, 3 * n * n + n, data, NULL);
    const MeshAttr size = {"size", MESH_ATTR_U64, {.u64 = n}};
    MeshValue *result = invoke(ctx, "S73.sylvester.prepare.v1", "sylvester.prepare", v, NULL,
                               &size, expected);
    mesh_value_release(v);
    return result;
}

static MeshValue *solve(MeshContext *ctx, MeshValue *a, MeshValue *b, size_t n, const int *rhs,
                        MeshApiStatus expected)
{
    MeshValue *c = coordinates(ctx, n, rhs, NULL), *result = c;
    const MeshValue *args[] = {a, b, c};
    const MeshRequest request = {.operation_id = "sylvester.solve"};
    const size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, "S73.sylvester.solve.v1", &request, args, 3, NULL, &result) == expected);
    if (expected != MESH_OK)
        assert(c == result && mesh_context_usage(ctx).live_bytes == live);
    mesh_value_release(c);
    return expected == MESH_OK ? result : NULL;
}

int main(void)
{
    MeshContext *ctx = NULL;
    MeshConfig cfg = mesh_config_default();
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    int left[] = {1,1,0,2, 1,1,0,1, 1,-1,0,1, 1,2};
    const int right[] = {3,0,-1,4, 1,0,1,1, 1,0,-1,1, 3,4};
    MeshValue *a = prepare(ctx, 2, left, MESH_OK), *b = prepare(ctx, 2, right, MESH_OK);
    for (int t = -3; t <= 3; ++t) {
        int target[] = {t, 2, -1, t+1}, rhs[4] = {0};
        for (size_t i = 0; i < 2; ++i)
            for (size_t j = 0; j < 2; ++j)
                for (size_t k = 0; k < 2; ++k)
                    rhs[2*i+j] += left[2*i+k]*target[2*k+j] + target[2*i+k]*right[2*k+j];
        MeshValue *x = solve(ctx, a, b, 4, rhs, MESH_OK);
        for (size_t i = 0; i < 4; ++i) {
            char text[24];
            snprintf(text, sizeof text, "%d", target[i]);
            expect_scalar(ctx, entry(ctx, x, i), text);
        }
        mesh_value_release(x);
    }
    MeshValue *scalar = prepare(ctx, 1, (int[]){1,1,1,1}, MESH_OK);
    MeshValue *x = solve(ctx, a, scalar, 2, (int[]){1,1}, MESH_OK);
    expect_scalar(ctx, entry(ctx, x, 0), "1/3");
    expect_scalar(ctx, entry(ctx, x, 1), "1/3");
    mesh_value_release(x);
    solve(ctx, a, b, 2, left, MESH_INVALID);
    MeshValue *singular = prepare(ctx, 1, (int[]){-2,1,1,-2}, MESH_OK);
    solve(ctx, a, singular, 2, (int[]){0,0}, MESH_GUARANTEE);
    const uint64_t ids[] = {1,0};
    MeshValue *wrong = coordinates(ctx, 2, left, ids);
    const MeshValue *args[] = {a, scalar, wrong};
    const MeshRequest req = {.operation_id = "sylvester.solve"};
    MeshValue *marker = wrong;
    assert(mesh_call(ctx, &req, args, 3, NULL, &marker) == MESH_INVALID && marker == wrong);
    mesh_value_release(wrong);
    left[0] = 0;
    prepare(ctx, 2, left, MESH_GUARANTEE);
    left[0] = 1;
    left[9] = 1;
    prepare(ctx, 2, left, MESH_GUARANTEE);
    mesh_value_release(singular);
    mesh_value_release(scalar);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S73.sylvester.prepare.v1 inputs=4 domain=4 case=two-eigenbases checks=2");
    puts("registration_oracle S73.sylvester.solve.v1 inputs=4,4,4 domain=4 case=forward-substitution checks=30");
    return 0;
}
