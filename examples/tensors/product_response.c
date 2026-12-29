/* Two gains vary independently over a calibration box (S26).
 * For a common perturbation, compare the exact derivative (S25) with the
 * grouped enclosure of the relative response at zero (S07). */
#include "../common/example.h"
#include <mesh/families/calculus.h>
#include <mesh/formats/polynomial.h>

int main(void)
{
    const uint32_t one = 1, two = 2, four = 4;
    const MeshNumberInput zero = {0};
    const MeshPolynomialTermInput first[] = {{0, EX_NUMBER(two)}, {1, EX_NUMBER(one)}};
    const MeshPolynomialTermInput second[] = {{0, EX_NUMBER(four)}, {1, EX_NUMBER(two)}};
    const MeshUnivariateInput factors[] = {{MESH_DOMAIN_Q, 2, first}, {MESH_DOMAIN_Q, 2, second}};
    const uint64_t axes[] = {10, 20};
    const MeshNumberInput lower[] = {zero, zero}, upper[] = {EX_NUMBER(one), EX_NUMBER(one)};
    const MeshContinuousCpInput field = {MESH_DOMAIN_Q, 2, 1, axes, factors, 2, lower, upper};
    const MeshNumericVectorInput from = {MESH_DOMAIN_Q, 2, axes, lower}, to = {MESH_DOMAIN_Q, 2, axes, upper};
    const MeshCalculusGroup gains[] = {{1, 2, 1}, {1, 4, 2}};
    const MeshCalculusModel model = {gains, 2};

    MeshContext *ctx = NULL;
    MeshValue *f = NULL, *g = NULL, *product = NULL, *derivative = NULL, *origin = NULL;
    MeshValue *value = NULL, *rate = NULL, *cp = NULL, *lo = NULL, *hi = NULL;
    MeshValue *integral = NULL, *grouped = NULL, *relative = NULL;
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const MeshRequest sensitivity = {.operation_id = "calculus.log_derivative_at_zero"};
    MeshInterval bounds;
    int64_t gain_at_zero, derivative_at_zero;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "polynomial.univariate@1", &factors[0], sizeof factors[0], &f));
    EX_TRY(mesh_value_import(ctx, "polynomial.univariate@1", &factors[1], sizeof factors[1], &g));
    EX_TRY(mesh_value_import(ctx, "scalar.rational@1", &zero, sizeof zero, &origin));
    EX_TRY(example_call(ctx, "math.multiply", NULL, 0, (const MeshValue *[]){f, g}, 2, &product));
    EX_TRY(example_call(ctx, "calculus.partial", NULL, 0, (const MeshValue *[]){product}, 1, &derivative));
    EX_TRY(example_call(ctx, "polynomial.evaluate", NULL, 0, (const MeshValue *[]){product, origin}, 2, &value));
    EX_TRY(example_call(ctx, "polynomial.evaluate", NULL, 0, (const MeshValue *[]){derivative, origin}, 2, &rate));
    EX_TRY(mesh_value_get_i64(ctx, value, &gain_at_zero));
    EX_TRY(mesh_value_get_i64(ctx, rate, &derivative_at_zero));
    /* Expanding (2+t)(4+2t) gives 8 + 8t + 2t^2. */
    EX_CHECK(gain_at_zero == 8 && derivative_at_zero == 8);

    EX_TRY(mesh_value_import(ctx, "legacy.calculus_groups@1", &model, sizeof model, &grouped));
    EX_TRY(mesh_call(ctx, &sensitivity, (const MeshValue *[]){grouped}, 1, &enclosed, &relative));
    EX_TRY(mesh_value_get_interval(ctx, relative, &bounds));
    const double relative_rate = (double)derivative_at_zero / (double)gain_at_zero;
    EX_CHECK(bounds.lower <= relative_rate && relative_rate <= bounds.upper);

    EX_TRY(mesh_value_import(ctx, "function.continuous_cp@1", &field, sizeof field, &cp));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &from, sizeof from, &lo));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &to, sizeof to, &hi));
    EX_TRY(example_call(ctx, "calculus.box_integral", NULL, 0, (const MeshValue *[]){cp, lo, hi}, 3, &integral));
    /* Integrate each factor on [0,1], giving (2+1/2)(4+1). */
    EX_TRY(example_expect_text(ctx, integral, "25/2"));
    printf("Relative sensitivity at zero = %.0f. Independent box integral = 25/2.\n", relative_rate);

cleanup:
    mesh_value_release(integral);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(cp);
    mesh_value_release(relative);
    mesh_value_release(grouped);
    mesh_value_release(rate);
    mesh_value_release(value);
    mesh_value_release(derivative);
    mesh_value_release(product);
    mesh_value_release(origin);
    mesh_value_release(g);
    mesh_value_release(f);
    return example_finish(ctx, status);
}
