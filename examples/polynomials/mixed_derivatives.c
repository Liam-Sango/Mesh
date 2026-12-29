#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* 1 - x - y, stored through total order 3. The cubic slots are
     * x^3, x^2*y, x*y^2, y^3, in that order. */
    const uint32_t one = 1;
    const MeshNumberInput coefficients[10] = {
        EX_NUMBER(one), {.numerator = {-1, 1, &one}}, {.numerator = {-1, 1, &one}}
    };
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 10, NULL, coefficients};
    const MeshAttr shape[] = {
        {"dimensions", MESH_ATTR_U64, {.u64 = 2}}, {"order", MESH_ATTR_U64, {.u64 = 3}}
    };
    const MeshAttr xxy = {"index", MESH_ATTR_U64, {.u64 = 7}};
    const MeshAttr constant = {"index", MESH_ATTR_U64, {.u64 = 0}};
    MeshContext *ctx = NULL;
    MeshValue *vector = NULL, *jet = NULL, *reciprocal = NULL, *product = NULL;
    MeshValue *derivative = NULL, *product_constant = NULL, *product_derivative = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &vector));
    EX_TRY(example_call(ctx, "jet.build", shape, 2, (const MeshValue *[]){vector}, 1, &jet));
    EX_TRY(example_call(ctx, "jet.reciprocal", NULL, 0, (const MeshValue *[]){jet}, 1, &reciprocal));
    EX_TRY(example_call(ctx, "jet.derivative", &xxy, 1, (const MeshValue *[]){reciprocal}, 1, &derivative));
    /* (x+y)^3 gives coefficient 3. The mixed derivative restores 2! * 1!. */
    EX_TRY(example_expect_text(ctx, derivative, "6"));

    EX_TRY(example_call(ctx, "jet.multiply", NULL, 0, (const MeshValue *[]){jet, reciprocal}, 2, &product));
    EX_TRY(example_call(ctx, "jet.derivative", &constant, 1, (const MeshValue *[]){product}, 1,
                        &product_constant));
    EX_TRY(example_call(ctx, "jet.derivative", &xxy, 1, (const MeshValue *[]){product}, 1,
                        &product_derivative));
    EX_TRY(example_expect_text(ctx, product_constant, "1"));
    EX_TRY(example_expect_text(ctx, product_derivative, "0"));
    puts("The x,x,y derivative of 1/(1-x-y) at the origin is 6.");

cleanup:
    mesh_value_release(product_derivative);
    mesh_value_release(product_constant);
    mesh_value_release(derivative);
    mesh_value_release(product);
    mesh_value_release(reciprocal);
    mesh_value_release(jet);
    mesh_value_release(vector);
    return example_finish(ctx, status);
}
