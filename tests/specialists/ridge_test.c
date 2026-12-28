#include "rational_oracle.h"
#include <mesh/formats/structured_numeric.h>

int main(void)
{
    const char *pin = "S50.ridge.v1";
    const uint32_t one = 1, two = 2;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, double_unit = {.numerator = {1, 1, &two}},
                          zero = {0};
    const MeshNumberInput u[] = {unit, zero, zero, unit, unit, unit};
    const MeshNumberInput v[] = {double_unit, unit, zero, unit};
    const MeshNumberInput y[] = {unit, double_unit, unit};
    const MeshRidgeDesignInput design = {MESH_DOMAIN_Q, 3, 2, 2, u, v, y, double_unit};
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *weights = NULL;
    TEST_STATUS(pin, mesh_context_create(NULL, &ctx), MESH_OK);
    TEST_STATUS(pin, mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model),
                MESH_OK);
    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"};
    const MeshValue *args[] = {model};
    TEST_STATUS(pin, mesh_call_specialist(ctx, pin, &solve, args, 1, NULL, &weights), MESH_OK);

    /* The dense design X = UV^T has rows (2,0), (1,1), (3,1).
     * The normal equations are 16w0 + 4w1 = 7 and 4w0 + 4w1 = 3. */
    const char *expected[] = {"1/3", "5/12"};
    MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest entry = {"vector.entry", &index, 1};
    test_vector_length(pin, weights, sizeof expected / sizeof *expected);
    const MeshValue *vector[] = {weights};
    for (size_t i = 0; i < sizeof expected / sizeof *expected; ++i) {
        index.as.u64 = i;
        MeshValue *value = NULL;
        TEST_STATUS(pin, mesh_call(ctx, &entry, vector, 1, NULL, &value), MESH_OK);
        check_rational(pin, ctx, value, expected[i]);
        mesh_value_release(value);
    }

    mesh_value_release(weights);
    mesh_value_release(model);
    TEST_STATUS(pin, mesh_context_destroy(ctx), MESH_OK);
    printf("registration_oracle %s inputs=4 domain=4 case=dense-normal-equations checks=%zu\n",
           pin, sizeof expected / sizeof *expected);
    return 0;
}
