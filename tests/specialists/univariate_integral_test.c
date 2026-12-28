#include "rational_oracle.h"
#include <mesh/formats/polynomial.h>

int main(void)
{
    const char *pin = "S25.poly.integral.v1";
    const uint32_t one = 1, two = 2, three = 3;
    const MeshPolynomialTermInput terms[] = {
        {0, {.numerator = {-1, 1, &one}}},
        {1, {.numerator = {1, 1, &two}}},
        {2, {.numerator = {-1, 1, &three}}},
    };
    const MeshUnivariateInput polynomial = {MESH_DOMAIN_Z, 3, terms};
    const MeshNumberInput lower = {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput upper = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}};

    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *lo = NULL, *hi = NULL, *area = NULL;
    TEST_STATUS(pin, mesh_context_create(NULL, &ctx), MESH_OK);
    TEST_STATUS(pin, mesh_value_import(ctx, "polynomial.univariate@1", &polynomial, sizeof polynomial, &model),
                MESH_OK);
    TEST_STATUS(pin, mesh_value_import(ctx, "scalar.rational@1", &lower, sizeof lower, &lo), MESH_OK);
    TEST_STATUS(pin, mesh_value_import(ctx, "scalar.rational@1", &upper, sizeof upper, &hi), MESH_OK);
    const MeshValue *args[] = {model, lo, hi};
    const MeshRequest integral = {.operation_id = "calculus.definite_integral"};
    TEST_STATUS(pin, mesh_call_specialist(ctx, pin, &integral, args, 3, NULL, &area), MESH_OK);
    /* The primitive -x^3 + x^2 - x has values -21/8 and 7/8 at the endpoints. */
    check_rational(pin, ctx, area, "-7/2");

    mesh_value_release(area);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(model);
    TEST_STATUS(pin, mesh_context_destroy(ctx), MESH_OK);
    printf("registration_oracle %s inputs=3,4,4 domain=4 case=signed-quadratic-primitive checks=1\n", pin);
    return 0;
}
