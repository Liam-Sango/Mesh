#include "dense_poly_cases.h"

#define PIN "S88.quadratic.optimality.v1"
#define OP "quadratic.optimality"

static void check(MeshContext *ctx, size_t n, size_t m, const int *p, const int *w, const char *expected)
{
    MeshValue *problem = coordinates(ctx, (n + 1) * (n + m), p, NULL);
    MeshValue *witness = coordinates(ctx, n + m, w, NULL);
    const MeshAttr variables = {"variables", MESH_ATTR_U64, {.u64 = n}};
    for (unsigned path = 0; path < 2; ++path) {
        MeshValue *v = invoke(ctx, path ? NULL : PIN, OP, problem, witness, &variables,
                              expected ? MESH_OK : MESH_GUARANTEE);
        if (expected)
            expect_scalar(ctx, v, expected);
    }
    mesh_value_release(problem);
    mesh_value_release(witness);
}

int main(void)
{
    MeshContext *ctx = NULL;
    MeshConfig cfg = mesh_config_default();
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);

    /* H = vv' with v=(1,2). At (1,1), x+y <= 2 is active and
     * x-y <= 1 is slack. The objective is 9/2 - 13. */
    const int problem[] = {1,2,2,4, -5,-8, 1,1,2, 1,-1,1};
    check(ctx, 2, 2, problem, (int[]){1,1,2,0}, "-17/2");
    check(ctx, 2, 2, problem, (int[]){1,1,1,0}, NULL); /* stationarity */
    check(ctx, 1, 1, (int[]){2,-4,1,1}, (int[]){2,0}, NULL); /* primal */
    check(ctx, 1, 1, (int[]){2,0,1,1}, (int[]){1,-2}, NULL); /* sign */
    check(ctx, 1, 1, (int[]){2,-4,1,2}, (int[]){1,2}, NULL); /* slackness */

    /* All stationary at the origin. Only the first is PSD. */
    const int zero[3] = {0};
    check(ctx, 3, 0, (int[]){0,0,0, 0,2,1, 0,1,2, 0,0,0}, zero, "0");
    check(ctx, 2, 0, (int[]){1,2,2,1, 0,0}, zero, NULL);
    check(ctx, 2, 0, (int[]){0,1,1,2, 0,0}, zero, NULL);
    check(ctx, 2, 0, (int[]){2,0,1,2, 0,0}, zero, NULL);
    check(ctx, 3, 0, (int[]){1,1,1, 1,1,0, 1,0,2, 0,0,0}, zero, NULL);

    const MeshAttr variables = {"variables", MESH_ATTR_U64, {.u64 = 1}};
    MeshValue *p = coordinates(ctx, 2, (int[]){2,-1}, NULL);
    const uint32_t one = 1, two = 2;
    const MeshNumberInput half = {.numerator = {1,1,&one}, .denominator = {1,1,&two}};
    const MeshNumericVectorInput vec = {MESH_DOMAIN_Q, 1, NULL, &half};
    MeshValue *w = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &vec, sizeof vec, &w) == MESH_OK);
    expect_scalar(ctx, entry(ctx, w, 0), "1/2");
    expect_scalar(ctx, invoke(ctx, PIN, OP, p, w, &variables, MESH_OK), "-1/4");
    invoke(ctx, PIN, OP, p, w, NULL, MESH_INVALID);
    invoke(ctx, PIN, OP, p, p, &variables, MESH_INVALID);
    mesh_value_release(w);
    w = coordinates(ctx, 1, zero, (uint64_t[]){1});
    invoke(ctx, PIN, OP, p, w, &variables, MESH_INVALID);
    mesh_value_release(w);
    mesh_value_release(p);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " PIN " inputs=4,4 domain=4 case=exact-kkt checks=21");
    return 0;
}
