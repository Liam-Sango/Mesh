#include "dense_poly_cases.h"

static const MeshAttr quadratic = {"degree", MESH_ATTR_U64, {.u64 = 2}};

static MeshValue *solve(MeshContext *ctx, MeshValue *system, MeshValue *z, MeshValue *pair,
                        const MeshAttr *degree, bool pinned, MeshApiStatus expected)
{
    const MeshRequest req = {"implicit.directional", degree, degree ? 1 : 0};
    const MeshValue *inputs[] = {system, z, pair};
    MeshValue *result = system;
    const MeshApiStatus status = pinned
        ? mesh_call_specialist(ctx, "S87.implicit.directional.v1", &req, inputs, 3, NULL, &result)
        : mesh_call(ctx, &req, inputs, 3, NULL, &result);
    if (status != expected)
        fprintf(stderr, "implicit.directional returned %d expected %d (%s)\n", status, expected,
                mesh_context_diagnostic(ctx).message);
    assert(status == expected);
    if (status != MESH_OK) {
        assert(result == system);
        return NULL;
    }
    return result;
}

static void branches(MeshContext *ctx)
{
    /* S97 checks z^2 - 4 on [1,3] with inverse slope 1/4 at the center. */
    const uint32_t one = 1, three = 3, four = 4;
    const MeshNumberInput box[] = {
        {.numerator = {1, 1, &one}}, {.numerator = {1, 1, &three}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &four}}
    };
    const MeshNumericVectorInput spec = {MESH_DOMAIN_Q, 3, NULL, box};
    MeshValue *certificate = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &spec, sizeof spec, &certificate) == MESH_OK);
    MeshValue *fixed = coordinates(ctx, 6, (int[]){0, 1, 2, 0, -4, 0}, NULL);
    MeshValue *z = invoke(ctx, NULL, "contraction.point", fixed, certificate, &quadratic, MESH_OK);
    expect_scalar(ctx, entry(ctx, z, 0), "2");
    MeshValue *system = coordinates(ctx, 8, (int[]){0, 1, 2, 0, 0, -1, 0, 1}, NULL);
    MeshValue *pair = coordinates(ctx, 2, (int[]){4, 3}, NULL);
    MeshValue *x = solve(ctx, system, z, pair, &quadratic, false, MESH_OK);
    expect_scalar(ctx, entry(ctx, x, 0), "3/4");
    mesh_value_release(x);
    mesh_value_release(z);
    z = coordinates(ctx, 1, (int[]){-2}, NULL);
    x = solve(ctx, system, z, pair, &quadratic, true, MESH_OK);
    expect_scalar(ctx, entry(ctx, x, 0), "-3/4");
    mesh_value_release(x);
    mesh_value_release(z);
    z = coordinates(ctx, 1, (int[]){0}, NULL);
    solve(ctx, system, z, pair, &quadratic, false, MESH_GUARANTEE);
    mesh_value_release(pair);
    pair = coordinates(ctx, 2, (int[]){0, 0}, NULL);
    solve(ctx, system, z, pair, &quadratic, true, MESH_GUARANTEE);
    mesh_value_release(pair);
    mesh_value_release(z);
    mesh_value_release(system);
    mesh_value_release(fixed);
    mesh_value_release(certificate);
}

static void coupled(MeshContext *ctx)
{
    /* y^2 = a and xy = ab give y = sqrt(a), x = b sqrt(a) locally.
     * The first pivot must swap rows. */
    const int rows[] = {
        0, 1, 0, 2, 0, 0,   0, -1, 0, 0, 1, 0,
        1, 1, 1, 1, 0, 0,   1, -1, 0, 0, 1, 1
    };
    MeshValue *system = coordinates(ctx, 24, rows, NULL);
    MeshValue *z = coordinates(ctx, 2, (int[]){6, 2}, NULL);
    MeshValue *pair = coordinates(ctx, 4, (int[]){4, 3, 2, -1}, NULL);
    MeshValue *x = solve(ctx, system, z, pair, &quadratic, true, MESH_OK);
    expect_scalar(ctx, entry(ctx, x, 0), "-1/2");
    expect_scalar(ctx, entry(ctx, x, 1), "1/2");
    mesh_value_release(x);
    mesh_value_release(pair);
    mesh_value_release(z);
    mesh_value_release(system);
}

/* At z = theta = 0 the linear term alone determines the slope.
 * Repeated rows add. A zero base raised to power one has slope one. */
static void zero_base(MeshContext *ctx)
{
    const int rows[] = {0, 1, 2, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, -1, 0, 1};
    MeshValue *system = coordinates(ctx, 16, rows, NULL);
    MeshValue *z = coordinates(ctx, 1, (int[]){0}, NULL);
    const uint32_t one = 1, three = 3;
    MeshNumberInput params[2] = {0};
    params[1].numerator = (MeshIntegerInput){1, 1, &one};
    params[1].denominator = (MeshIntegerInput){1, 1, &three};
    const MeshNumericVectorInput spec = {MESH_DOMAIN_Q, 2, NULL, params};
    MeshValue *pair = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &spec, sizeof spec, &pair) == MESH_OK);
    MeshValue *x = solve(ctx, system, z, pair, &quadratic, false, MESH_OK);
    expect_scalar(ctx, entry(ctx, x, 0), "1/6");
    mesh_value_release(x);
    mesh_value_release(pair);
    mesh_value_release(z);
    mesh_value_release(system);
}

static void malformed(MeshContext *ctx)
{
    MeshValue *z = coordinates(ctx, 1, (int[]){1}, NULL);
    MeshValue *pair = coordinates(ctx, 2, (int[]){1, 1}, NULL);
    const int rows[][4] = {{0, 1, -1, 0}, {1, 1, 0, 0}, {0, 0, 1, 2}, {-1, 1, 0, 0}};
    for (size_t i = 0; i < 4; ++i) {
        MeshValue *bad = coordinates(ctx, 4, rows[i], NULL);
        solve(ctx, bad, z, pair, &quadratic, false, MESH_INVALID);
        mesh_value_release(bad);
    }
    MeshValue *system = coordinates(ctx, 8, (int[]){0, 1, 2, 0, 0, -1, 0, 1}, NULL);
    MeshValue *bad = coordinates(ctx, 2, (int[]){1, 1}, (uint64_t[]){1, 0});
    solve(ctx, system, z, bad, &quadratic, true, MESH_INVALID);
    mesh_value_release(bad);
    solve(ctx, system, z, pair, NULL, false, MESH_INVALID);
    solve(ctx, system, z, z, &quadratic, false, MESH_INVALID);
    solve(ctx, pair, z, pair, &quadratic, false, MESH_INVALID);
    const MeshAttr huge = {"degree", MESH_ATTR_U64, {.u64 = UINT64_MAX}};
    solve(ctx, system, z, pair, &huge, true, MESH_INVALID);
    mesh_value_release(system);
    mesh_value_release(z);
    mesh_value_release(pair);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    branches(ctx);
    coupled(ctx);
    zero_base(ctx);
    malformed(ctx);
    assert(mesh_context_usage(ctx).live_bytes == live);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    cfg.budget.work_units = 100000;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    MeshValue *system = coordinates(ctx, 8, (int[]){0, 1, 2, 0, 0, -1, 0, 1}, NULL);
    MeshValue *z = coordinates(ctx, 1, (int[]){1}, NULL);
    MeshValue *pair = coordinates(ctx, 2, (int[]){1, 1}, NULL);
    solve(ctx, system, z, pair, &quadratic, true, MESH_BUDGET);
    mesh_value_release(system);
    mesh_value_release(z);
    mesh_value_release(pair);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S87.implicit.directional.v1 inputs=4,4,4 domain=4 case=regular-branches checks=2");
    puts("registration_oracle S87.implicit.directional.v1 inputs=4,4,4 domain=4 case=coupled-pivot checks=2");
    return 0;
}
