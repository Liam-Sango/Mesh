#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* Approximate 1/(1-z) modulo z^4. Sampling uses the resulting finite
     * polynomial, which is defined even at z=1. */
    const uint32_t one = 1, two = 2;
    const MeshNumberInput zero = {0}, minus_one = {.numerator = {-1, 1, &one}};
    const MeshNumberInput denominator[] = {EX_NUMBER(one), minus_one, zero, zero};
    const MeshNumberInput sites[] = {minus_one, zero, EX_NUMBER(one), EX_NUMBER(two)};
    const MeshNumericVectorInput series_input = {MESH_DOMAIN_Q, 4, NULL, denominator};
    const MeshNumericVectorInput point_input = {MESH_DOMAIN_Q, 4, NULL, sites};
    MeshContext *ctx = NULL;
    MeshValue *series = NULL, *points = NULL, *tree = NULL;
    MeshValue *reciprocal = NULL, *samples = NULL, *fit = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &series_input, sizeof series_input, &series));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &point_input, sizeof point_input, &points));
    EX_TRY(example_call(ctx, "polynomial.tree_build", NULL, 0, (const MeshValue *[]){points}, 1, &tree));
    EX_TRY(example_call(ctx, "series.reciprocal", NULL, 0, (const MeshValue *[]){series}, 1, &reciprocal));
    /* S77's constant-first coefficient vector is already an S76 operand. */
    EX_TRY(example_call(ctx, "polynomial.tree_evaluate", NULL, 0,
                        (const MeshValue *[]){tree, reciprocal}, 2, &samples));
    EX_TRY(example_call(ctx, "polynomial.tree_interpolate", NULL, 0,
                        (const MeshValue *[]){tree, samples}, 2, &fit));

    const char *expected[] = {"0", "1", "4", "15"};  /* 1 + z + z^2 + z^3 */
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; ++i) {
        EX_TRY(example_expect_entry(ctx, samples, i, expected[i]));
        EX_TRY(example_expect_entry(ctx, fit, i, "1"));
    }
    puts("Samples at -1, 0, 1, 2 are 0, 1, 4, 15. Interpolation recovers 1 + z + z^2 + z^3.");

cleanup:
    mesh_value_release(fit);
    mesh_value_release(samples);
    mesh_value_release(reciprocal);
    mesh_value_release(tree);
    mesh_value_release(points);
    mesh_value_release(series);
    return example_finish(ctx, status);
}
