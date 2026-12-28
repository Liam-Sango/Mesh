/* Exact intersections and independent enumeration on small integral simplices. */
#include "dense_poly_cases.h"

#define MAXIMIZE "S89.lp.maximize.v1"
#define VALUE "S89.lp.value.v1"

static MeshValue *optimize(MeshContext *ctx, MeshValue *p, MeshValue *c, bool point,
                           MeshApiStatus expected)
{
    const size_t live = mesh_context_usage(ctx).live_bytes;
    MeshValue *x = invoke(ctx, point ? MAXIMIZE : VALUE, point ? "lp.maximize" : "lp.value",
                          p, c, NULL, expected);
    if (expected != MESH_OK)
        assert(mesh_context_usage(ctx).live_bytes == live);
    return x;
}

static void simplex(MeshContext *ctx)
{
    const int rows[] = {0,0, 3,3, 1,1,3, 2,2,6};
    MeshValue *p = coordinates(ctx, 10, rows, NULL);
    for (int a = -2; a <= 2; ++a)
        for (int b = -2; b <= 2; ++b) {
            MeshValue *c = coordinates(ctx, 2, (int[]){a,b}, NULL);
            int best = 0;
            for (int i = 0; i <= 3; ++i)
                for (int j = 0; i + j <= 3; ++j)
                    if (a*i + b*j > best)
                        best = a*i + b*j;
            MeshValue *x = optimize(ctx, p, c, true, MESH_OK);
            int64_t xy[2];
            for (size_t i = 0; i < 2; ++i) {
                MeshValue *cell = entry(ctx, x, i);
                assert(mesh_value_get_i64(ctx, cell, xy + i) == MESH_OK);
                mesh_value_release(cell);
            }
            assert(xy[0] >= 0 && xy[1] >= 0 && xy[0] + xy[1] <= 3);
            assert(a*xy[0] + b*xy[1] == best);
            char text[32];
            snprintf(text, sizeof text, "%d", best);
            expect_scalar(ctx, optimize(ctx, p, c, false, MESH_OK), text);
            mesh_value_release(x);
            mesh_value_release(c);
        }
    mesh_value_release(p);
}

static void fractional_basis(MeshWorkPolicy policy)
{
    const MeshConfig config = mesh_config_default();
    const MeshContextConfigV2 v2 = {MESH_CONTEXT_CONFIG_V2_VERSION, config, MESH_WORK_MODEL_V2,
                                     policy, SIZE_MAX};
    MeshContext *ctx = NULL;
    assert(mesh_context_create_v2(&v2, &ctx) == MESH_OK);
    const uint32_t numerator[] = {1, 2, 3, 4};
    const uint32_t denominator[] = {2, 3, 5, 7};
    MeshNumberInput rows[13] = {0}, direction[4] = {0};
    for (size_t i = 0; i < 4; ++i) {
        rows[4 + i].numerator = (MeshIntegerInput){1, 1, numerator + 1};
        rows[8 + i].numerator = (MeshIntegerInput){1, 1, numerator};
        rows[8 + i].denominator = (MeshIntegerInput){1, 1, denominator + i};
        direction[i] = rows[8 + i];
        direction[i].numerator.limbs = numerator + i;
    }
    rows[12].numerator = (MeshIntegerInput){1, 1, numerator};
    rows[12].denominator = (MeshIntegerInput){1, 1, numerator + 3};
    const MeshNumericVectorInput problem = {MESH_DOMAIN_Q, 13, NULL, rows};
    const MeshNumericVectorInput objective = {MESH_DOMAIN_Q, 4, NULL, direction};
    MeshValue *p = NULL, *c = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &problem, sizeof problem, &p) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &objective, sizeof objective, &c) == MESH_OK);
    /* Only the last variable has score four per unit of the general
     * inequality, and it can use the whole allowance within its box. */
    MeshValue *x = optimize(ctx, p, c, true, MESH_OK);
    for (size_t i = 0; i < 3; ++i)
        expect_scalar(ctx, entry(ctx, x, i), "0");
    expect_scalar(ctx, entry(ctx, x, 3), "7/4");
    expect_scalar(ctx, optimize(ctx, p, c, false, MESH_OK), "1");
    mesh_value_release(x);
    mesh_value_release(c);
    mesh_value_release(p);
    const MeshWorkDiagnosticV2 diagnostic = mesh_context_work_diagnostic_v2(ctx);
    assert(!diagnostic.broken_proof && !diagnostic.reserved_work);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void)
{
    MeshContext *ctx = NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    simplex(ctx);
    /* A line segment x+y=1 with the extra bound 2x<=1. */
    MeshValue *p = coordinates(ctx, 13, (int[]){0,0, 1,1, 1,1,1, -1,-1,-1, 2,0,1}, NULL);
    MeshValue *c = coordinates(ctx, 2, (int[]){2,-1}, NULL);
    MeshValue *x = optimize(ctx, p, c, true, MESH_OK);
    expect_scalar(ctx, entry(ctx, x, 0), "1/2");
    expect_scalar(ctx, entry(ctx, x, 1), "1/2");
    expect_scalar(ctx, optimize(ctx, p, c, false, MESH_OK), "1/2");
    mesh_value_release(x);
    mesh_value_release(p);
    p = coordinates(ctx, 7, (int[]){0,0,1,1, 1,1,-1}, NULL);
    optimize(ctx, p, c, true, MESH_GUARANTEE);
    optimize(ctx, p, c, false, MESH_GUARANTEE);
    mesh_value_release(p);
    p = coordinates(ctx, 4, (int[]){0,2,1,1}, NULL);
    optimize(ctx, p, c, true, MESH_INVALID);
    mesh_value_release(p);
    p = coordinates(ctx, 5, (int[]){0,0,1,1,1}, NULL);
    optimize(ctx, p, c, false, MESH_INVALID);
    mesh_value_release(p);
    mesh_value_release(c);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    /* No general inequalities, so there is no basis enumeration.
     * Include a fixed coordinate and a tied objective coefficient. */
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    p = coordinates(ctx, 8, (int[]){-2,-3,1,4, 1,2,6,4}, NULL);
    c = coordinates(ctx, 4, (int[]){1,-1,0,1}, NULL);
    x = optimize(ctx, p, c, true, MESH_OK);
    expect_scalar(ctx, entry(ctx, x, 2), "1");
    expect_scalar(ctx, optimize(ctx, p, c, false, MESH_OK), "8");
    mesh_value_release(x);
    mesh_value_release(c);
    mesh_value_release(p);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    fractional_basis(MESH_WORK_GUARANTEED);
    fractional_basis(MESH_WORK_INCREMENTAL);
    puts("registration_oracle " MAXIMIZE " inputs=4,4 domain=4 case=attaining-vertex checks=28");
    puts("registration_oracle " VALUE " inputs=4,4 domain=4 case=integral-simplex-and-segment checks=27");
    return 0;
}
