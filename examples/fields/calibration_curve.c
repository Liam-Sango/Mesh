/* Interpolate exact calibration samples, then integrate a piecewise model. */
#include "../common/example.h"

#include <mesh/formats/structured_fields.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *nodes = NULL, *samples = NULL, *newton = NULL, *field = NULL;
    MeshValue *zero = NULL, *three = NULL, *midpoint = NULL, *value = NULL;
    const uint32_t one = 1, two = 2, three_limb = 3, four = 4;
    const MeshNumberInput q0 = {0}, q1 = EX_NUMBER(one), q2 = EX_NUMBER(two);
    const MeshNumberInput q3 = EX_NUMBER(three_limb), q4 = EX_NUMBER(four);
    const MeshNumberInput middle = {.numerator = {1, 1, &three_limb}, .denominator = {1, 1, &two}};
    const MeshNumberInput x[] = {q0, q1, q2}, y[] = {q0, q1, q4};
    const MeshNumericVectorInput nx = {MESH_DOMAIN_Q, 3, NULL, x};
    const MeshNumericVectorInput ny = {MESH_DOMAIN_Q, 3, NULL, y};

    /* The calibrated cell is x². Continue with its tangent 4x - 4 after x=2.
     * Piecewise coefficients are in the global x coordinate. */
    const MeshNumberInput breaks[] = {q0, q2, q3};
    const MeshPolynomialTermInput first[] = {{2, q1}};
    const MeshPolynomialTermInput second[] = {{0, {.numerator = {-1, 1, &four}}}, {1, q4}};
    const MeshUnivariateInput cells[] = {{MESH_DOMAIN_Q, 1, first}, {MESH_DOMAIN_Q, 2, second}};
    const MeshPiecewisePolynomialInput curve = {MESH_DOMAIN_Q, 2, breaks, cells};

    /* The rational integration preflight reserves room for intermediate coefficients. */
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000u;
    EX_TRY(mesh_context_create(&config, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &nx, sizeof nx, &nodes));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &ny, sizeof ny, &samples));
    EX_TRY(example_call(ctx, "polynomial.interpolate", NULL, 0,
                        (const MeshValue *[]){nodes, samples}, 2, &newton));
    EX_TRY(mesh_value_import(ctx, "scalar.rational@1", &middle, sizeof middle, &midpoint));
    EX_TRY(example_call(ctx, "polynomial.evaluate", NULL, 0,
                        (const MeshValue *[]){newton, midpoint}, 2, &value));
    EX_TRY(example_expect_text(ctx, value, "9/4"));
    mesh_value_release(value);
    value = NULL;

    EX_TRY(mesh_value_import(ctx, "field.piecewise_polynomial@1", &curve, sizeof curve, &field));
    EX_TRY(example_call(ctx, "function.evaluate", NULL, 0,
                        (const MeshValue *[]){field, midpoint}, 2, &value));
    EX_TRY(example_expect_text(ctx, value, "9/4"));
    mesh_value_release(value);
    value = NULL;

    EX_TRY(mesh_value_import(ctx, "scalar.rational@1", &q0, sizeof q0, &zero));
    EX_TRY(mesh_value_import(ctx, "scalar.rational@1", &q3, sizeof q3, &three));
    EX_TRY(example_call(ctx, "calculus.definite_integral", NULL, 0,
                        (const MeshValue *[]){field, zero, three}, 3, &value));
    /* The areas are 8/3 under the quadratic and 6 under the tangent. */
    EX_TRY(example_expect_text(ctx, value, "26/3"));
    puts("Calibration at x=3/2 is 9/4. Integrated response over [0,3] is 26/3.");

cleanup:
    mesh_value_release(value);
    mesh_value_release(midpoint);
    mesh_value_release(three);
    mesh_value_release(zero);
    mesh_value_release(field);
    mesh_value_release(newton);
    mesh_value_release(samples);
    mesh_value_release(nodes);
    return example_finish(ctx, status);
}
