#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* g(x) = sum (1/2)^k T_k(2x-1), x in [0,1]. The stored
     * coefficients c0=1 and c1=1/2 are exact. The remaining tail is <=1/2. */
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput zero = {0};
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput model[] = {zero, EX_NUMBER(one), EX_NUMBER(one), half, EX_NUMBER(one), zero, half, zero};
    const MeshNumberInput at[] = {{.numerator = {1, 1, &three}, .denominator = {1, 1, &four}}};

    /* Integrate g(x)*2 on [0,1] x [-1,1]. The first factor repeats
     * the model above. A=r=0 selects exact polynomial mode for the second. */
    const MeshNumberInput headers[] = {
        zero, EX_NUMBER(one), EX_NUMBER(one), half,
        {.numerator = {-1, 1, &one}}, EX_NUMBER(one), zero, zero
    };
    const MeshNumberInput pairs[] = {EX_NUMBER(one), zero, half, zero, EX_NUMBER(two), zero, zero, zero};
    const MeshNumericVectorInput model_input = {MESH_DOMAIN_Q, 8, NULL, model};
    const MeshNumericVectorInput point_input = {MESH_DOMAIN_Q, 1, NULL, at};
    const MeshNumericVectorInput factors_input = {MESH_DOMAIN_Q, 8, NULL, headers};
    const MeshNumericVectorInput pairs_input = {MESH_DOMAIN_Q, 8, NULL, pairs};
    const MeshAttr dimensions = {"dimensions", MESH_ATTR_U64, {.u64 = 2}};
    MeshContext *ctx = NULL;
    MeshValue *series = NULL, *point = NULL, *factors = NULL, *coefficients = NULL;
    MeshValue *point_enclosure = NULL, *integral_enclosure = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &model_input, sizeof model_input, &series));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &point_input, sizeof point_input, &point));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &factors_input, sizeof factors_input, &factors));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &pairs_input, sizeof pairs_input, &coefficients));
    EX_TRY(example_call(ctx, "chebyshev.evaluate", NULL, 0,
                        (const MeshValue *[]){series, point}, 2, &point_enclosure));
    EX_TRY(example_call(ctx, "quadrature.integrate", &dimensions, 1,
                        (const MeshValue *[]){factors, coefficients}, 2, &integral_enclosure));

    /* At x=3/4 the truncated series is 5/4, and the closed form is 1.
     * For the box integral, T_1 averages to zero, so the retained
     * integral is 4 and the uniform tail adds at most 2 in either direction. */
    EX_TRY(example_expect_entry(ctx, point_enclosure, 0, "3/4"));
    EX_TRY(example_expect_entry(ctx, point_enclosure, 1, "7/4"));
    EX_TRY(example_expect_entry(ctx, integral_enclosure, 0, "2"));
    EX_TRY(example_expect_entry(ctx, integral_enclosure, 1, "6"));
    puts("The point value lies in [3/4,7/4] and the box integral lies in [2,6].");

cleanup:
    mesh_value_release(integral_enclosure);
    mesh_value_release(point_enclosure);
    mesh_value_release(coefficients);
    mesh_value_release(factors);
    mesh_value_release(point);
    mesh_value_release(series);
    return example_finish(ctx, status);
}
