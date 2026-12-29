#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* Solve z^2 = theta on the positive branch at theta=4. S97
     * takes the equation with theta already substituted. */
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput zero = {0};
    const MeshNumberInput at_four[] = {
        zero, EX_NUMBER(one), EX_NUMBER(two),
        zero, {.numerator = {-1, 1, &four}}, zero
    };
    const MeshNumberInput box[] = {
        EX_NUMBER(one), EX_NUMBER(three), {.numerator = {1, 1, &one}, .denominator = {1, 1, &four}}
    };
    /* S87's exponents cover both z and theta. The last operand packs
     * theta=4 and d(theta)=3 together. */
    const MeshNumberInput parameterized[] = {
        zero, EX_NUMBER(one), EX_NUMBER(two), zero,
        zero, {.numerator = {-1, 1, &one}}, zero, EX_NUMBER(one)
    };
    const MeshNumberInput parameters[] = {EX_NUMBER(four), EX_NUMBER(three)};
    const MeshNumericVectorInput equation_input = {MESH_DOMAIN_Q, 6, NULL, at_four};
    const MeshNumericVectorInput box_input = {MESH_DOMAIN_Q, 3, NULL, box};
    const MeshNumericVectorInput family_input = {MESH_DOMAIN_Q, 8, NULL, parameterized};
    const MeshNumericVectorInput parameter_input = {MESH_DOMAIN_Q, 2, NULL, parameters};
    const MeshAttr degree = {"degree", MESH_ATTR_U64, {.u64 = 2}};
    MeshContext *ctx = NULL;
    MeshValue *equation = NULL, *region = NULL, *family = NULL, *parameter = NULL;
    MeshValue *root = NULL, *sensitivity = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &equation_input, sizeof equation_input, &equation));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &box_input, sizeof box_input, &region));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &family_input, sizeof family_input, &family));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &parameter_input, sizeof parameter_input, &parameter));
    EX_TRY(example_call(ctx, "contraction.point", &degree, 1,
                        (const MeshValue *[]){equation, region}, 2, &root));
    EX_TRY(example_call(ctx, "implicit.directional", &degree, 1,
                        (const MeshValue *[]){family, root, parameter}, 3, &sensitivity));

    /* The closed-form branch is sqrt(theta), with tangent 3/(2*sqrt(4)). */
    EX_TRY(example_expect_entry(ctx, root, 0, "2"));
    EX_TRY(example_expect_entry(ctx, sensitivity, 0, "3/4"));
    puts("The unique root in [1,3] is 2, and its sensitivity along d(theta)=3 is 3/4.");

cleanup:
    mesh_value_release(sensitivity);
    mesh_value_release(root);
    mesh_value_release(parameter);
    mesh_value_release(family);
    mesh_value_release(region);
    mesh_value_release(equation);
    return example_finish(ctx, status);
}
