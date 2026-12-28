#include <mesh/formats/polynomial.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NUMBER(x) ((MeshNumberInput){.numerator = {1, 1, &(x)}})
#define INTERVAL(lo, hi) ((MeshNumberInput){.interval = {lo, hi}})

static MeshValue *import(MeshContext *ctx, const char *format, const void *data, size_t size)
{
    MeshValue *value = NULL;
    const MeshApiStatus status = mesh_value_import(ctx, format, data, size, &value);
    if (status != MESH_OK)
        fprintf(stderr, "%s import: %s\n", format, mesh_status_string(status));
    assert(status == MESH_OK);
    return value;
}

static MeshValue *call_policy(MeshContext *ctx, const char *implementation, const MeshRequest *req,
                              const MeshValue *a, const MeshValue *b, const MeshValue *c, const MeshPolicy *policy)
{
    const MeshValue *args[] = {a, b, c};
    MeshValue *result = NULL;
    const size_t count = c ? 3 : b ? 2 : 1;
    const MeshApiStatus status = implementation ? mesh_call_specialist(ctx, implementation, req, args, count, policy, &result)
                                               : mesh_call(ctx, req, args, count, policy, &result);
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s (%s)\n", req->operation_id, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    return result;
}

static MeshValue *call(MeshContext *ctx, const char *implementation, const MeshRequest *req,
                       const MeshValue *a, const MeshValue *b, const MeshValue *c)
{
    return call_policy(ctx, implementation, req, a, b, c, NULL);
}

static void check(MeshContext *ctx, MeshValue *value, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
    if (strcmp(text.data, expected))
        fprintf(stderr, "result %s, expected %s\n", (const char *)text.data, expected);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
    mesh_value_release(value);
}

static void univariate(MeshContext *ctx, bool routed)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput zero = {0}, c1 = {.numerator = {1, 1, &one}}, c2 = {.numerator = {1, 1, &two}};
    const MeshPolynomialTermInput terms[] = {{0, c1}, {1, c2}, {2, c1}};
    const MeshUnivariateInput input = {MESH_DOMAIN_Q, 3, terms};
    MeshValue *p = import(ctx, "polynomial.univariate@1", &input, sizeof input);
    MeshValue *x = import(ctx, "scalar.rational@1", &c2, sizeof c2);
    MeshValue *a = import(ctx, "scalar.rational@1", &zero, sizeof zero);
    MeshValue *b = import(ctx, "scalar.rational@1", &c1, sizeof c1);
    const MeshRequest eval = {.operation_id = "polynomial.evaluate"};
    const MeshRequest integral = {.operation_id = "calculus.definite_integral"};
    const MeshRequest derivative = {.operation_id = "calculus.partial"};
    const MeshRequest add = {.operation_id = "math.add"};
    const MeshRequest multiply = {.operation_id = "math.multiply"};
    const char *evaluate_pin = routed ? NULL : "S25.poly.evaluate.v1";
    const char *integral_pin = routed ? NULL : "S25.poly.integral.v1";
    check(ctx, call(ctx, evaluate_pin, &eval, p, x, NULL), "9");
    check(ctx, call(ctx, integral_pin, &integral, p, a, b), "7/3");
    check(ctx, call(ctx, integral_pin, &integral, p, b, a), "-7/3");
    MeshValue *d = call(ctx, routed ? NULL : "S25.poly.derivative.v1", &derivative, p, NULL, NULL);
    MeshValue *s = call(ctx, routed ? NULL : "S25.poly.add.v1", &add, p, p, NULL);
    MeshValue *m = call(ctx, routed ? NULL : "S25.poly.multiply.v1", &multiply, p, p, NULL);
    mesh_value_release(p);
    check(ctx, call(ctx, evaluate_pin, &eval, d, x, NULL), "6");
    check(ctx, call(ctx, evaluate_pin, &eval, s, x, NULL), "18");
    check(ctx, call(ctx, evaluate_pin, &eval, m, x, NULL), "81");
    if (!routed) {
        puts("registration_oracle S25.poly.evaluate.v1 inputs=4,4 domain=4 case=quadratic-point-values checks=4");
        puts("registration_oracle S25.poly.integral.v1 inputs=4,4,4 domain=4 case=oriented-quadratic-integral checks=2");
        puts("registration_oracle S25.poly.derivative.v1 inputs=4 domain=4 case=quadratic-derivative checks=1");
        puts("registration_oracle S25.poly.add.v1 inputs=4,4 domain=4 case=quadratic-sum checks=1");
        puts("registration_oracle S25.poly.multiply.v1 inputs=4,4 domain=4 case=quadratic-product checks=1");
    }
    mesh_value_release(m);
    mesh_value_release(s);
    mesh_value_release(d);
    mesh_value_release(b);
    mesh_value_release(a);
    mesh_value_release(x);
}

static void continuous(MeshContext *ctx, bool routed)
{
    const uint64_t ids[] = {10, 20};
    const uint32_t one = 1, two = 2;
    const MeshNumberInput z = {0}, u = {.numerator = {1, 1, &one}}, v = {.numerator = {1, 1, &two}};
    const MeshPolynomialTermInput f[] = {{0, u}, {1, u}}, g[] = {{0, u}, {2, u}};
    const MeshUnivariateInput local[] = {{MESH_DOMAIN_Q, 2, f}, {MESH_DOMAIN_Q, 2, g}};
    const MeshContinuousCpInput input = {MESH_DOMAIN_Q, 2, 1, ids, local, 2, NULL, NULL};
    const MeshNumberInput lower[] = {z, z}, upper[] = {u, u}, at[] = {u, v};
    const MeshNumericVectorInput below = {MESH_DOMAIN_Q, 2, ids, lower},
                                 above = {MESH_DOMAIN_Q, 2, ids, upper},
                                 point = {MESH_DOMAIN_Q, 2, ids, at};
    MeshValue *p = import(ctx, "function.continuous_cp@1", &input, sizeof input);
    MeshValue *a = import(ctx, "vector.number@1", &below, sizeof below);
    MeshValue *b = import(ctx, "vector.number@1", &above, sizeof above);
    MeshValue *x = import(ctx, "vector.number@1", &point, sizeof point);
    const MeshRequest eval = {.operation_id = "function.evaluate"};
    const MeshRequest integral = {.operation_id = "calculus.box_integral"};
    const MeshAttr first_axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 10};
    const MeshRequest derivative = {"calculus.partial", &first_axis, 1};
    const MeshRequest add = {.operation_id = "function.add"};
    const MeshRequest multiply = {.operation_id = "function.multiply"};
    const char *evaluate_pin = routed ? NULL : "S26.cp.evaluate.v1";
    check(ctx, call(ctx, evaluate_pin, &eval, p, x, NULL), "10");
    check(ctx, call(ctx, routed ? NULL : "S26.cp.integral.v1", &integral, p, a, b), "2");
    MeshValue *d = call(ctx, routed ? NULL : "S26.cp.derivative.v1", &derivative, p, NULL, NULL);
    MeshValue *s = call(ctx, routed ? NULL : "S26.cp.add.v1", &add, p, p, NULL);
    MeshValue *m = call(ctx, routed ? NULL : "S26.cp.multiply.v1", &multiply, p, p, NULL);
    mesh_value_release(p);
    check(ctx, call(ctx, evaluate_pin, &eval, d, x, NULL), "5");
    check(ctx, call(ctx, evaluate_pin, &eval, s, x, NULL), "20");
    check(ctx, call(ctx, evaluate_pin, &eval, m, x, NULL), "100");
    if (!routed) {
        puts("registration_oracle S26.cp.evaluate.v1 inputs=4,4 domain=4 case=separated-polynomial-values checks=4");
        puts("registration_oracle S26.cp.integral.v1 inputs=4,4,4 domain=4 case=separated-polynomial-integral checks=1");
        puts("registration_oracle S26.cp.derivative.v1 inputs=4 domain=4 case=separated-polynomial-derivative checks=1");
        puts("registration_oracle S26.cp.add.v1 inputs=4,4 domain=4 case=separated-polynomial-sum checks=1");
        puts("registration_oracle S26.cp.multiply.v1 inputs=4,4 domain=4 case=separated-polynomial-product checks=1");
    }
    mesh_value_release(m);
    mesh_value_release(s);
    mesh_value_release(d);
    mesh_value_release(x);
    mesh_value_release(b);
    mesh_value_release(a);
}

static void continuous_default_budget(void)
{
    enum { AXES = 6, RANK = 2 };
    const uint64_t ids[AXES] = {8, 3, 21, 4, 11, 9};
    const uint32_t one = 1, two = 2;
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput negative_half = {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshPolynomialTermInput positive[] = {{0, half}, {2, half}};
    const MeshPolynomialTermInput negative[] = {{0, half}, {2, negative_half}};
    MeshUnivariateInput factors[AXES * RANK];
    MeshNumberInput zero[AXES] = {0}, unit[AXES], middle[AXES];
    for (size_t i = 0; i < AXES; ++i) {
        factors[i] = (MeshUnivariateInput){MESH_DOMAIN_Q, 2, positive};
        factors[AXES + i] = (MeshUnivariateInput){MESH_DOMAIN_Q, 2, negative};
        unit[i] = NUMBER(one);
        middle[i] = half;
    }
    const MeshContinuousCpInput input = {MESH_DOMAIN_Q, AXES, RANK, ids, factors, AXES * RANK, zero, unit};
    const MeshNumericVectorInput lo = {MESH_DOMAIN_Q, AXES, ids, zero};
    const MeshNumericVectorInput hi = {MESH_DOMAIN_Q, AXES, ids, middle};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *model = import(ctx, "function.continuous_cp@1", &input, sizeof input);
    MeshValue *lower = import(ctx, "vector.number@1", &lo, sizeof lo);
    MeshValue *upper = import(ctx, "vector.number@1", &hi, sizeof hi);
    const MeshRequest eval = {.operation_id = "function.evaluate"};
    const MeshRequest integral = {.operation_id = "calculus.box_integral"};
    /* At 1/2 the factors are 5/8 and 3/8. Sum their sixth powers. */
    check(ctx, call(ctx, "S26.cp.evaluate.v1", &eval, model, upper, NULL), "8177/131072");
    /* Integrating each factor over [0, 1/2] gives 13/48 and 11/48. */
    const MeshValue *args[] = {model, lower, upper};
    const size_t before = mesh_context_usage(ctx).charged_work;
    MeshValue *result = NULL;
    const MeshApiStatus status = mesh_call(ctx, &integral, args, 3, NULL, &result);
    if (status != MESH_OK)
        fprintf(stderr, "Six-axis box integral: %s (%s)\n", mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    const size_t charged = mesh_context_usage(ctx).charged_work - before;
    check(ctx, result, "3299185/6115295232");
    printf("Six-axis rank-two box integral: %zu charged work units.\n", charged);
    mesh_value_release(upper);
    mesh_value_release(lower);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void rational_coefficients(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput zero = {0}, unit = NUMBER(one);
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput negative_third = {.numerator = {-1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshNumberInput quarter = {.numerator = {1, 1, &one}, .denominator = {1, 1, &four}};
    const MeshPolynomialTermInput p_terms[] = {{0, half}, {1, negative_third}, {3, quarter}};
    const MeshUnivariateInput p = {MESH_DOMAIN_Q, 3, p_terms};
    const MeshRequest eval = {.operation_id = "polynomial.evaluate"};
    const MeshRequest integral = {.operation_id = "calculus.definite_integral"};
    MeshValue *f = import(ctx, "polynomial.univariate@1", &p, sizeof p);
    MeshValue *x = import(ctx, "scalar.rational@1", &half, sizeof half);
    MeshValue *a = import(ctx, "scalar.rational@1", &zero, sizeof zero);
    MeshValue *b = import(ctx, "scalar.rational@1", &unit, sizeof unit);
    /* At 1/2 the three terms are 1/2, -1/6 and 1/32. */
    check(ctx, call(ctx, "S25.poly.evaluate.v1", &eval, f, x, NULL), "35/96");
    /* Over [0, 1] they integrate to 1/2, -1/6 and 1/16. */
    check(ctx, call(ctx, "S25.poly.integral.v1", &integral, f, a, b), "19/48");
    mesh_value_release(b);
    mesh_value_release(a);
    mesh_value_release(x);
    mesh_value_release(f);

    const uint64_t ids[] = {7, 3};
    const MeshPolynomialTermInput q_terms[] = {{0, half}, {1, half}};
    const MeshUnivariateInput factors[] = {p, {MESH_DOMAIN_Q, 2, q_terms}};
    const MeshContinuousCpInput cp = {MESH_DOMAIN_Q, 2, 1, ids, factors, 2, NULL, NULL};
    const MeshNumberInput low[] = {zero, zero}, high[] = {unit, unit}, point[] = {half, half};
    const MeshNumericVectorInput left = {MESH_DOMAIN_Q, 2, ids, low}, right = {MESH_DOMAIN_Q, 2, ids, high};
    const MeshNumericVectorInput query = {MESH_DOMAIN_Q, 2, ids, point};
    MeshValue *model = import(ctx, "function.continuous_cp@1", &cp, sizeof cp);
    MeshValue *lo = import(ctx, "vector.number@1", &left, sizeof left);
    MeshValue *hi = import(ctx, "vector.number@1", &right, sizeof right);
    MeshValue *at = import(ctx, "vector.number@1", &query, sizeof query);
    const MeshRequest evaluate = {.operation_id = "function.evaluate"};
    const MeshRequest integrate = {.operation_id = "calculus.box_integral"};
    /* The second factor evaluates and integrates to 3/4. */
    check(ctx, call(ctx, "S26.cp.evaluate.v1", &evaluate, model, at, NULL), "35/128");
    check(ctx, call(ctx, "S26.cp.integral.v1", &integrate, model, lo, hi), "19/64");
    mesh_value_release(at);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(model);
}

static void check_enclosed(MeshContext *ctx, const MeshValue *value, double expected)
{
    MeshInterval bounds;
    assert(mesh_value_get_interval(ctx, value, &bounds) == MESH_OK);
    assert(bounds.lower <= expected && expected <= bounds.upper);
}

static void rejected_call(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                           const MeshValue *const *args, size_t count, const MeshPolicy *policy,
                           MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *output = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_call_specialist(ctx, implementation, request, args, count, policy, &output);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", implementation, mesh_status_string(expected),
                mesh_status_string(status));
    assert(status == expected && output == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void continuous_rank_zero_wide_box(void)
{
    enum { AXES = 4, LIMBS = 33 };
    const uint64_t axes[AXES] = {4, 6, 8, 3};
    const uint32_t power[LIMBS] = {[LIMBS - 1] = 1};
    const uint32_t next[LIMBS] = {1, [LIMBS - 1] = 1};
    const MeshNumberInput below_one = {.numerator = {1, LIMBS, power}, .denominator = {1, LIMBS, next}};
    const MeshNumberInput above_one = {.numerator = {1, LIMBS, next}, .denominator = {1, LIMBS, power}};
    MeshNumberInput lower[AXES], upper[AXES];
    for (size_t i = 0; i < AXES; ++i) {
        lower[i] = below_one;
        upper[i] = above_one;
    }
    const MeshContinuousCpInput zero = {MESH_DOMAIN_Q, AXES, 0, axes, NULL, 0, NULL, NULL};
    const MeshNumericVectorInput lo = {MESH_DOMAIN_Q, AXES, axes, lower};
    const MeshNumericVectorInput hi = {MESH_DOMAIN_Q, AXES, axes, upper};
    const MeshRequest integral = {.operation_id = "calculus.box_integral"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 200000000;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *model = import(ctx, "function.continuous_cp@1", &zero, sizeof zero);
    MeshValue *a = import(ctx, "vector.number@1", &lo, sizeof lo);
    MeshValue *b = import(ctx, "vector.number@1", &hi, sizeof hi);
    /* The empty rank sum integrates to zero after checking the 1025-bit box. */
    check(ctx, call(ctx, "S26.cp.integral.v1", &integral, model, a, b), "0");
    const MeshValue *reversed[] = {model, b, a};
    rejected_call(ctx, "S26.cp.integral.v1", &integral, reversed, 3, NULL, model, MESH_INVALID);
    mesh_value_release(b);
    mesh_value_release(a);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void rejected_import(MeshContext *ctx, const char *format, const void *data, size_t bytes,
                            MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *output = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_value_import(ctx, format, data, bytes, &output);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", format, mesh_status_string(expected),
                mesh_status_string(status));
    assert(status == expected && output == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void enclosed_univariate(MeshContext *ctx, bool routed)
{
    const double a_limits[] = {-1, -0.5}, b_limits[] = {0.5, 1}, c_limits[] = {3, 6};
    const MeshPolynomialTermInput terms[] = {
        {0, INTERVAL(a_limits[0], a_limits[1])},
        {1, INTERVAL(b_limits[0], b_limits[1])},
        {2, INTERVAL(c_limits[0], c_limits[1])},
    };
    const MeshPolynomialTermInput constant[] = {{0, INTERVAL(-1.5, -1.5)}};
    const MeshUnivariateInput model = {MESH_DOMAIN_INTERVAL, 3, terms};
    const MeshUnivariateInput other = {MESH_DOMAIN_INTERVAL, 1, constant};
    const MeshInterval low_at = {-0.5, 0}, high_at = {1, 1.5};
    const MeshInterval evaluation_range = {-0.5, 1.5};
    MeshValue *poly = import(ctx, "polynomial.univariate@1", &model, sizeof model);
    MeshValue *q = import(ctx, "polynomial.univariate@1", &other, sizeof other);
    MeshValue *x = import(ctx, "scalar.interval@1", &evaluation_range, sizeof evaluation_range);
    MeshValue *lo = import(ctx, "scalar.interval@1", &low_at, sizeof low_at);
    MeshValue *hi = import(ctx, "scalar.interval@1", &high_at, sizeof high_at);
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshRequest integrate = {.operation_id = "calculus.definite_integral"};
    const MeshRequest partial = {.operation_id = "calculus.partial"};
    const MeshRequest add = {.operation_id = "math.add"};
    const MeshRequest product = {.operation_id = "math.multiply"};
    const char *evaluate_pin = routed ? NULL : "S25.poly.evaluate.interval.v1";
    MeshValue *dy = call_policy(ctx, routed ? NULL : "S25.poly.derivative.v1", &partial, poly, NULL, NULL, &enclosed);
    MeshValue *sum = call_policy(ctx, routed ? NULL : "S25.poly.add.v1", &add, poly, q, NULL, &enclosed);
    MeshValue *mul = call_policy(ctx, routed ? NULL : "S25.poly.multiply.v1", &product, poly, q, NULL, &enclosed);
    MeshValue *original = call_policy(ctx, evaluate_pin, &evaluate, poly, x, NULL, &enclosed);
    MeshValue *derivative = call_policy(ctx, evaluate_pin, &evaluate, dy, x, NULL, &enclosed);
    MeshValue *added = call_policy(ctx, evaluate_pin, &evaluate, sum, x, NULL, &enclosed);
    MeshValue *multiplied = call_policy(ctx, evaluate_pin, &evaluate, mul, x, NULL, &enclosed);
    MeshValue *integral = call_policy(ctx, routed ? NULL : "S25.poly.integral.interval.v1", &integrate, poly, lo, hi, &enclosed);
    const double points[] = {-0.5, 0, 0.5, 1.5};
    const double lower[] = {-0.5, 0}, upper[] = {1, 1.5};
    for (unsigned i = 0; i < 8; ++i) {
        const double a = a_limits[i & 1], b = b_limits[(i >> 1) & 1], c = c_limits[(i >> 2) & 1];
        for (size_t j = 0; j < sizeof points / sizeof points[0]; ++j) {
            const double t = points[j], p = a + b * t + c * t * t;
            check_enclosed(ctx, original, p);
            check_enclosed(ctx, derivative, b + 2 * c * t);
            check_enclosed(ctx, added, p - 1.5);
            check_enclosed(ctx, multiplied, -1.5 * p);
        }
        for (size_t j = 0; j < 2; ++j) {
            for (size_t k = 0; k < 2; ++k) {
                const double s = lower[j], t = upper[k];
                check_enclosed(ctx, integral, a * (t - s) + (b / 2) * (t * t - s * s) +
                                              (c / 3) * (t * t * t - s * s * s));
            }
        }
    }

    if (!routed) {
        puts("registration_oracle S25.poly.evaluate.interval.v1 inputs=7,7 domain=7 case=quadratic-value-corners checks=128");
        puts("registration_oracle S25.poly.integral.interval.v1 inputs=7,7,7 domain=7 case=quadratic-integral-corners checks=32");
        puts("registration_oracle S25.poly.derivative.v1 inputs=7 domain=7 case=quadratic-derivative-corners checks=32");
        puts("registration_oracle S25.poly.add.v1 inputs=7,7 domain=7 case=quadratic-sum-corners checks=32");
        puts("registration_oracle S25.poly.multiply.v1 inputs=7,7 domain=7 case=quadratic-product-corners checks=32");

        const MeshValue *args[] = {poly, x};
        rejected_call(ctx, evaluate_pin, &evaluate, args, 2, NULL, poly, MESH_GUARANTEE);
        const int original_rounding = fegetround();
        if (original_rounding != -1 && fesetround(FE_UPWARD) == 0) {
            MeshValue *result = poly;
            const MeshApiStatus status = mesh_call_specialist(ctx, evaluate_pin, &evaluate, args, 2, &enclosed, &result);
            assert(fesetround(original_rounding) == 0);
            assert((status == MESH_NO_ROUTE || status == MESH_GUARANTEE) && result == poly);
        }
    }
    mesh_value_release(integral);
    mesh_value_release(multiplied);
    mesh_value_release(added);
    mesh_value_release(derivative);
    mesh_value_release(original);
    mesh_value_release(mul);
    mesh_value_release(sum);
    mesh_value_release(dy);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(x);
    mesh_value_release(q);
    mesh_value_release(poly);

    const MeshPolynomialTermInput cancellation[] = {
        {0, INTERVAL(DBL_MAX / 8, DBL_MAX / 8)},
        {1, INTERVAL(-DBL_MAX / 8, -DBL_MAX / 8)},
        {2, INTERVAL(DBL_TRUE_MIN, DBL_TRUE_MIN)},
    };
    const MeshUnivariateInput extreme = {MESH_DOMAIN_INTERVAL, 3, cancellation};
    const MeshInterval unit = {1, 1};
    poly = import(ctx, "polynomial.univariate@1", &extreme, sizeof extreme);
    x = import(ctx, "scalar.interval@1", &unit, sizeof unit);
    original = call_policy(ctx, evaluate_pin, &evaluate, poly, x, NULL, &enclosed);
    check_enclosed(ctx, original, DBL_TRUE_MIN);
    mesh_value_release(original);
    mesh_value_release(x);
    mesh_value_release(poly);
    if (routed) return;

    const MeshPolynomialTermInput overflow[] = {{1, INTERVAL(DBL_MAX, DBL_MAX)}};
    const MeshUnivariateInput too_wide = {MESH_DOMAIN_INTERVAL, 1, overflow};
    const MeshInterval two = {2, 2};
    poly = import(ctx, "polynomial.univariate@1", &too_wide, sizeof too_wide);
    x = import(ctx, "scalar.interval@1", &two, sizeof two);
    const MeshValue *large[] = {poly, x};
    rejected_call(ctx, "S25.poly.evaluate.interval.v1", &evaluate, large, 2, &enclosed, poly, MESH_RANGE);
    mesh_value_release(x);
    mesh_value_release(poly);
}

static void enclosed_continuous(MeshContext *ctx, bool routed)
{
    const uint64_t axes[] = {13, 3};
    const MeshPolynomialTermInput x_terms[] = {{0, INTERVAL(1, 1.5)}, {1, INTERVAL(2, 2)}};
    const MeshPolynomialTermInput y_terms[] = {{0, INTERVAL(-1, -0.5)}, {1, INTERVAL(1, 1)}};
    const MeshUnivariateInput factors[] = {{MESH_DOMAIN_INTERVAL, 2, x_terms}, {MESH_DOMAIN_INTERVAL, 2, y_terms}};
    const MeshNumberInput lower[] = {INTERVAL(-0.5, -0.5), INTERVAL(0, 0)};
    const MeshNumberInput upper[] = {INTERVAL(1, 1), INTERVAL(1, 1)};
    const MeshNumberInput query[] = {INTERVAL(-0.5, 1), INTERVAL(0, 1)};
    const MeshContinuousCpInput input = {MESH_DOMAIN_INTERVAL, 2, 1, axes, factors, 2, lower, upper};
    const MeshNumericVectorInput point = {MESH_DOMAIN_INTERVAL, 2, axes, query};
    const MeshNumericVectorInput box_lo = {MESH_DOMAIN_INTERVAL, 2, axes, lower};
    const MeshNumericVectorInput box_hi = {MESH_DOMAIN_INTERVAL, 2, axes, upper};
    MeshValue *model = import(ctx, "function.continuous_cp@1", &input, sizeof input);
    MeshValue *x = import(ctx, "vector.number@1", &point, sizeof point);
    MeshValue *lo = import(ctx, "vector.number@1", &box_lo, sizeof box_lo);
    MeshValue *hi = import(ctx, "vector.number@1", &box_hi, sizeof box_hi);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshRequest evaluate = {.operation_id = "function.evaluate"};
    const MeshRequest integrate = {.operation_id = "calculus.box_integral"};
    const MeshRequest add = {.operation_id = "function.add"};
    const MeshRequest product = {.operation_id = "function.multiply"};
    const MeshAttr active = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = axes[1]};
    const MeshRequest partial = {"calculus.partial", &active, 1};
    const char *evaluate_pin = routed ? NULL : "S26.cp.evaluate.v1";
    MeshValue *d = call_policy(ctx, routed ? NULL : "S26.cp.derivative.v1", &partial, model, NULL, NULL, &policy);
    MeshValue *s = call_policy(ctx, routed ? NULL : "S26.cp.add.v1", &add, model, model, NULL, &policy);
    MeshValue *m = call_policy(ctx, routed ? NULL : "S26.cp.multiply.v1", &product, model, model, NULL, &policy);
    MeshValue *f = call_policy(ctx, evaluate_pin, &evaluate, model, x, NULL, &policy);
    MeshValue *v = call_policy(ctx, routed ? NULL : "S26.cp.integral.v1", &integrate, model, lo, hi, &policy);
    mesh_value_release(model);
    MeshValue *dy = call_policy(ctx, evaluate_pin, &evaluate, d, x, NULL, &policy);
    MeshValue *sum = call_policy(ctx, evaluate_pin, &evaluate, s, x, NULL, &policy);
    MeshValue *square = call_policy(ctx, evaluate_pin, &evaluate, m, x, NULL, &policy);
    for (unsigned mask = 0; mask < 16; ++mask) {
        const double a = (mask & 1) ? 1.5 : 1, b = (mask & 2) ? -0.5 : -1;
        const double t = (mask & 4) ? 1 : -0.5, u = (mask & 8) ? 1 : 0;
        const double z = (a + 2 * t) * (b + u);
        check_enclosed(ctx, f, z);
        check_enclosed(ctx, dy, a + 2 * t);
        check_enclosed(ctx, sum, z + z);
        check_enclosed(ctx, square, z * z);
        check_enclosed(ctx, v, (1.5 * a + 0.75) * (b + 0.5));
    }
    if (!routed) {
        puts("registration_oracle S26.cp.evaluate.v1 inputs=7,7 domain=7 case=separated-value-corners checks=64");
        puts("registration_oracle S26.cp.integral.v1 inputs=7,7,7 domain=7 case=separated-integral-corners checks=16");
        puts("registration_oracle S26.cp.derivative.v1 inputs=7 domain=7 case=separated-derivative-corners checks=16");
        puts("registration_oracle S26.cp.add.v1 inputs=7,7 domain=7 case=separated-sum-corners checks=16");
        puts("registration_oracle S26.cp.multiply.v1 inputs=7,7 domain=7 case=separated-product-corners checks=16");
    }
    mesh_value_release(square);
    mesh_value_release(sum);
    mesh_value_release(dy);
    mesh_value_release(v);
    mesh_value_release(f);
    mesh_value_release(m);
    mesh_value_release(s);
    mesh_value_release(d);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(x);
}

static void malformed_and_boundary(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput zero = {0}, negative = {.numerator = {-1, 1, &one}};
    const MeshNumberInput bad_denominator = {.numerator = {1, 1, &one}, .denominator = {-1, 1, &two}};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshRequest add = {.operation_id = "math.add"};
    const MeshRequest multiply = {.operation_id = "math.multiply"};
    const MeshRequest integrate = {.operation_id = "calculus.definite_integral"};
    const MeshNumberInput unit = NUMBER(one);
    MeshValue *point = import(ctx, "scalar.rational@1", &unit, sizeof unit);
    MeshPolynomialTermInput bad_terms[] = {{0, NUMBER(one)}, {0, NUMBER(two)}};
    MeshUnivariateInput bad = {MESH_DOMAIN_Q, 2, bad_terms};
    rejected_import(ctx, "polynomial.univariate@1", &bad, sizeof bad, point, MESH_INVALID);
    bad_terms[1] = (MeshPolynomialTermInput){1, zero};
    rejected_import(ctx, "polynomial.univariate@1", &bad, sizeof bad, point, MESH_INVALID);
    bad_terms[1].coefficient = bad_denominator;
    rejected_import(ctx, "polynomial.univariate@1", &bad, sizeof bad, point, MESH_INVALID);
    bad.terms = NULL;
    rejected_import(ctx, "polynomial.univariate@1", &bad, sizeof bad, point, MESH_INVALID);
    bad.terms = bad_terms;
    bad.term_count = SIZE_MAX;
    rejected_import(ctx, "polynomial.univariate@1", &bad, sizeof bad, point, MESH_BUDGET);
    bad.domain = MESH_DOMAIN_BOOL;
    rejected_import(ctx, "polynomial.univariate@1", &bad, sizeof bad, point, MESH_UNSUPPORTED);

    MeshPolynomialTermInput left_terms[] = {{0, NUMBER(one)}, {1, NUMBER(one)}};
    const MeshPolynomialTermInput right_terms[] = {{0, NUMBER(one)}, {1, negative}};
    const MeshPolynomialTermInput highest[] = {{UINT64_MAX, NUMBER(two)}};
    const MeshUnivariateInput a = {MESH_DOMAIN_Z, 2, left_terms}, b = {MESH_DOMAIN_Z, 2, right_terms};
    const MeshUnivariateInput max = {MESH_DOMAIN_Z, 1, highest}, empty = {MESH_DOMAIN_Z, 0, NULL};
    MeshValue *left = import(ctx, "polynomial.univariate@1", &a, sizeof a);
    left_terms[0].coefficient = NUMBER(three);
    MeshValue *right = import(ctx, "polynomial.univariate@1", &b, sizeof b);
    MeshValue *extreme = import(ctx, "polynomial.univariate@1", &max, sizeof max);
    MeshValue *nil = import(ctx, "polynomial.univariate@1", &empty, sizeof empty);
    check(ctx, call(ctx, "S25.poly.evaluate.v1", &evaluate, left, point, NULL), "2");
    check(ctx, call(ctx, "S25.poly.evaluate.v1", &evaluate, nil, point, NULL), "0");
    MeshValue *sum = call(ctx, "S25.poly.add.v1", &add, left, right, NULL);
    MeshValue *prod = call(ctx, "S25.poly.multiply.v1", &multiply, left, right, NULL);
    MeshValueInfo info;
    assert(mesh_value_describe(sum, &info) == MESH_OK && info.terms_upper == 1 && info.domain == MESH_DOMAIN_Z);
    assert(mesh_value_describe(prod, &info) == MESH_OK && info.terms_upper == 2 && info.domain == MESH_DOMAIN_Z);
    check(ctx, call(ctx, "S25.poly.evaluate.v1", &evaluate, sum, point, NULL), "2");
    check(ctx, call(ctx, "S25.poly.evaluate.v1", &evaluate, prod, point, NULL), "0");
    const MeshNumberInput double_unit = NUMBER(two);
    MeshValue *at_two = import(ctx, "scalar.rational@1", &double_unit, sizeof double_unit);
    check(ctx, call(ctx, "S25.poly.evaluate.v1", &evaluate, prod, at_two, NULL), "-3");
    puts("registration_oracle S25.poly.add.v1 inputs=3,3 domain=3 case=integer-polynomial-cancellation checks=1");
    puts("registration_oracle S25.poly.multiply.v1 inputs=3,3 domain=3 case=integer-polynomial-cancellation checks=2");
    puts("registration_oracle S25.poly.evaluate.v1 inputs=3,4 domain=4 case=integer-polynomial-values checks=5");
    mesh_value_release(at_two);
    const MeshValue *product_args[] = {extreme, left};
    const MeshValue *integral_args[] = {extreme, point, point};
    rejected_call(ctx, "S25.poly.multiply.v1", &multiply, product_args, 2, NULL, left, MESH_RANGE);
    rejected_call(ctx, "S25.poly.integral.v1", &integrate, integral_args, 3, NULL, left, MESH_RANGE);
    const MeshAttr unexpected = {.key = "axis", .kind = MESH_ATTR_I64, .as.i64 = 0};
    const MeshRequest evaluate_bad = {"polynomial.evaluate", &unexpected, 1};
    const MeshValue *evaluate_args[] = {left, point};
    rejected_call(ctx, "S25.poly.evaluate.v1", &evaluate_bad, evaluate_args, 2, NULL, left, MESH_INVALID);
    MeshContext *other_context = NULL;
    assert(mesh_context_create(NULL, &other_context) == MESH_OK);
    MeshValue *foreign = import(other_context, "scalar.rational@1", &unit, sizeof unit);
    const MeshValue *foreign_args[] = {left, foreign};
    rejected_call(ctx, "S25.poly.evaluate.v1", &evaluate, foreign_args, 2, NULL, left, MESH_INVALID);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(other_context) == MESH_OK);

    const uint64_t axes[] = {2, 7}, reversed[] = {7, 2}, duplicate[] = {7, 7};
    const MeshNumberInput lower[] = {zero, zero}, upper[] = {NUMBER(two), NUMBER(two)};
    const MeshNumberInput at[] = {NUMBER(one), NUMBER(one)}, outside[] = {NUMBER(one), NUMBER(three)};
    const MeshUnivariateInput factors[] = {{MESH_DOMAIN_Q, 1, right_terms}, {MESH_DOMAIN_Q, 1, right_terms}};
    const MeshContinuousCpInput valid = {MESH_DOMAIN_Q, 2, 1, axes, factors, 2, lower, upper};
    MeshValue *model = import(ctx, "function.continuous_cp@1", &valid, sizeof valid);
    MeshContinuousCpInput malformed = valid;
    malformed.axis_ids = duplicate;
    rejected_import(ctx, "function.continuous_cp@1", &malformed, sizeof malformed, model, MESH_INVALID);
    malformed = valid;
    malformed.factor_count = 1;
    rejected_import(ctx, "function.continuous_cp@1", &malformed, sizeof malformed, model, MESH_INVALID);
    malformed = valid;
    malformed.upper_bounds = NULL;
    rejected_import(ctx, "function.continuous_cp@1", &malformed, sizeof malformed, model, MESH_INVALID);
    malformed = valid;
    malformed.lower_bounds = upper;
    malformed.upper_bounds = lower;
    rejected_import(ctx, "function.continuous_cp@1", &malformed, sizeof malformed, model, MESH_INVALID);
    malformed = valid;
    const MeshUnivariateInput wrong_arithmetic[] = {factors[0], b};
    malformed.factors = wrong_arithmetic;
    rejected_import(ctx, "function.continuous_cp@1", &malformed, sizeof malformed, model, MESH_INVALID);

    const MeshNumericVectorInput vectors[] = {
        {MESH_DOMAIN_Q, 2, reversed, at}, {MESH_DOMAIN_Q, 2, axes, outside},
        {MESH_DOMAIN_Q, 2, axes, lower}, {MESH_DOMAIN_Q, 2, axes, upper}
    };
    MeshValue *point_values[4];
    for (size_t i = 0; i < sizeof vectors / sizeof vectors[0]; ++i)
        point_values[i] = import(ctx, "vector.number@1", &vectors[i], sizeof vectors[i]);
    const MeshRequest evaluate_cp = {.operation_id = "function.evaluate"};
    const MeshRequest integrate_cp = {.operation_id = "calculus.box_integral"};
    const MeshValue *wrong_order[] = {model, point_values[0]};
    const MeshValue *out_of_box[] = {model, point_values[1]};
    const MeshValue *wrong_box[] = {model, point_values[3], point_values[2]};
    rejected_call(ctx, "S26.cp.evaluate.v1", &evaluate_cp, wrong_order, 2, NULL, model, MESH_INVALID);
    rejected_call(ctx, "S26.cp.evaluate.v1", &evaluate_cp, out_of_box, 2, NULL, model, MESH_INVALID);
    rejected_call(ctx, "S26.cp.integral.v1", &integrate_cp, wrong_box, 3, NULL, model, MESH_INVALID);
    assert(mesh_context_create(NULL, &other_context) == MESH_OK);
    foreign = import(other_context, "vector.number@1", &vectors[2], sizeof vectors[2]);
    const MeshValue *foreign_bounds[] = {model, foreign, point_values[3]};
    rejected_call(ctx, "S26.cp.integral.v1", &integrate_cp, foreign_bounds, 3, NULL, model, MESH_INVALID);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(other_context) == MESH_OK);
    const MeshAttr axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 99};
    const MeshRequest derivative_cp = {"calculus.partial", &axis, 1};
    const MeshValue *single_model[] = {model};
    rejected_call(ctx, "S26.cp.derivative.v1", &derivative_cp, single_model, 1, NULL, model, MESH_INVALID);
    const MeshRequest add_cp = {.operation_id = "function.add"};
    MeshContinuousCpInput differing = valid;
    differing.axis_ids = reversed;
    MeshValue *with_other_order = import(ctx, "function.continuous_cp@1", &differing, sizeof differing);
    const MeshValue *misaligned[] = {model, with_other_order};
    rejected_call(ctx, "S26.cp.add.v1", &add_cp, misaligned, 2, NULL, model, MESH_INVALID);
    mesh_value_release(with_other_order);
    differing.axis_ids = axes;
    differing.upper_bounds = outside;
    MeshValue *different_box = import(ctx, "function.continuous_cp@1", &differing, sizeof differing);
    const MeshValue *different_ranges[] = {model, different_box};
    const MeshRequest multiply_cp = {.operation_id = "function.multiply"};
    rejected_call(ctx, "S26.cp.multiply.v1", &multiply_cp, different_ranges, 2, NULL, model, MESH_INVALID);
    mesh_value_release(different_box);
    const MeshContinuousCpInput scalar_cp = {MESH_DOMAIN_Q, 0, 1, NULL, factors, 1, NULL, NULL};
    const MeshNumericVectorInput zero_axes = {MESH_DOMAIN_Q, 0, NULL, NULL};
    MeshValue *scalar = import(ctx, "function.continuous_cp@1", &scalar_cp, sizeof scalar_cp);
    MeshValue *empty_point = import(ctx, "vector.number@1", &zero_axes, sizeof zero_axes);
    check(ctx, call(ctx, "S26.cp.evaluate.v1", &evaluate_cp, scalar, empty_point, NULL), "1");
    check(ctx, call(ctx, "S26.cp.integral.v1", &integrate_cp, scalar, empty_point, empty_point), "1");
    mesh_value_release(empty_point);
    mesh_value_release(scalar);
    for (size_t i = 0; i < sizeof point_values / sizeof point_values[0]; ++i)
        mesh_value_release(point_values[i]);
    mesh_value_release(model);
    mesh_value_release(prod);
    mesh_value_release(sum);
    mesh_value_release(nil);
    mesh_value_release(extreme);
    mesh_value_release(right);
    mesh_value_release(left);
    mesh_value_release(point);
}

static void adjacent_caps(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const uint64_t axis = 7;
    const MeshNumberInput at = NUMBER(two);
    const MeshPolynomialTermInput linear[] = {{0, NUMBER(one)}, {1, NUMBER(one)}};
    const MeshPolynomialTermInput eighth[] = {{8, NUMBER(three)}};
    const MeshUnivariateInput support = {MESH_DOMAIN_Z, 2, linear};
    const MeshUnivariateInput wide = {MESH_DOMAIN_Z, 1, eighth};
    const MeshUnivariateInput factors[] = {{MESH_DOMAIN_Q, 1, linear}, {MESH_DOMAIN_Q, 1, linear + 1}};
    const MeshContinuousCpInput rank_two = {MESH_DOMAIN_Q, 1, 2, &axis, factors, 2, NULL, NULL};
    const MeshNumericVectorInput point = {MESH_DOMAIN_Q, 1, &axis, &at};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshRequest multiply = {.operation_id = "math.multiply"};
    const MeshRequest evaluate_cp = {.operation_id = "function.evaluate"};
    const MeshRequest multiply_cp = {.operation_id = "function.multiply"};
    for (size_t terms = 3; terms <= 4; ++terms) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.budget.max_terms = terms;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *model = import(ctx, "polynomial.univariate@1", &support, sizeof support);
        const MeshValue *operands[] = {model, model};
        if (terms == 3) {
            rejected_call(ctx, "S25.poly.multiply.v1", &multiply, operands, 2, NULL, model, MESH_BUDGET);
        } else {
            MeshValue *result = call(ctx, "S25.poly.multiply.v1", &multiply, model, model, NULL);
            MeshValue *x = import(ctx, "scalar.rational@1", &at, sizeof at);
            check(ctx, call(ctx, "S25.poly.evaluate.v1", &evaluate, result, x, NULL), "9");
            mesh_value_release(x);
            mesh_value_release(result);
        }
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    for (size_t bits = 19; bits <= 20; ++bits) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.budget.max_coefficient_bits = bits;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *model = import(ctx, "polynomial.univariate@1", &wide, sizeof wide);
        MeshValue *x = import(ctx, "scalar.rational@1", &at, sizeof at);
        const MeshValue *operands[] = {model, x};
        if (bits == 19)
            rejected_call(ctx, "S25.poly.evaluate.v1", &evaluate, operands, 2, NULL, model, MESH_BUDGET);
        else
            check(ctx, call(ctx, "S25.poly.evaluate.v1", &evaluate, model, x, NULL), "768");
        mesh_value_release(x);
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    for (size_t rank = 3; rank <= 4; ++rank) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.budget.max_rank = rank;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *model = import(ctx, "function.continuous_cp@1", &rank_two, sizeof rank_two);
        const MeshValue *operands[] = {model, model};
        if (rank == 3) {
            rejected_call(ctx, "S26.cp.multiply.v1", &multiply_cp, operands, 2, NULL, model, MESH_BUDGET);
        } else {
            MeshValue *square = call(ctx, "S26.cp.multiply.v1", &multiply_cp, model, model, NULL);
            MeshValue *x = import(ctx, "vector.number@1", &point, sizeof point);
            check(ctx, call(ctx, "S26.cp.evaluate.v1", &evaluate_cp, square, x, NULL), "9");
            mesh_value_release(x);
            mesh_value_release(square);
        }
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.output_bytes = 2;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *model = import(ctx, "polynomial.univariate@1", &wide, sizeof wide);
    MeshValue *x = import(ctx, "scalar.rational@1", &at, sizeof at);
    MeshValue *result = call(ctx, "S25.poly.evaluate.v1", &evaluate, model, x, NULL);
    int64_t allocated_result = 0;
    assert(mesh_value_get_i64(ctx, result, &allocated_result) == MESH_BUDGET && allocated_result == 0);
    MeshBlob blob = {0};
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &blob) == MESH_BUDGET);
    assert(!blob.data && !blob.size && mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    mesh_value_release(result);
    mesh_value_release(x);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

typedef struct {
    size_t requests, fail_at, outstanding;
} FaultAllocator;

static void *fault_alloc(void *state, size_t bytes)
{
    FaultAllocator *allocator = state;
    if (++allocator->requests == allocator->fail_at)
        return NULL;
    void *allocation = malloc(bytes);
    assert(allocation != NULL);
    ++allocator->outstanding;
    return allocation;
}

static void *fault_realloc(void *state, void *allocation, size_t bytes)
{
    if (!allocation)
        return fault_alloc(state, bytes);
    FaultAllocator *allocator = state;
    if (++allocator->requests == allocator->fail_at)
        return NULL;
    void *updated = realloc(allocation, bytes);
    assert(updated != NULL);
    return updated;
}

static void fault_free(void *state, void *allocation)
{
    FaultAllocator *allocator = state;
    assert(allocation != NULL && allocator->outstanding > 0);
    --allocator->outstanding;
    free(allocation);
}

static size_t sweep_import(MeshContext *ctx, FaultAllocator *allocator, const char *format,
                           const void *input, size_t size, MeshValue *sentinel)
{
    const size_t outstanding = allocator->outstanding, start = allocator->requests;
    MeshValue *value = import(ctx, format, input, size);
    const size_t count = allocator->requests - start;
    mesh_value_release(value);
    assert(count > 0 && allocator->outstanding == outstanding);
    for (size_t offset = 1; offset <= count; ++offset) {
        const size_t prior = allocator->requests;
        const size_t prior_work = mesh_context_usage(ctx).charged_work;
        allocator->fail_at = prior + offset;
        rejected_import(ctx, format, input, size, sentinel, MESH_NOMEM);
        assert(allocator->requests >= allocator->fail_at && allocator->outstanding == outstanding &&
               mesh_context_usage(ctx).charged_work > prior_work);
        allocator->fail_at = 0;
    }
    return count;
}

typedef struct {
    const char *implementation;
    MeshRequest request;
    MeshValue *left, *right, *upper;
    const MeshPolicy *policy;
} FaultRoute;

static size_t sweep_call(MeshContext *ctx, FaultAllocator *allocator, const FaultRoute *route)
{
    const size_t outstanding = allocator->outstanding, start = allocator->requests;
    MeshValue *result = call_policy(ctx, route->implementation, &route->request, route->left, route->right,
                                    route->upper, route->policy);
    const size_t count = allocator->requests - start;
    mesh_value_release(result);
    assert(count > 0 && allocator->outstanding == outstanding);
    const MeshValue *operands[] = {route->left, route->right, route->upper};
    size_t n = route->upper ? 3 : route->right ? 2 : 1;
    for (size_t offset = 1; offset <= count; ++offset) {
        const size_t prior_work = mesh_context_usage(ctx).charged_work;
        allocator->fail_at = allocator->requests + offset;
        rejected_call(ctx, route->implementation, &route->request, operands, n, route->policy, route->left, MESH_NOMEM);
        assert(allocator->requests >= allocator->fail_at && allocator->outstanding == outstanding &&
               mesh_context_usage(ctx).charged_work > prior_work);
        allocator->fail_at = 0;
    }
    return count;
}

enum {
    UNIT, ZERO, EXACT_POLY, INTERVAL_POLY, CONTINUOUS_POLY, BELOW, ABOVE, INTERVAL_LO, INTERVAL_HI,
    INPUT_COUNT, ROUTE_COUNT = 12,
};

typedef struct {
    bool invoked;
    size_t import_faults, call_faults;
} FixtureResult;

static MeshApiStatus exercise_fixture(const MeshConfig *config, size_t index, FaultAllocator *allocator,
                                     FixtureResult *result)
{
    const uint32_t one = 1, three = 3, wide[] = {13, 9, 1};
    const MeshNumberInput unit = NUMBER(one), zero = {0};
    const MeshNumberInput rational = {.numerator = {1, 3, wide}, .denominator = {1, 1, &three}};
    const MeshPolynomialTermInput coefficients[] = {{0, rational}, {2, NUMBER(one)}};
    const MeshPolynomialTermInput interval_coefficients[] = {{0, INTERVAL(1, 2)}, {2, INTERVAL(-2, -1)}};
    const MeshUnivariateInput q = {MESH_DOMAIN_Q, 2, coefficients};
    const MeshUnivariateInput enclosure = {MESH_DOMAIN_INTERVAL, 2, interval_coefficients};
    const uint64_t axes[] = {4, 0};
    const MeshUnivariateInput factors[] = {q, q};
    const MeshNumberInput lower[] = {zero, zero}, upper[] = {unit, unit};
    const MeshContinuousCpInput cp = {MESH_DOMAIN_Q, 2, 1, axes, factors, 2, lower, upper};
    const MeshNumericVectorInput below = {MESH_DOMAIN_Q, 2, axes, lower},
                                 above = {MESH_DOMAIN_Q, 2, axes, upper};
    const MeshInterval i0 = {0, 0}, i1 = {1, 1};

    const struct {
        const char *format;
        const void *descriptor;
        size_t size;
    } inputs[INPUT_COUNT] = {
        [UNIT] = {"scalar.rational@1", &unit, sizeof unit},
        [ZERO] = {"scalar.rational@1", &zero, sizeof zero},
        [EXACT_POLY] = {"polynomial.univariate@1", &q, sizeof q},
        [INTERVAL_POLY] = {"polynomial.univariate@1", &enclosure, sizeof enclosure},
        [CONTINUOUS_POLY] = {"function.continuous_cp@1", &cp, sizeof cp},
        [BELOW] = {"vector.number@1", &below, sizeof below},
        [ABOVE] = {"vector.number@1", &above, sizeof above},
        [INTERVAL_LO] = {"scalar.interval@1", &i0, sizeof i0},
        [INTERVAL_HI] = {"scalar.interval@1", &i1, sizeof i1},
    };
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshAttr axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = axes[1]};
    const struct {
        const char *implementation;
        MeshRequest request;
        size_t count, slots[3];
        const MeshPolicy *policy;
    } routes[] = {
        {"S25.poly.evaluate.v1", {.operation_id = "polynomial.evaluate"}, 2, {EXACT_POLY, UNIT}, NULL},
        {"S25.poly.evaluate.interval.v1", {.operation_id = "polynomial.evaluate"}, 2, {INTERVAL_POLY, INTERVAL_HI},
         &policy},
        {"S25.poly.add.v1", {.operation_id = "math.add"}, 2, {EXACT_POLY, EXACT_POLY}, NULL},
        {"S25.poly.multiply.v1", {.operation_id = "math.multiply"}, 2, {EXACT_POLY, EXACT_POLY}, NULL},
        {"S25.poly.derivative.v1", {.operation_id = "calculus.partial"}, 1, {EXACT_POLY}, NULL},
        {"S25.poly.integral.v1", {.operation_id = "calculus.definite_integral"}, 3, {EXACT_POLY, ZERO, UNIT}, NULL},
        {"S25.poly.integral.interval.v1", {.operation_id = "calculus.definite_integral"}, 3,
         {INTERVAL_POLY, INTERVAL_LO, INTERVAL_HI}, &policy},
        {"S26.cp.evaluate.v1", {.operation_id = "function.evaluate"}, 2, {CONTINUOUS_POLY, ABOVE}, NULL},
        {"S26.cp.add.v1", {.operation_id = "function.add"}, 2, {CONTINUOUS_POLY, CONTINUOUS_POLY}, NULL},
        {"S26.cp.multiply.v1", {.operation_id = "function.multiply"}, 2, {CONTINUOUS_POLY, CONTINUOUS_POLY}, NULL},
        {"S26.cp.derivative.v1", {"calculus.partial", &axis, 1}, 1, {CONTINUOUS_POLY}, NULL},
        {"S26.cp.integral.v1", {.operation_id = "calculus.box_integral"}, 3, {CONTINUOUS_POLY, BELOW, ABOVE}, NULL},
    };
    _Static_assert(sizeof routes / sizeof routes[0] == ROUTE_COUNT, "one fixture per implementation");
    *result = (FixtureResult){0};
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(config, &ctx);
    if (status != MESH_OK)
        return status;
    MeshValue *values[INPUT_COUNT] = {0}, *operands[3] = {0};
    const size_t count = routes[index].count;
    for (size_t i = 0; i < count; ++i) {
        const size_t slot = routes[index].slots[i];
        if (!values[slot]) {
            status = mesh_value_import(ctx, inputs[slot].format, inputs[slot].descriptor, inputs[slot].size,
                                       &values[slot]);
            if (status != MESH_OK)
                goto done;
        }
        operands[i] = values[slot];
    }
    result->invoked = true;
    if (allocator) {
        const FaultRoute route = {routes[index].implementation, routes[index].request,
                                  operands[0], operands[1], operands[2], routes[index].policy};
        if (index == 0)
            for (size_t slot = EXACT_POLY; slot <= CONTINUOUS_POLY; ++slot)
                result->import_faults += sweep_import(ctx, allocator, inputs[slot].format, inputs[slot].descriptor,
                                                     inputs[slot].size, operands[0]);
        result->call_faults = sweep_call(ctx, allocator, &route);
    } else {
        const MeshValue *args[] = {operands[0], operands[1], operands[2]};
        MeshValue *out = operands[0];
        const MeshAccounting before = mesh_context_usage(ctx);
        status = mesh_call_specialist(ctx, routes[index].implementation, &routes[index].request, args, count,
                                      routes[index].policy, &out);
        if (status == MESH_OK)
            mesh_value_release(out);
        else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(out == operands[0] && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        }
    }
done:
    for (size_t i = 0; i < INPUT_COUNT; ++i)
        mesh_value_release(values[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void allocation_sweeps(void)
{
    size_t imports = 0, calls = 0;
    for (size_t index = 0; index < ROUTE_COUNT; ++index) {
        FaultAllocator allocator = {0};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.allocator = (MeshAllocator){&allocator, fault_alloc, fault_realloc, fault_free};
        FixtureResult result;
        assert(exercise_fixture(&config, index, &allocator, &result) == MESH_OK && result.invoked);
        assert(allocator.outstanding == 0);
        imports += result.import_faults;
        calls += result.call_faults;
    }
    printf("Polynomial allocation faults passed (%zu import and %zu route allocations).\n", imports, calls);
}

static void operation_budget_boundaries(void)
{
    for (size_t index = 0; index < ROUTE_COUNT; ++index)
        for (unsigned live = 0; live <= 1; ++live) {
            MeshConfig config = mesh_config_default();
            config.budget.work_units = SIZE_MAX;
            size_t *cap = live ? &config.budget.live_bytes : &config.budget.work_units;
            size_t low = 0, high = *cap;
            FixtureResult result;
            assert(exercise_fixture(&config, index, NULL, &result) == MESH_OK && result.invoked);
            while (high - low > 1) {
                *cap = low + (high - low) / 2;
                const MeshApiStatus s = exercise_fixture(&config, index, NULL, &result);
                if (s == MESH_OK)
                    high = *cap;
                else {
                    assert(s == MESH_BUDGET);
                    low = *cap;
                }
            }
            *cap = low;
            const MeshApiStatus s = exercise_fixture(&config, index, NULL, &result);
            if (s != MESH_BUDGET || !result.invoked)
                fprintf(stderr, "Polynomial route %zu %s cap rejected before the operation, or returned %s\n",
                        index, live ? "live" : "work", mesh_status_string(s));
            assert(s == MESH_BUDGET && result.invoked);
            *cap = high;
            assert(exercise_fixture(&config, index, NULL, &result) == MESH_OK && result.invoked);
        }
    printf("Polynomial work and live boundaries passed (%d pinned routes).\n", ROUTE_COUNT);
}

static void unit_sweep(void)
{
    const uint64_t degrees[] = {1, 9, 101, UINT64_C(1000000000001), UINT64_MAX};
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput minus_one = {.numerator = {-1, 1, &one}}, c2 = {.numerator = {1, 1, &two}},
                          c3 = {.numerator = {1, 1, &three}};
    const MeshRequest eval = {.operation_id = "polynomial.evaluate"};
    size_t charged = 0, peak = 0;
    for (size_t i = 0; i < sizeof degrees / sizeof degrees[0]; ++i) {
        MeshContext *ctx = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        const MeshPolynomialTermInput terms[] = {{0, c3}, {degrees[i], c2}};
        const MeshUnivariateInput input = {MESH_DOMAIN_Z, 2, terms};
        MeshValue *p = import(ctx, "polynomial.univariate@1", &input, sizeof input);
        MeshValue *x = import(ctx, "scalar.rational@1", &minus_one, sizeof minus_one);
        const size_t before = mesh_context_usage(ctx).charged_work;
        MeshValue *y = call(ctx, "S25.poly.evaluate.v1", &eval, p, x, NULL);
        const MeshAccounting after = mesh_context_usage(ctx);
        if (!i) {
            charged = after.charged_work - before;
            peak = after.peak_bytes;
        }
        assert(after.charged_work - before == charged && after.peak_bytes == peak);
        check(ctx, y, "1");
        mesh_value_release(x);
        mesh_value_release(p);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("Sparse polynomial unit sweep: %zu work, %zu peak bytes through UINT64_MAX degree.\n", charged,
           peak);
}

#ifndef MESH_BENCH_PROBE
static void rational_cp_collision(MeshWorkPolicy policy)
{
    MeshContextConfigV2 config = {
        .version = MESH_CONTEXT_CONFIG_V2_VERSION, .config = mesh_config_default(),
        .work_model = MESH_WORK_MODEL_V2, .work_policy = policy, .work_limit = SIZE_MAX,
    };
    MeshContext *ctx = NULL;
    assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput a = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput b = {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput c = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshPolynomialTermInput left_terms[] = {{0, a}, {1, c}};
    const MeshPolynomialTermInput right_terms[] = {{0, b}, {1, c}};
    const MeshUnivariateInput left_factor = {MESH_DOMAIN_Q, 2, left_terms};
    const MeshUnivariateInput right_factor = {MESH_DOMAIN_Q, 2, right_terms};
    const uint64_t axis = 1;
    MeshContinuousCpInput model = {MESH_DOMAIN_Q, 1, 1, &axis, &left_factor, 1, NULL, NULL};
    MeshValue *left = import(ctx, "function.continuous_cp@1", &model, sizeof model);
    model.factors = &right_factor;
    MeshValue *right = import(ctx, "function.continuous_cp@1", &model, sizeof model);
    const MeshRequest multiply = {"function.multiply", NULL, 0};
    MeshValue *product = call(ctx, "S26.cp.multiply.v1", &multiply, left, right, NULL);
    const MeshNumberInput x = NUMBER(three);
    const MeshNumericVectorInput vector = {MESH_DOMAIN_Q, 1, &axis, &x};
    MeshValue *point = import(ctx, "vector.number@1", &vector, sizeof vector);
    const MeshRequest evaluate = {"function.evaluate", NULL, 0};
    check(ctx, call(ctx, "S26.cp.evaluate.v1", &evaluate, product, point, NULL), "3/4");
    mesh_value_release(point);
    mesh_value_release(product);
    mesh_value_release(right);
    mesh_value_release(left);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}
#endif

int main(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    univariate(ctx, false);
    continuous(ctx, false);
    rational_coefficients(ctx);
    enclosed_univariate(ctx, false);
    enclosed_continuous(ctx, false);
    malformed_and_boundary(ctx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    univariate(ctx, true);
    continuous(ctx, true);
    enclosed_univariate(ctx, true);
    enclosed_continuous(ctx, true);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("Routed S25 and S26 exact and enclosed oracles passed.");
    continuous_default_budget();
    continuous_rank_zero_wide_box();
    unit_sweep();
    adjacent_caps();
    allocation_sweeps();
    operation_budget_boundaries();
#ifndef MESH_BENCH_PROBE
    rational_cp_collision(MESH_WORK_GUARANTEED);
    rational_cp_collision(MESH_WORK_INCREMENTAL);
#endif
}
