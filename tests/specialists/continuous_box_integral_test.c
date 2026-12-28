#include "rational_oracle.h"
#include <mesh/formats/polynomial.h>

int main(void)
{
    const char *pin = "S26.cp.integral.v1";
    const uint32_t one = 1, two = 2;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, double_unit = {.numerator = {1, 1, &two}},
                          negative = {.numerator = {-1, 1, &one}}, zero = {0};
    const MeshPolynomialTermInput x_plus_one[] = {{0, unit}, {1, unit}};
    const MeshPolynomialTermInput constant[] = {{0, double_unit}};
    const MeshPolynomialTermInput minus_x[] = {{1, negative}};
    const MeshPolynomialTermInput y_squared[] = {{2, unit}};
    const MeshUnivariateInput factors[] = {
        {MESH_DOMAIN_Q, 2, x_plus_one}, {MESH_DOMAIN_Q, 1, constant},
        {MESH_DOMAIN_Q, 1, minus_x}, {MESH_DOMAIN_Q, 1, y_squared},
    };
    const uint64_t axes[] = {4, 19};
    const MeshNumberInput lower[] = {negative, zero}, upper[] = {double_unit, unit};
    const MeshContinuousCpInput function = {MESH_DOMAIN_Q, 2, 2, axes, factors, 4, lower, upper};
    const MeshNumericVectorInput from = {MESH_DOMAIN_Z, 2, axes, lower};
    const MeshNumericVectorInput to = {MESH_DOMAIN_NAT, 2, axes, upper};

    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *lo = NULL, *hi = NULL, *area = NULL;
    TEST_STATUS(pin, mesh_context_create(NULL, &ctx), MESH_OK);
    TEST_STATUS(pin, mesh_value_import(ctx, "function.continuous_cp@1", &function, sizeof function, &model),
                MESH_OK);
    TEST_STATUS(pin, mesh_value_import(ctx, "vector.number@1", &from, sizeof from, &lo), MESH_OK);
    TEST_STATUS(pin, mesh_value_import(ctx, "vector.number@1", &to, sizeof to, &hi), MESH_OK);
    const MeshValue *args[] = {model, lo, hi};
    const MeshRequest integral = {.operation_id = "calculus.box_integral"};
    TEST_STATUS(pin, mesh_call_specialist(ctx, pin, &integral, args, 3, NULL, &area), MESH_OK);
    /* 2(x+1) - xy^2 on [-1,2] × [0,1] integrates to 9 - (3/2)(1/3). */
    check_rational(pin, ctx, area, "17/2");

    mesh_value_release(area);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(model);
    TEST_STATUS(pin, mesh_context_destroy(ctx), MESH_OK);
    printf("registration_oracle %s inputs=4,3,1 domain=4 case=signed-two-term-box checks=1\n", pin);
    return 0;
}
