/* S76. Independent integer Horner values and the existing S40 interpolant. */
#include "dense_poly_cases.h"

#define BUILD "S76.tree.build.v1"
#define EVAL "S76.tree.evaluate.v1"
#define INTERP "S76.tree.interpolate.v1"

static void round_trip(MeshContext *ctx, size_t n)
{
    int points[9], coefficients[9], values[9];
    for (size_t i = 0; i < n; ++i)
        coefficients[i] = (int)(i % 5) - 2;
    for (size_t i = 0; i < n; ++i) {
        points[i] = (int)i - 4;
        values[i] = 0;
        for (size_t j = n; j-- > 0;)
            values[i] = values[i] * points[i] + coefficients[j];
    }
    MeshValue *x = coordinates(ctx, n, points, NULL);
    MeshValue *p = coordinates(ctx, n, coefficients, NULL);
    MeshValue *samples = coordinates(ctx, n, values, NULL);
    MeshValue *tree = invoke(ctx, BUILD, "polynomial.tree_build", x, NULL, NULL, MESH_OK);
    MeshValue *batch = invoke(ctx, EVAL, "polynomial.tree_evaluate", tree, p, NULL, MESH_OK);
    MeshValue *fit = invoke(ctx, INTERP, "polynomial.tree_interpolate", tree, samples, NULL, MESH_OK);
    MeshValue *newton = NULL;
    if (n == 3)
        newton = invoke(ctx, NULL, "polynomial.interpolate", x, samples, NULL, MESH_OK);
    for (size_t i = 0; i < n; ++i) {
        char text[32];
        snprintf(text, sizeof text, "%d", values[i]);
        expect_scalar(ctx, entry(ctx, batch, i), text);
        if (newton) {
            MeshValue *point = entry(ctx, x, i);
            expect_scalar(ctx, invoke(ctx, NULL, "polynomial.evaluate", newton, point, NULL, MESH_OK), text);
            mesh_value_release(point);
        }
        snprintf(text, sizeof text, "%d", coefficients[i]);
        expect_scalar(ctx, entry(ctx, fit, i), text);
    }
    mesh_value_release(newton);
    mesh_value_release(fit);
    mesh_value_release(batch);
    mesh_value_release(tree);
    mesh_value_release(samples);
    mesh_value_release(p);
    mesh_value_release(x);
}

static void duplicates(MeshContext *ctx)
{
    const int points[] = {2, -1, 2};
    MeshValue *x = coordinates(ctx, 3, points, NULL);
    MeshValue *p = coordinates(ctx, 2, (int[]){1, 2}, NULL);
    MeshValue *tree = invoke(ctx, NULL, "polynomial.tree_build", x, NULL, NULL, MESH_OK);
    MeshValue *batch = invoke(ctx, NULL, "polynomial.tree_evaluate", tree, p, NULL, MESH_OK);
    expect_scalar(ctx, entry(ctx, batch, 0), "5");
    expect_scalar(ctx, entry(ctx, batch, 1), "-1");
    expect_scalar(ctx, entry(ctx, batch, 2), "5");
    invoke(ctx, INTERP, "polynomial.tree_interpolate", tree, batch, NULL, MESH_GUARANTEE);
    invoke(ctx, INTERP, "polynomial.tree_interpolate", tree, p, NULL, MESH_INVALID);
    const MeshAttr bits = {"bits", MESH_ATTR_U64, {.u64 = 2}};
    invoke(ctx, BUILD, "polynomial.tree_build", x, NULL, &bits, MESH_BUDGET);
    mesh_value_release(batch);
    mesh_value_release(tree);
    mesh_value_release(p);
    mesh_value_release(x);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    for (size_t n = 1; n <= 9; ++n)
        round_trip(ctx, n);
    duplicates(ctx);
#if SIZE_MAX > UINT32_MAX
    /* Repeated roots force wide internal coefficients even though the
     * geometric polynomial has small values at both endpoints. */
    int nodes[128], polynomial[128];
    for (size_t i = 0; i < 128; ++i) {
        nodes[i] = i % 2 ? -1 : 1;
        polynomial[i] = 1;
    }
    const MeshAttr width = {"bits", MESH_ATTR_U64, {.u64 = 160}};
    MeshValue *x = coordinates(ctx, 128, nodes, NULL);
    MeshValue *f = coordinates(ctx, 128, polynomial, NULL);
    MeshValue *tree = invoke(ctx, BUILD, "polynomial.tree_build", x, NULL, &width, MESH_OK);
    mesh_value_release(x);
    MeshValue *batch = invoke(ctx, EVAL, "polynomial.tree_evaluate", tree, f, &width, MESH_OK);
    for (size_t i = 0; i < 128; ++i)
        expect_scalar(ctx, entry(ctx, batch, i), i % 2 ? "0" : "128");
    mesh_value_release(batch);
    mesh_value_release(tree);
    mesh_value_release(f);
#endif
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " BUILD " inputs=4 domain=4 case=subproduct-horner checks=45");
    puts("registration_oracle " EVAL " inputs=4,4 domain=4 case=horner-and-repeats checks=48");
#if SIZE_MAX > UINT32_MAX
    puts("registration_oracle " EVAL " inputs=4,4 domain=4 case=repeated-roots checks=128");
#endif
    puts("registration_oracle " INTERP " inputs=4,4 domain=4 case=dense-coefficients checks=45");
    return 0;
}
