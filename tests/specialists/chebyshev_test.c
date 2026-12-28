#include "dense_poly_cases.h"

#define PIN "S84.chebyshev.evaluate.v1"
#define OP "chebyshev.evaluate"

static void evaluate(MeshContext *ctx, MeshValue *model, int x, MeshApiStatus expected,
                     const char *lo, const char *hi)
{
    MeshValue *point = coordinates(ctx, 1, &x, NULL);
    for (int pinned = 0; pinned <= 1; ++pinned) {
        MeshValue *result = invoke(ctx, pinned ? PIN : NULL, OP, model, point, NULL, expected);
        if (result) {
            expect_scalar(ctx, entry(ctx, result, 0), lo);
            expect_scalar(ctx, entry(ctx, result, 1), hi);
            mesh_value_release(result);
        }
    }
    mesh_value_release(point);
}

/* 4 sum (-1/2)^k T_k(t) = 4(1+t/2)/(5/4+t). */
static void geometric(MeshContext *ctx, int c2, int e2, MeshApiStatus expected)
{
    const uint32_t one = 1, two = 2, four = 4;
    MeshNumberInput data[10] = {0};
    data[1].numerator = (MeshIntegerInput){1, 1, &two};
    data[2].numerator = data[4].numerator = (MeshIntegerInput){1, 1, &four};
    data[3].numerator = (MeshIntegerInput){-1, 1, &one};
    data[3].denominator = (MeshIntegerInput){1, 1, &two};
    data[6].numerator = (MeshIntegerInput){-1, 1, &two};
    if (c2)
        data[8].numerator = (MeshIntegerInput){1, 1, &one};
    if (e2)
        data[9].numerator = (MeshIntegerInput){e2, 1, &one};
    MeshValue *model = NULL;
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 10, NULL, data};
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &model) == MESH_OK);
    if (c2) {
        evaluate(ctx, model, 0, MESH_OK, "6", "8"); /* Exact value 8. */
        evaluate(ctx, model, 2, MESH_OK, "2", "4"); /* Exact value 8/3. */
    }
    evaluate(ctx, model, 1, expected, "2", c2 ? "4" : "6"); /* Exact value 16/5. */
    mesh_value_release(model);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    int data[] = {-2, 2, 0, 0, 2, 0, -4, 0, 2, 0, 2, 0};
    MeshValue *model = coordinates(ctx, 12, data, NULL);
    for (int x = -2; x <= 2; ++x) {
        char value[32];
        snprintf(value, sizeof value, "%d", x * x * x + x * x - 5 * x);
        evaluate(ctx, model, x, MESH_OK, value, value);
    }
    evaluate(ctx, model, 3, MESH_INVALID, NULL, NULL);
    mesh_value_release(model);
    geometric(ctx, 1, 0, MESH_OK);
    geometric(ctx, 0, 1, MESH_OK);
    geometric(ctx, 0, 0, MESH_GUARANTEE);
    geometric(ctx, 0, -1, MESH_INVALID);

    const uint64_t ids[] = {1, 0, 2, 3, 4, 5};
    for (size_t i = 0; i < 5; ++i) {
        data[0] = i == 0 ? 2 : -2;
        data[3] = i == 1 ? 1 : 0;
        data[5] = i == 2 ? 1 : 0;
        model = coordinates(ctx, i == 3 ? 5 : 6, data, i == 4 ? ids : NULL);
        evaluate(ctx, model, 0, MESH_INVALID, NULL, NULL);
        mesh_value_release(model);
    }
    assert(mesh_context_usage(ctx).live_bytes == live);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S84.chebyshev.evaluate.v1 inputs=4,4 domain=4 case=clenshaw-cubic checks=20");
    return 0;
}
