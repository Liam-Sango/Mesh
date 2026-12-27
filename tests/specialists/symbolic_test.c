#include <mesh/mesh.h>
#include <mesh/formats/symbolic.h>
#include <mesh/formats/discrete.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshValue *import_symbolic(MeshContext *ctx, const char *format, const MeshSymbolicInput *input)
{
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, format, input, sizeof *input, &value) == MESH_OK);
    return value;
}

static MeshValue *invoke(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                         const MeshValue *const *operands, size_t count, const MeshPolicy *policy)
{
    MeshValue *result = NULL;
    const MeshApiStatus status = mesh_call_specialist(ctx, implementation, request, operands, count, policy, &result);
    if (status != MESH_OK)
        fprintf(stderr, "%s %s: %s (%s), work=%zu\n", implementation, request->operation_id,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message, mesh_context_usage(ctx).charged_work);
    assert(status == MESH_OK);
    return result;
}

static MeshValue *pinned_point(MeshContext *ctx, const char *implementation, const MeshValue *value,
                               const uint64_t *point, size_t count, const MeshPolicy *policy)
{
    const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, count}};
    const MeshRequest request = {"function.evaluate", &indices, 1};
    const MeshValue *args[] = {value};
    return invoke(ctx, implementation, &request, args, 1, policy);
}

static void rejected(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                     const MeshValue *const *args, size_t count, const MeshPolicy *policy,
                     MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *result = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_call_specialist(ctx, implementation, request, args, count, policy, &result);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", implementation, mesh_status_string(expected),
                mesh_status_string(status));
    assert(status == expected && result == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static int64_t eval_point(MeshContext *ctx, const MeshValue *f, const uint64_t *point, size_t n)
{
    MeshAttr attr = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, n}};
    MeshRequest req = {"function.evaluate", &attr, 1};
    const MeshValue *in[] = {f};
    MeshValue *result = NULL;
    int64_t got = 0;
    MeshApiStatus status = mesh_call(ctx, &req, in, 1, NULL, &result);
    if (status != MESH_OK) {
        MeshValueInfo info;
        mesh_value_describe(f, &info);
        fprintf(stderr, "eval %s: %d\n", info.format_id, status);
    }
    assert(status == MESH_OK);
    assert(mesh_value_get_i64(ctx, result, &got) == MESH_OK);
    mesh_value_release(result);
    return got;
}

static int64_t eval(MeshContext *ctx, const MeshValue *f, uint64_t x, uint64_t y)
{
    const uint64_t point[] = {x, y};
    return eval_point(ctx, f, point, 2);
}

static MeshValue *call_unary(MeshContext *ctx, const MeshValue *value, const char *specialist,
                             const char *operation)
{
    const MeshRequest request = {.operation_id = operation};
    const MeshValue *inputs[] = {value};
    return invoke(ctx, specialist, &request, inputs, 1, NULL);
}

static void expect_canonical(MeshContext *ctx, const MeshValue *value, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
}

static void expect_fraction(MeshContext *ctx, MeshValue *value, int64_t numerator, int64_t denominator)
{
    int64_t a = numerator < 0 ? -numerator : numerator, b = denominator;
    while (b) {
        int64_t remainder = a % b;
        a = b;
        b = remainder;
    }
    numerator /= a;
    denominator /= a;
    char expected[64];
    if (denominator == 1)
        snprintf(expected, sizeof expected, "%" PRId64, numerator);
    else
        snprintf(expected, sizeof expected, "%" PRId64 "/%" PRId64, numerator, denominator);
    expect_canonical(ctx, value, expected);
    mesh_value_release(value);
}

static int64_t monomial_value(uint64_t point, const uint64_t *supports, const int64_t *coefficients, size_t count)
{
    int64_t value = 0;
    for (size_t i = 0; i < count; ++i)
        if ((point & supports[i]) == supports[i])
            value += coefficients[i];
    return value;
}

static int64_t character(uint64_t support, uint64_t point)
{
    int64_t sign = 1;
    for (uint64_t bits = support & point; bits; bits &= bits - 1)
        sign = -sign;
    return sign;
}

static void unpack(uint64_t word, uint64_t *point, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        point[i] = (word >> i) & 1;
}

static void rational_mixed_degree(void)
{
    enum { n = 4, points = 1 << n, terms = 5 };
    const uint64_t axis_ids[] = {2, 9, 20, 61}, supports[] = {0, 1, 6, 13, 15};
    const uint64_t other_supports[] = {0, 2, 9, 14, 15};
    const int64_t coefficients[] = {-3, 8, -6, 3, 5}, other_coefficients[] = {1, 2, 7, -5, -4};
    const uint32_t magnitudes[] = {3, 8, 6, 3, 5}, other_magnitudes[] = {1, 2, 7, 5, 4}, twelve = 12;
    MeshNumberInput numbers[terms] = {0}, other_numbers[terms] = {0};
    for (size_t i = 0; i < terms; i++) {
        const MeshIntegerInput denominator = {1, 1, &twelve};
        numbers[i] = (MeshNumberInput){{coefficients[i] < 0 ? -1 : 1, 1, &magnitudes[i]}, denominator, {0, 0}, false};
        other_numbers[i] = (MeshNumberInput){{other_coefficients[i] < 0 ? -1 : 1, 1, &other_magnitudes[i]},
                                            denominator, {0, 0}, false};
    }
    const MeshSymbolicInput input = {n, terms, axis_ids, supports, numbers, MESH_DOMAIN_Q};
    const MeshSymbolicInput other = {n, terms, axis_ids, other_supports, other_numbers, MESH_DOMAIN_Q};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *p = import_symbolic(ctx, "polynomial.boolean_sparse@1", &input);
    MeshValue *q = import_symbolic(ctx, "polynomial.boolean_sparse@1", &other);
    const MeshValue *args[] = {p, q};
    const MeshRequest add = {.operation_id = "function.add"}, multiply = {.operation_id = "function.multiply"};
    const MeshAttr axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = axis_ids[2]};
    const MeshRequest partial = {"calculus.partial", &axis, 1};
    MeshValue *sum = invoke(ctx, "S23.boolean.add.v1", &add, args, 2, NULL);
    MeshValue *product = invoke(ctx, "S23.boolean.multiply.v1", &multiply, args, 2, NULL);
    MeshValue *derivative = invoke(ctx, "S23.boolean.partial.v1", &partial, args, 1, NULL);
    MeshValue *walsh = call_unary(ctx, p, "B07.boolean.walsh.v1", "convert.walsh");
    MeshValue *roundtrip = call_unary(ctx, walsh, "B08.walsh.boolean.v1", "convert.polynomial_boolean");
    MeshValue *cp = call_unary(ctx, p, "B09.boolean.cp.v1", "convert.cp");

    const uint64_t pn[] = {1, 2, 3, 0}, pd[] = {4, 3, 4, 1};
    const MeshAttr probabilities[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pn, n}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pd, n}},
    };
    const MeshRequest mean = {"distribution.expectation", probabilities, 2};
    const uint64_t box_lo[] = {1, 0, 1, 1}, box_hi[] = {2, 6, 2, 4};
    const uint64_t bd[] = {1, 1, 1, 1};
    const MeshAttr box[] = {
        {.key = "lower_numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {box_lo, n}},
        {.key = "lower_denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bd, n}},
        {.key = "upper_numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {box_hi, n}},
        {.key = "upper_denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bd, n}},
    };
    const MeshRequest box_integral = {"calculus.box_integral", box, 4};
    int64_t dense[points], total = 0, expect = 0;
    for (uint64_t word = 0; word < points; ++word) {
        uint64_t point[n];
        unpack(word, point, n);
        const int64_t f = monomial_value(word, supports, coefficients, terms);
        const int64_t g = monomial_value(word, other_supports, other_coefficients, terms);
        const int64_t d = monomial_value(word | 4, supports, coefficients, terms) -
                          monomial_value(word & ~UINT64_C(4), supports, coefficients, terms);
        expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", p, point, n, NULL), f, 12);
        expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", sum, point, n, NULL), f + g, 12);
        expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", product, point, n, NULL), f * g, 144);
        expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", derivative, point, n, NULL), d, 12);
        expect_fraction(ctx, pinned_point(ctx, "S24.walsh.evaluate.v1", walsh, point, n, NULL), f, 12);
        expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", roundtrip, point, n, NULL), f, 12);
        expect_fraction(ctx, pinned_point(ctx, "S15", cp, point, n, NULL), f, 12);
        int64_t probability = 1;
        for (size_t i = 0; i < n; ++i)
            probability *= point[i] ? pn[i] : pd[i] - pn[i];
        expect += f * probability;
        total += f;
        dense[word] = f;
    }
    expect_fraction(ctx, invoke(ctx, "S23.boolean.expectation.v1", &mean, args, 1, NULL), expect, 12 * 4 * 3 * 4);
    expect_fraction(ctx, call_unary(ctx, cp, "S15", "function.sum"), total, 12);
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshRequest inner = {.operation_id = "function.inner_mean"};
    size_t unique = 0;
    for (uint64_t mask = 0; mask < points; ++mask) {
        const MeshSymbolicInput indic = {n, 1, axis_ids, &mask, &unit, MESH_DOMAIN_Q};
        MeshValue *basis = import_symbolic(ctx, "function.walsh@1", &indic);
        int64_t coefficient = 0;
        for (uint64_t point = 0; point < points; ++point)
            coefficient += dense[point] * character(mask, point);
        const MeshValue *inner_args[] = {walsh, basis};
        expect_fraction(ctx, invoke(ctx, "S24.walsh.inner_mean.v1", &inner, inner_args, 2, NULL), coefficient,
                        12 * points);
        unique += coefficient != 0;
        mesh_value_release(basis);
    }
    MeshValueInfo info;
    assert(mesh_value_describe(walsh, &info) == MESH_OK && info.terms_upper == unique &&
           info.domain == MESH_DOMAIN_Q && info.guarantee == MESH_PRECISION_EXACT);
    mesh_value_release(cp);
    mesh_value_release(roundtrip);
    mesh_value_release(walsh);
    mesh_value_release(derivative);
    mesh_value_release(product);
    mesh_value_release(sum);
    mesh_value_release(q);
    mesh_value_release(p);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    /* Midpoint quadrature is exact for the continuous multilinear extension.
     * Midpoint (0, 3/2, 0, 1/2) leaves the constant and no other support. */
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    p = import_symbolic(ctx, "polynomial.boolean_sparse@1", &input);
    const MeshValue *box_args[] = {p};
    expect_fraction(ctx, invoke(ctx, "S23.boolean.box_integral.v1", &box_integral, box_args, 1, NULL),
                    -3 * 2 * 3 * 2 * 3, 12);
    mesh_value_release(p);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void gf2_polynomial(void)
{
    const uint64_t axes[] = {1, 14, 23}, left_support[] = {1, 3, 7}, right_support[] = {0, 2, 4};
    const int64_t coefficients[] = {1, 1, 1};
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput values[] = {unit, unit, unit};
    const MeshSymbolicInput p = {3, 3, axes, left_support, values, MESH_DOMAIN_GF2};
    const MeshSymbolicInput q = {3, 3, axes, right_support, values, MESH_DOMAIN_GF2};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *f = import_symbolic(ctx, "polynomial.boolean_sparse@1", &p);
    MeshValue *g = import_symbolic(ctx, "polynomial.boolean_sparse@1", &q);
    const MeshValue *args[] = {f, g};
    const MeshRequest add = {.operation_id = "function.add"}, multiply = {.operation_id = "function.multiply"};
    const MeshAttr axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = axes[0]};
    const MeshRequest partial = {"calculus.partial", &axis, 1};
    MeshValue *s = invoke(ctx, "S23.boolean.add.v1", &add, args, 2, NULL);
    MeshValue *m = invoke(ctx, "S23.boolean.multiply.v1", &multiply, args, 2, NULL);
    MeshValue *d = invoke(ctx, "S23.boolean.partial.v1", &partial, args, 1, NULL);
    MeshValue *routed[3] = {0};
    assert(mesh_call(ctx, &add, args, 2, NULL, &routed[0]) == MESH_OK);
    assert(mesh_call(ctx, &multiply, args, 2, NULL, &routed[1]) == MESH_OK);
    assert(mesh_call(ctx, &partial, args, 1, NULL, &routed[2]) == MESH_OK);
    for (uint64_t word = 0; word < 8; ++word) {
        uint64_t point[3];
        unpack(word, point, 3);
        const int64_t a = monomial_value(word, left_support, coefficients, 3) & 1;
        const int64_t b = monomial_value(word, right_support, coefficients, 3) & 1;
        const int64_t deriv = (monomial_value(word | 1, left_support, coefficients, 3) +
                               monomial_value(word & ~UINT64_C(1), left_support, coefficients, 3)) & 1;
        const MeshValue *models[] = {f, s, m, d};
        const int64_t expected[] = {a, a ^ b, a & b, deriv};
        for (size_t i = 0; i < 4; ++i) {
            MeshValue *value = pinned_point(ctx, "S23.boolean.evaluate.v1", models[i], point, 3, NULL);
            int64_t got;
            assert(mesh_value_get_i64(ctx, value, &got) == MESH_OK && got == expected[i]);
            mesh_value_release(value);
        }
        for (size_t i = 0; i < 3; ++i)
            assert(eval_point(ctx, routed[i], point, 3) == expected[i + 1]);
    }
    puts("registration_oracle S23.boolean.evaluate.v1 inputs=2 domain=2 case=gf2-truth-tables checks=32");
    puts("registration_oracle S23.boolean.add.v1 inputs=2,2 domain=2 case=gf2-truth-tables checks=8");
    puts("registration_oracle S23.boolean.multiply.v1 inputs=2,2 domain=2 case=gf2-truth-tables checks=8");
    puts("registration_oracle S23.boolean.partial.v1 inputs=2 domain=2 case=gf2-truth-tables checks=8");
    const MeshRequest walsh = {.operation_id = "convert.walsh"}, cp = {.operation_id = "convert.cp"};
    rejected(ctx, "B07.boolean.walsh.v1", &walsh, args, 1, NULL, f, MESH_NO_ROUTE);
    rejected(ctx, "B09.boolean.cp.v1", &cp, args, 1, NULL, f, MESH_NO_ROUTE);
    for (size_t i = 0; i < 3; ++i)
        mesh_value_release(routed[i]);
    mesh_value_release(d);
    mesh_value_release(m);
    mesh_value_release(s);
    mesh_value_release(g);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void sparse_expectation_bound(void)
{
    enum { axis_count = 128 };
    uint64_t axes[axis_count], numerators[axis_count], denominators[axis_count];
    for (size_t i = 0; i < axis_count; i++) {
        axes[i] = i * 2;
        numerators[i] = 1;
        denominators[i] = 2;
    }
    const uint64_t support[] = {0, UINT64_C(1) << 63};
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshSymbolicInput model = {axis_count, 1, axes, support, &unit, MESH_DOMAIN_Z};
    const MeshAttr attrs[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {numerators, axis_count}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {denominators, axis_count}},
    };
    const MeshRequest request = {"distribution.expectation", attrs, 2};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *polynomial = import_symbolic(ctx, "polynomial.boolean_sparse@1", &model);
    const MeshValue *args[] = {polynomial};
    expect_fraction(ctx, invoke(ctx, "S23.boolean.expectation.v1", &request, args, 1, NULL), 1, 2);
    denominators[0] = 0;
    rejected(ctx, "S23.boolean.expectation.v1", &request, args, 1, NULL, polynomial, MESH_INVALID);
    denominators[0] = 1;
    numerators[0] = 2;
    rejected(ctx, "S23.boolean.expectation.v1", &request, args, 1, NULL, polynomial, MESH_INVALID);
    mesh_value_release(polynomial);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void walsh_inner_bound(void)
{
    enum { n = 8, terms = 1 << n };
    const uint64_t axes[] = {2, 4, 6, 8, 10, 12, 14, 16};
    const uint32_t magnitude = 255;
    uint64_t supports[terms];
    MeshNumberInput coefficients[terms];
    for (size_t i = 0; i < terms; ++i) {
        supports[i] = i;
        coefficients[i] = (MeshNumberInput){.numerator = {1, 1, &magnitude}};
    }
    const MeshSymbolicInput complete = {n, terms, axes, supports, coefficients, MESH_DOMAIN_Z};
    const MeshSymbolicInput last = {n, 1, axes, supports + terms - 1, coefficients, MESH_DOMAIN_Z};
    const MeshRequest request = {.operation_id = "function.inner_mean"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *all = import_symbolic(ctx, "function.walsh@1", &complete);
    MeshValue *one = import_symbolic(ctx, "function.walsh@1", &last);
    const MeshValue *args[] = {all, all};
    expect_fraction(ctx, invoke(ctx, "S24.walsh.inner_mean.v1", &request, args, 2, NULL), terms * 255 * 255, 1);
    args[0] = one;
    args[1] = one;
    size_t before = mesh_context_usage(ctx).charged_work;
    MeshValue *scalar = invoke(ctx, "S24.walsh.inner_mean.v1", &request, args, 2, NULL);
    const size_t short_charge = mesh_context_usage(ctx).charged_work - before;
    expect_fraction(ctx, scalar, 255 * 255, 1);
    args[1] = all;
    before = mesh_context_usage(ctx).charged_work;
    scalar = invoke(ctx, "S24.walsh.inner_mean.v1", &request, args, 2, NULL);
    const size_t long_charge = mesh_context_usage(ctx).charged_work - before;
    expect_fraction(ctx, scalar, 255 * 255, 1);
    assert(long_charge > short_charge);
    mesh_value_release(one);
    mesh_value_release(all);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    for (size_t cap = 29; cap <= 30; ++cap) {
        config.budget.max_coefficient_bits = cap;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        all = import_symbolic(ctx, "function.walsh@1", &complete);
        const MeshValue *pair[] = {all, all};
        if (cap == 29)
            rejected(ctx, "S24.walsh.inner_mean.v1", &request, pair, 2, NULL, all, MESH_BUDGET);
        else
            expect_fraction(ctx, invoke(ctx, "S24.walsh.inner_mean.v1", &request, pair, 2, NULL), terms * 255 * 255, 1);
        mesh_value_release(all);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void encloses(MeshContext *ctx, const MeshValue *value, double expected)
{
    MeshInterval bounds;
    assert(mesh_value_get_interval(ctx, value, &bounds) == MESH_OK);
    assert(bounds.lower <= expected && expected <= bounds.upper);
}

static void interval_walsh(void)
{
    enum { n = 3, points = 1 << n, terms = 4 };
    const uint64_t axes[] = {4, 7, 11}, supports[] = {0, 1, 6, 7};
    const double lower[] = {-1, 0.5, -1.5, 2}, upper[] = {-0.5, 1, -1, 2.5};
    MeshNumberInput values[terms] = {0};
    for (size_t i = 0; i < terms; ++i)
        values[i].interval = (MeshInterval){lower[i], upper[i]};
    const MeshSymbolicInput model = {n, terms, axes, supports, values, MESH_DOMAIN_INTERVAL};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *f = import_symbolic(ctx, "function.walsh@1", &model);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshValue *args[] = {f, f};
    const MeshRequest multiply = {.operation_id = "function.multiply"};
    const MeshRequest sum = {.operation_id = "function.sum"};
    const MeshRequest inner = {.operation_id = "function.inner_mean"};
    const MeshRequest laplacian = {.operation_id = "spectral.hypercube_laplacian"};
    MeshAttr rho[] = {{.key = "numerator", .kind = MESH_ATTR_I64, .as.i64 = -1},
                     {.key = "denominator", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    const MeshRequest noise = {"spectral.noise", rho, 2};
    MeshValue *square = invoke(ctx, "S24.walsh.multiply.v1", &multiply, args, 2, &policy);
    MeshValue *total = invoke(ctx, "S24.walsh.sum.v1", &sum, args, 1, &policy);
    MeshValue *energy = invoke(ctx, "S24.walsh.inner_mean.v1", &inner, args, 2, &policy);
    MeshValue *lap = invoke(ctx, "S24.walsh.laplacian.v1", &laplacian, args, 1, &policy);
    MeshValue *smoothed = invoke(ctx, "S24.walsh.noise.v1", &noise, args, 1, &policy);
    const uint64_t input_axes[] = {2, 13}, matrix[] = {1, 2, 3}, bias = 5;
    const MeshAffineGF2Input affine = {3, 2, input_axes, axes, matrix, &bias};
    MeshValue *map = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &map) == MESH_OK);
    const MeshRequest pull = {.operation_id = "function.pullback"};
    const MeshValue *pull_args[] = {f, map};
    MeshValue *pulled = invoke(ctx, "S24.walsh.pullback.v1", &pull, pull_args, 2, &policy);
    mesh_value_release(map);

    double dense[1 << terms][points];
    for (unsigned corner = 0; corner < (1 << terms); ++corner) {
        double all = 0, squared = 0;
        for (uint64_t word = 0; word < points; ++word) {
            double direct = 0;
            for (size_t i = 0; i < terms; ++i)
                direct += ((corner & (1u << i)) ? upper[i] : lower[i]) * character(supports[i], word);
            dense[corner][word] = direct;
            all += direct;
            squared += direct * direct;
        }
        encloses(ctx, total, all);
        encloses(ctx, energy, squared / points);
    }
    for (uint64_t word = 0; word < points; ++word) {
        uint64_t point[n];
        unpack(word, point, n);
        MeshValue *value = pinned_point(ctx, "S24.walsh.evaluate.v1", f, point, n, &policy);
        MeshValue *product = pinned_point(ctx, "S24.walsh.evaluate.v1", square, point, n, &policy);
        MeshValue *lap_at = pinned_point(ctx, "S24.walsh.evaluate.v1", lap, point, n, &policy);
        MeshValue *noise_at = pinned_point(ctx, "S24.walsh.evaluate.v1", smoothed, point, n, &policy);
        for (unsigned corner = 0; corner < (1 << terms); ++corner) {
            const double d = dense[corner][word];
            double diff = 0, noise_sum = 0;
            for (size_t axis = 0; axis < n; ++axis)
                diff += d - dense[corner][word ^ (UINT64_C(1) << axis)];
            for (uint64_t other = 0; other < points; ++other) {
                unsigned numerator = 1;
                for (size_t axis = 0; axis < n; ++axis)
                    numerator *= ((word ^ other) & (UINT64_C(1) << axis)) ? 3u : 1u;
                noise_sum += numerator * dense[corner][other];
            }
            encloses(ctx, value, d);
            encloses(ctx, product, d * d);
            encloses(ctx, lap_at, diff);
            encloses(ctx, noise_at, noise_sum / 64);
        }
        mesh_value_release(noise_at);
        mesh_value_release(lap_at);
        mesh_value_release(product);
        mesh_value_release(value);
    }
    for (uint64_t word = 0; word < 4; ++word) {
        uint64_t point[2];
        unpack(word, point, 2);
        const uint64_t output = (point[0] ^ 1) | (point[1] << 1) | ((point[0] ^ point[1] ^ 1) << 2);
        MeshValue *value = pinned_point(ctx, "S24.walsh.evaluate.v1", pulled, point, 2, &policy);
        for (unsigned corner = 0; corner < (1 << terms); ++corner)
            encloses(ctx, value, dense[corner][output]);
        mesh_value_release(value);
    }
    puts("registration_oracle S24.walsh.evaluate.v1 inputs=7 domain=7 case=dyadic-coefficient-corners checks=576");
    puts("registration_oracle S24.walsh.multiply.v1 inputs=7,7 domain=7 case=dyadic-coefficient-corners checks=128");
    puts("registration_oracle S24.walsh.laplacian.v1 inputs=7 domain=7 case=dyadic-coefficient-corners checks=128");
    puts("registration_oracle S24.walsh.noise.v1 inputs=7 domain=7 case=dyadic-coefficient-corners checks=128");
    puts("registration_oracle S24.walsh.pullback.v1 inputs=7,2 domain=7 case=dyadic-coefficient-corners checks=64");
    puts("registration_oracle S24.walsh.sum.v1 inputs=7 domain=7 case=dyadic-coefficient-corners checks=16");
    puts("registration_oracle S24.walsh.inner_mean.v1 inputs=7,7 domain=7 case=dyadic-coefficient-corners checks=16");
    const MeshRequest inverse = {.operation_id = "spectral.hypercube_inverse"};
    const MeshRequest to_poly = {.operation_id = "convert.polynomial_boolean"};
    rejected(ctx, "S24.walsh.inverse.v1", &inverse, args, 1, &policy, f, MESH_NO_ROUTE);
    rejected(ctx, "B08.walsh.boolean.v1", &to_poly, args, 1, &policy, f, MESH_NO_ROUTE);
    rejected(ctx, "S24.walsh.noise.v1", &noise, args, 1, NULL, f, MESH_GUARANTEE);
    rho[1].as.u64 = 0;
    rejected(ctx, "S24.walsh.noise.v1", &noise, args, 1, &policy, f, MESH_INVALID);
    rho[1].as.u64 = 2;
    rho[0].as.i64 = INT64_MIN;
    rejected(ctx, "S24.walsh.noise.v1", &noise, args, 1, &policy, f, MESH_INVALID);
    const int rounding = fegetround();
    if (rounding != -1 && fesetround(FE_UPWARD) == 0) {
        MeshValue *result = f;
        const MeshApiStatus status = mesh_call_specialist(ctx, "S24.walsh.sum.v1", &sum, args, 1, &policy, &result);
        assert(fesetround(rounding) == 0);
        assert((status == MESH_GUARANTEE || status == MESH_NO_ROUTE) && result == f);
    }
    mesh_value_release(pulled);
    mesh_value_release(smoothed);
    mesh_value_release(lap);
    mesh_value_release(energy);
    mesh_value_release(total);
    mesh_value_release(square);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void rational_inverse_and_conversion(void)
{
    const uint64_t axes[] = {4, 7, 11}, masks[] = {1, 6, 7};
    const uint32_t two = 2, three = 3, five = 5, six = 6, seven = 7;
    /* Input coefficients equal the dense Laplacian of the solution below. */
    const MeshNumberInput coefficients[] = {
        {.numerator = {1, 1, &two}, .denominator = {1, 1, &three}},
        {.numerator = {-1, 1, &three}, .denominator = {1, 1, &five}},
        {.numerator = {1, 1, &six}, .denominator = {1, 1, &seven}},
    };
    const MeshSymbolicInput input = {3, 3, axes, masks, coefficients, MESH_DOMAIN_Q};
    const MeshSymbolicInput constant = {3, 1, axes, &(const uint64_t){0}, coefficients, MESH_DOMAIN_Q};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *source = import_symbolic(ctx, "function.walsh@1", &input);
    MeshValue *dc = import_symbolic(ctx, "function.walsh@1", &constant);
    const MeshRequest inverse = {.operation_id = "spectral.hypercube_inverse"};
    const MeshValue *args[] = {dc};
    rejected(ctx, "S24.walsh.inverse.v1", &inverse, args, 1, NULL, dc, MESH_GUARANTEE);
    MeshValue *solution = call_unary(ctx, source, "S24.walsh.inverse.v1", "spectral.hypercube_inverse");
    MeshValue *polynomial = call_unary(ctx, source, "B08.walsh.boolean.v1", "convert.polynomial_boolean");
    mesh_value_release(source);
    for (uint64_t word = 0; word < 8; ++word) {
        uint64_t point[3];
        unpack(word, point, 3);
        const int64_t original = 70 * character(masks[0], word) - 63 * character(masks[1], word) +
                                 90 * character(masks[2], word);
        const int64_t solved = 140 * character(masks[0], word) - 63 * character(masks[1], word) +
                               60 * character(masks[2], word);
        expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", polynomial, point, 3, NULL), original, 105);
        expect_fraction(ctx, pinned_point(ctx, "S24.walsh.evaluate.v1", solution, point, 3, NULL), solved, 420);
    }
    mesh_value_release(polynomial);
    mesh_value_release(solution);
    mesh_value_release(dc);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void multiword_bridges_and_malformed(void)
{
    enum { n = 65, terms = 4 };
    uint64_t axes[n];
    for (size_t i = 0; i < n; ++i)
        axes[i] = i * 3 + 1;
    uint64_t supports[] = {0, 0, 0, 1, 1, 0, UINT64_C(1) << 63, 1};
    const uint32_t one = 1;
    const MeshNumberInput plus = {.numerator = {1, 1, &one}}, minus = {.numerator = {-1, 1, &one}};
    MeshNumberInput coefficients[] = {minus, plus, plus, minus};
    const MeshSymbolicInput input = {n, terms, axes, supports, coefficients, MESH_DOMAIN_Z};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *source = import_symbolic(ctx, "polynomial.boolean_sparse@1", &input);
    MeshValue *walsh = call_unary(ctx, source, "B07.boolean.walsh.v1", "convert.walsh");
    MeshValue *roundtrip = call_unary(ctx, walsh, "B08.walsh.boolean.v1", "convert.polynomial_boolean");
    MeshValue *cp = call_unary(ctx, source, "B09.boolean.cp.v1", "convert.cp");

    /* Mutations to caller storage must not alter the imported operands or their derived values. */
    axes[0] = 0;
    supports[7] = 0;
    coefficients[0] = plus;
    for (uint64_t i = 0; i < 8; ++i) {
        uint64_t point[n] = {0};
        point[0] = i & 1;
        point[63] = (i >> 1) & 1;
        point[64] = (i >> 2) & 1;
        const int64_t expected = -1 + (int64_t)point[64] + (int64_t)point[0] - (int64_t)(point[63] * point[64]);
        expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", source, point, n, NULL), expected, 1);
        expect_fraction(ctx, pinned_point(ctx, "S24.walsh.evaluate.v1", walsh, point, n, NULL), expected, 1);
        expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", roundtrip, point, n, NULL), expected, 1);
        /* One CP evaluation exercises bit 64 while staying under the cumulative i386 work cap. */
        if (i == 4)
            expect_fraction(ctx, pinned_point(ctx, "S15", cp, point, n, NULL), expected, 1);
    }
    MeshValue *untouched = source;
    const size_t live = mesh_context_usage(ctx).live_bytes;
    axes[0] = axes[1];
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &input, sizeof input, &untouched) == MESH_INVALID);
    axes[0] = 1;
    supports[7] = 2;
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &input, sizeof input, &untouched) == MESH_INVALID);
    assert(mesh_value_import(ctx, "function.walsh@1", &input, sizeof input, &untouched) == MESH_INVALID);
    supports[7] = 1;
    coefficients[2] = (MeshNumberInput){0};
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &input, sizeof input, &untouched) == MESH_INVALID);
    coefficients[2] = plus;
    MeshSymbolicInput oversized = input;
    oversized.axis_count = SIZE_MAX;
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &oversized, sizeof oversized, &untouched) == MESH_RANGE);
    assert(untouched == source && mesh_context_usage(ctx).live_bytes == live);

    uint64_t bad_point[n] = {0};
    bad_point[64] = 2;
    MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bad_point, n}};
    const MeshRequest evaluate = {"function.evaluate", &indices, 1};
    const MeshValue *only[] = {source};
    rejected(ctx, "S23.boolean.evaluate.v1", &evaluate, only, 1, NULL, source, MESH_INVALID);
    bad_point[64] = 0;
    indices.as.u64_list.length = n - 1;
    rejected(ctx, "S23.boolean.evaluate.v1", &evaluate, only, 1, NULL, source, MESH_INVALID);
    const MeshAttr missing = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX};
    const MeshRequest partial = {"calculus.partial", &missing, 1};
    rejected(ctx, "S23.boolean.partial.v1", &partial, only, 1, NULL, source, MESH_INVALID);
    MeshContext *foreign_ctx = NULL;
    assert(mesh_context_create(NULL, &foreign_ctx) == MESH_OK);
    MeshValue *foreign = import_symbolic(foreign_ctx, "polynomial.boolean_sparse@1", &input);
    const MeshValue *mixed[] = {source, foreign};
    const MeshRequest add = {.operation_id = "function.add"};
    rejected(ctx, "S23.boolean.add.v1", &add, mixed, 2, NULL, source, MESH_INVALID);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(foreign_ctx) == MESH_OK);
    mesh_value_release(cp);
    mesh_value_release(roundtrip);
    mesh_value_release(walsh);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void wide_bridge_caps(void)
{
    const uint64_t axes[] = {0, 1, 2}, full = 7, point[] = {1, 1, 1};
    const uint32_t three = 3, numerator[] = {3, 0, 1};
    const MeshNumberInput coeff = {.numerator = {1, 3, numerator}, .denominator = {1, 1, &three}};
    const MeshSymbolicInput input = {3, 1, axes, &full, &coeff, MESH_DOMAIN_Q};
    for (size_t direction = 0; direction < 2; ++direction) {
        const char *format = direction ? "function.walsh@1" : "polynomial.boolean_sparse@1";
        const char *implementation = direction ? "B08.walsh.boolean.v1" : "B07.boolean.walsh.v1";
        const MeshRequest request = {.operation_id = direction ? "convert.polynomial_boolean" : "convert.walsh"};
        for (size_t cap = 67; cap <= 68; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.work_units = SIZE_MAX;
            config.budget.max_coefficient_bits = cap;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *source = import_symbolic(ctx, format, &input);
            const MeshValue *args[] = {source};
            if (cap == 67) {
                rejected(ctx, implementation, &request, args, 1, NULL, source, MESH_BUDGET);
            } else {
                MeshValue *result = invoke(ctx, implementation, &request, args, 1, NULL);
                MeshValueInfo info;
                assert(mesh_value_describe(result, &info) == MESH_OK && info.terms_upper == 8 &&
                       info.coefficient_bits_upper >= 65 && info.coefficient_bits_upper <= cap);
                mesh_value_release(result);
            }
            mesh_value_release(source);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
        MeshContext *ctx = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        MeshValue *source = import_symbolic(ctx, format, &input);
        MeshValue *result = call_unary(ctx, source, implementation, request.operation_id);
        const char *evaluator = direction ? "S23.boolean.evaluate.v1" : "S24.walsh.evaluate.v1";
        MeshValue *scalar = pinned_point(ctx, evaluator, result, point, 3, NULL);
        expect_canonical(ctx, scalar, direction ? "-18446744073709551619/3" : "18446744073709551619/3");
        mesh_value_release(scalar);
        mesh_value_release(result);
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

/* The wide fixture shares the numerator 2^64+1. Multiply that value in
 * decimal limbs after reducing the small fraction from the dense oracle. */
static void expect_wide_bridge_value(MeshContext *ctx, MeshValue *value, int64_t numerator, uint64_t denominator)
{
    if (!numerator) {
        expect_canonical(ctx, value, "0");
        mesh_value_release(value);
        return;
    }
    uint64_t magnitude = (uint64_t)(numerator < 0 ? -numerator : numerator);
    uint64_t a = magnitude, b = denominator;
    while (b) {
        const uint64_t remainder = a % b;
        a = b;
        b = remainder;
    }
    magnitude /= a;
    denominator /= a;
    const uint64_t base = 1000000000;
    const uint64_t lo = 709551617 * magnitude, mid = 446744073 * magnitude + lo / base;
    const uint64_t hi = 18 * magnitude + mid / base;
    char expected[96];
    const int length = snprintf(expected, sizeof expected, "%s%" PRIu64 "%09" PRIu64 "%09" PRIu64,
                                numerator < 0 ? "-" : "", hi, mid % base, lo % base);
    assert(length > 0 && (size_t)length < sizeof expected);
    if (denominator != 1)
        snprintf(expected + length, sizeof expected - (size_t)length, "/%" PRIu64, denominator);
    expect_canonical(ctx, value, expected);
    mesh_value_release(value);
}

enum { BRIDGE_WIDE_AXES = 130, BRIDGE_ACTIVE_POINTS = 64, BRIDGE_CANDIDATES = 70 };

static void check_wide_bridge_outputs(MeshContext *ctx, const MeshValue *value, size_t bridge, const uint64_t *ids)
{
    const size_t active[] = {1, 63, 65, 127, 128, 129};
    const uint64_t reduced_supports[] = {32, 5, 63};
    const int64_t scaled[] = {35, -21, 15};
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshRequest inner = {.operation_id = "function.inner_mean"};
    for (uint64_t x = 0; x < BRIDGE_ACTIVE_POINTS; ++x) {
        if (!bridge) {
            int64_t expected = 0;
            for (uint64_t y = 0; y < BRIDGE_ACTIVE_POINTS; ++y)
                expected += monomial_value(y, reduced_supports, scaled, 3) * character(x, y);
            uint64_t mask[3] = {0};
            for (size_t i = 0; i < sizeof active / sizeof *active; ++i)
                mask[active[i] / 64] |= ((x >> i) & 1u) << (active[i] % 64);
            const MeshSymbolicInput basis = {BRIDGE_WIDE_AXES, 1, ids, mask, &unit, MESH_DOMAIN_Q};
            MeshValue *basis_value = import_symbolic(ctx, "function.walsh@1", &basis);
            const MeshValue *args[] = {value, basis_value};
            MeshValue *answer = invoke(ctx, "S24.walsh.inner_mean.v1", &inner, args, 2, NULL);
            expect_wide_bridge_value(ctx, answer, expected, 105 * BRIDGE_ACTIVE_POINTS);
            mesh_value_release(basis_value);
        } else {
            uint64_t point[BRIDGE_WIDE_AXES] = {0};
            for (size_t i = 0; i < sizeof active / sizeof *active; ++i)
                point[active[i]] = (x >> i) & 1u;
            const int64_t signs[] = {1, -1, 1};
            const int64_t expected = bridge == 1 ? character(32, x) - character(5, x) + character(63, x) :
                monomial_value(x, reduced_supports, signs, 3);
            const char *pin = bridge == 1 ? "S23.boolean.evaluate.v1" : "S15.cp.evaluate.v1";
            expect_wide_bridge_value(ctx, pinned_point(ctx, pin, value, point, BRIDGE_WIDE_AXES, NULL), expected, 1);
        }
    }
    if (bridge == 2) {
        /* Sum the three monomials with multiplicities 2^129, 2^128 and 2^124. */
        MeshValue *total = call_unary(ctx, value, "S15.cp.sum.v1", "function.sum");
        expect_canonical(ctx, total, "6669420593848348311937076277011642684538588180139290394624");
        mesh_value_release(total);
    }
}

static void check_wide_symbolic_bridges(void)
{
    uint64_t ids[BRIDGE_WIDE_AXES];
    for (size_t i = 0; i < BRIDGE_WIDE_AXES; ++i)
        ids[i] = 3 * i + 7;
    const uint64_t high = UINT64_C(1) << 63;
    const uint64_t supports[] = {0, 0, 2, 2, 2, 0, high | 2, high | 2, 3};
    const uint32_t magnitude[] = {1, 0, 1}, divisors[] = {3, 5, 7};
    const char *const pins[] = {"B07.boolean.walsh.v1", "B08.walsh.boolean.v1", "B09.boolean.cp.v1"};
    const char *const targets[] = {"function.walsh@1", "polynomial.boolean_sparse@1", "function.cp@1"};
    const MeshRequest requests[] = {{"convert.walsh", NULL, 0}, {"convert.polynomial_boolean", NULL, 0},
                                    {"convert.cp", NULL, 0}};
    for (size_t bridge = 0; bridge < 3; ++bridge) {
        MeshNumberInput coefficients[3] = {0};
        for (size_t i = 0; i < 3; ++i) {
            coefficients[i].numerator = (MeshIntegerInput){i == 1 ? -1 : 1, 3, magnitude};
            if (!bridge)
                coefficients[i].denominator = (MeshIntegerInput){1, 1, &divisors[i]};
        }
        const MeshSymbolicInput input = {BRIDGE_WIDE_AXES, 3, ids, supports, coefficients,
                                           bridge ? MESH_DOMAIN_Z : MESH_DOMAIN_Q};
        const char *format = bridge == 1 ? "function.walsh@1" : "polynomial.boolean_sparse@1";
        for (size_t trial = 0; trial < 3; ++trial) {
            MeshConfig config = mesh_config_default();
            config.budget.work_units = SIZE_MAX;
            if (bridge == 2)
                config.budget.max_rank = trial ? 3 : 2;
            else
                config.budget.max_terms = BRIDGE_CANDIDATES - (trial == 0);
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *source = import_symbolic(ctx, format, &input), *out = source;
            const MeshValue *args[] = {source};
            MeshPolicy policy = mesh_policy_default();
            policy.result_format = targets[bridge];
            if (!trial) {
                rejected(ctx, pins[bridge], &requests[bridge], args, 1, &policy, source, MESH_BUDGET);
            } else {
                if (trial == 1)
                    out = invoke(ctx, pins[bridge], &requests[bridge], args, 1, &policy);
                else
                    assert(mesh_call(ctx, &requests[bridge], args, 1, &policy, &out) == MESH_OK);
                MeshValueInfo info;
                assert(mesh_value_describe(out, &info) == MESH_OK);
                assert(info.coefficient_bits_upper >= 65 && info.logical_axis_count == BRIDGE_WIDE_AXES);
                if (bridge == 2)
                    assert(info.rank_upper == 3);
                else
                    assert(info.terms_upper == BRIDGE_ACTIVE_POINTS - (bridge == 1 ? 3u : 0u));
                mesh_value_release(source);
                source = NULL;
                check_wide_bridge_outputs(ctx, out, bridge, ids);
                mesh_value_release(out);
            }
            mesh_value_release(source);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
    puts("Wide B07-B09 checks passed all 384 observations, two totals and adjacent candidate/rank caps.");
}

static void check_bridge_candidate_replay(void)
{
    const uint64_t ids[] = {1, 3, 6, 10};
    uint64_t supports[] = {8, 14};
    const uint32_t one = 1;
    const MeshNumberInput coefficients[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &one}}};
    const MeshSymbolicInput input = {4, 2, ids, supports, coefficients, MESH_DOMAIN_Z};
    const MeshRequest convert = {.operation_id = "convert.walsh"};
    MeshPolicy policy = mesh_policy_default();
    policy.result_format = "function.walsh@1";
    MeshConfig config = mesh_config_default();
    config.budget.max_terms = 10;
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, output;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *source = import_symbolic(ctx, "polynomial.boolean_sparse@1", &input);
    const MeshValue *args[] = {source};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, &convert, &slot, 1, &output) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, args, 1, &policy, &plan) == MESH_OK);
    const uint64_t origin[4] = {0};
    MeshValue *answer = NULL;
    assert(mesh_plan_run(ctx, plan, args, 1, &answer, 1) == MESH_OK);
    expect_fraction(ctx, pinned_point(ctx, "S24.walsh.evaluate.v1", answer, origin, 4, NULL), 0, 1);
    mesh_value_release(answer);

    supports[0] = 0;
    MeshValue *substitute = import_symbolic(ctx, "polynomial.boolean_sparse@1", &input);
    args[0] = substitute;
    answer = NULL;
    assert(mesh_plan_run(ctx, plan, args, 1, &answer, 1) == MESH_OK);
    expect_fraction(ctx, pinned_point(ctx, "S24.walsh.evaluate.v1", answer, origin, 4, NULL), 1, 1);
    mesh_value_release(answer);
    mesh_value_release(substitute);

    supports[0] = 3;
    substitute = import_symbolic(ctx, "polynomial.boolean_sparse@1", &input);
    args[0] = substitute;
    answer = source;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_plan_run(ctx, plan, args, 1, &answer, 1) == MESH_STALE_PLAN && answer == source);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    mesh_value_release(substitute);
    mesh_value_release(source);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

typedef struct {
    size_t calls, stop, live;
} SymbolicFault;

static void *fault_alloc(void *user, size_t bytes)
{
    SymbolicFault *fault = user;
    if (++fault->calls == fault->stop)
        return NULL;
    void *ptr = malloc(bytes);
    assert(ptr != NULL);
    ++fault->live;
    return ptr;
}

static void *fault_realloc(void *user, void *ptr, size_t bytes)
{
    if (!ptr)
        return fault_alloc(user, bytes);
    SymbolicFault *fault = user;
    if (++fault->calls == fault->stop)
        return NULL;
    void *updated = realloc(ptr, bytes);
    assert(updated != NULL);
    return updated;
}

static void fault_free(void *user, void *ptr)
{
    SymbolicFault *fault = user;
    assert(ptr && fault->live);
    --fault->live;
    free(ptr);
}

static size_t fault_route(const char *implementation, const MeshRequest *request, const char *format,
                          const MeshSymbolicInput *input, size_t count)
{
    SymbolicFault fault = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&fault, fault_alloc, fault_realloc, fault_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *source = import_symbolic(ctx, format, input);
    const MeshValue *args[] = {source, source};
    const size_t start = fault.calls, live = fault.live;
    MeshValue *result = invoke(ctx, implementation, request, args, count, NULL);
    const size_t allocations = fault.calls - start;
    mesh_value_release(result);
    assert(fault.live == live && allocations > 0);
    for (size_t fault_index = 1; fault_index <= allocations; ++fault_index) {
        fault.stop = fault.calls + fault_index;
        const size_t work = mesh_context_usage(ctx).charged_work;
        rejected(ctx, implementation, request, args, count, NULL, source, MESH_NOMEM);
        assert(fault.calls >= fault.stop && fault.live == live && mesh_context_usage(ctx).charged_work > work);
        fault.stop = 0;
    }
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK && fault.live == 0);
    return allocations;
}

static void symbolic_fault_sweeps(void)
{
    const uint64_t axes[] = {17, 19, 31}, supports[] = {1, 7};
    const uint32_t three = 3, five = 5, wide[] = {5, 7, 1};
    const MeshNumberInput coefficients[] = {
        {.numerator = {1, 1, &three}, .denominator = {1, 1, &five}},
        {.numerator = {-1, 3, wide}, .denominator = {1, 1, &three}},
    };
    const MeshSymbolicInput input = {3, 2, axes, supports, coefficients, MESH_DOMAIN_Q};
    const char *poly = "polynomial.boolean_sparse@1", *walsh = "function.walsh@1";
    const MeshRequest forward = {.operation_id = "convert.walsh"};
    const MeshRequest reverse = {.operation_id = "convert.polynomial_boolean"};
    const MeshRequest cp = {.operation_id = "convert.cp"};
    const uint64_t pn[] = {1, 1, 1}, pd[] = {2, 3, 4};
    const MeshAttr attrs[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pn, 3}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pd, 3}},
    };
    const MeshRequest expectation = {"distribution.expectation", attrs, 2};
    const MeshRequest inner = {.operation_id = "function.inner_mean"};
    size_t faults = fault_route("B07.boolean.walsh.v1", &forward, poly, &input, 1);
    faults += fault_route("B08.walsh.boolean.v1", &reverse, walsh, &input, 1);
    faults += fault_route("B09.boolean.cp.v1", &cp, poly, &input, 1);
    faults += fault_route("S23.boolean.expectation.v1", &expectation, poly, &input, 1);
    faults += fault_route("S24.walsh.inner_mean.v1", &inner, walsh, &input, 2);
    printf("Boolean and Walsh allocation faults passed (%zu across five routes).\n", faults);
}

static void check_signed_conversions(void)
{
    const uint64_t ids[] = {2, 8, 41}, masks[] = {0, 1, 2, 3, 6, 7};
    const int64_t signed_coefficients[] = {-3, 4, -2, 2, 4, -4};
    const uint32_t magnitude[] = {3, 4, 2, 2, 4, 4};
    MeshNumberInput coefficients[6] = {0};
    for (size_t i = 0; i < 6; ++i)
        coefficients[i].numerator = (MeshIntegerInput){signed_coefficients[i] < 0 ? -1 : 1, 1, &magnitude[i]};
    const MeshSymbolicInput input = {3, 6, ids, masks, coefficients, MESH_DOMAIN_Z};
    MeshContext *ctx = NULL;
    MeshValue *polynomial = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &input, sizeof input, &polynomial) == MESH_OK);
    MeshValue *walsh = call_unary(ctx, polynomial, "B07.boolean.walsh.v1", "convert.walsh");
    MeshValue *roundtrip = call_unary(ctx, walsh, "B08.walsh.boolean.v1", "convert.polynomial_boolean");
    MeshValue *cp = call_unary(ctx, polynomial, "B09.boolean.cp.v1", "convert.cp");
    MeshValueInfo info;
    assert(mesh_value_describe(walsh, &info) == MESH_OK);
    assert(info.domain == MESH_DOMAIN_Q && info.guarantee == MESH_PRECISION_EXACT && info.terms_upper == 6);
    assert(mesh_value_describe(roundtrip, &info) == MESH_OK && info.terms_upper == 6);
    assert(mesh_value_describe(cp, &info) == MESH_OK && info.rank_upper == 6);
    int64_t dense_total = 0;
    for (uint64_t x = 0; x < 8; ++x) {
        int64_t expected = 0;
        for (size_t i = 0; i < 6; ++i)
            if ((x & masks[i]) == masks[i]) expected += signed_coefficients[i];
        const uint64_t point[] = {x & 1u, (x >> 1) & 1u, x >> 2};
        assert(eval_point(ctx, walsh, point, 3) == expected);
        assert(eval_point(ctx, roundtrip, point, 3) == expected);
        assert(eval_point(ctx, cp, point, 3) == expected);
        dense_total += expected;
    }
    assert(dense_total == -8);
    MeshValue *sum = call_unary(ctx, cp, "S15", "function.sum");
    int64_t got;
    assert(mesh_value_get_i64(ctx, sum, &got) == MESH_OK && got == dense_total);
    mesh_value_release(sum);
    mesh_value_release(cp);
    mesh_value_release(roundtrip);
    mesh_value_release(walsh);
    mesh_value_release(polynomial);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_zero_axis_conversions(void)
{
    const uint32_t five = 5, three = 3;
    const MeshNumberInput coefficient = {.numerator = {-1, 1, &five}, .denominator = {1, 1, &three}};
    const MeshSymbolicInput input = {0, 1, NULL, NULL, &coefficient, MESH_DOMAIN_Q};
    MeshContext *ctx = NULL;
    MeshValue *polynomial = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &input, sizeof input, &polynomial) == MESH_OK);
    MeshValue *walsh = call_unary(ctx, polynomial, "B07.boolean.walsh.v1", "convert.walsh");
    MeshValue *roundtrip = call_unary(ctx, walsh, "B08.walsh.boolean.v1", "convert.polynomial_boolean");
    MeshValue *cp = call_unary(ctx, roundtrip, "B09.boolean.cp.v1", "convert.cp");
    const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST};
    const MeshRequest evaluate = {"function.evaluate", &indices, 1};
    const MeshValue *inputs[] = {cp};
    MeshValue *value = NULL;
    assert(mesh_call_specialist(ctx, "S15", &evaluate, inputs, 1, NULL, &value) == MESH_OK);
    expect_canonical(ctx, value, "-5/3");
    MeshValue *sum = call_unary(ctx, cp, "S15", "function.sum");
    expect_canonical(ctx, sum, "-5/3");
    mesh_value_release(sum);
    mesh_value_release(value);
    mesh_value_release(cp);
    mesh_value_release(roundtrip);
    mesh_value_release(walsh);
    mesh_value_release(polynomial);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_expansion_caps(void)
{
    const uint64_t ids[] = {2, 8, 41}, full_support = 7;
    const uint32_t three = 3;
    const MeshNumberInput coefficient = {.numerator = {-1, 1, &three}};
    const MeshSymbolicInput input = {3, 1, ids, &full_support, &coefficient, MESH_DOMAIN_Z};
    for (size_t reverse = 0; reverse < 2; ++reverse) {
        const char *format = reverse ? "function.walsh@1" : "polynomial.boolean_sparse@1";
        const char *bridge = reverse ? "B08.walsh.boolean.v1" : "B07.boolean.walsh.v1";
        const MeshRequest request = {.operation_id = reverse ? "convert.polynomial_boolean" : "convert.walsh"};
        for (size_t bits = 0; bits < 2; ++bits) {
            for (size_t admitted = 0; admitted < 2; ++admitted) {
                MeshConfig config = mesh_config_default();
                if (bits) {
                    /* Both bridges reserve two input bits and three shift bits.
                     * B07's exact denominator eight uses four bits. */
                    config.budget.max_coefficient_bits = admitted ? 5 : 4;
                } else {
                    config.budget.max_terms = admitted ? 8 : 7;
                }
                MeshContext *ctx = NULL;
                MeshValue *source = NULL;
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                assert(mesh_value_import(ctx, format, &input, sizeof input, &source) == MESH_OK);
                const MeshValue *inputs[] = {source};
                const size_t before = mesh_context_usage(ctx).live_bytes;
                MeshValue *out = source;
                const MeshApiStatus status = mesh_call_specialist(ctx, bridge, &request, inputs, 1, NULL, &out);
                if (admitted) {
                    assert(status == MESH_OK && out != source);
                    MeshValueInfo info;
                    assert(mesh_value_describe(out, &info) == MESH_OK);
                    assert(info.terms_upper == 8 && info.coefficient_bits_upper == (reverse ? 5u : 4u));
                    mesh_value_release(out);
                } else {
                    assert(status == MESH_BUDGET && out == source);
                    assert(mesh_context_usage(ctx).live_bytes == before);
                }
                mesh_value_release(source);
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
        }
    }
    const uint64_t masks[] = {0, 7};
    const MeshNumberInput coefficients[] = {coefficient, {.numerator = {1, 1, &three}}};
    const MeshSymbolicInput polynomial = {3, 2, ids, masks, coefficients, MESH_DOMAIN_Z};
    const MeshRequest to_cp = {.operation_id = "convert.cp"};
    for (size_t cap = 1; cap <= 2; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.max_rank = cap;
        MeshContext *ctx = NULL;
        MeshValue *source = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &polynomial, sizeof polynomial, &source) == MESH_OK);
        const MeshValue *inputs[] = {source};
        const size_t before = mesh_context_usage(ctx).live_bytes;
        MeshValue *out = source;
        const MeshApiStatus status = mesh_call_specialist(ctx, "B09.boolean.cp.v1", &to_cp, inputs, 1, NULL, &out);
        if (cap == 2) {
            MeshValueInfo info;
            assert(status == MESH_OK && out != source);
            assert(mesh_value_describe(out, &info) == MESH_OK && info.rank_upper == 2);
            mesh_value_release(out);
        } else {
            assert(status == MESH_BUDGET && out == source);
            assert(mesh_context_usage(ctx).live_bytes == before);
        }
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_rectangular_walsh_pullback(void)
{
    const uint64_t input_ids[] = {10, 20, 30}, output_ids[] = {40, 50}, wrong_order[] = {50, 40};
    const uint64_t rows[] = {5, 5}, bias = 1, invalid_bias = 4, masks[] = {0, 1, 2, 3};
    const uint32_t three = 3, two = 2, five = 5, seven = 7;
    MeshNumberInput coeff[] = {{.numerator = {1, 1, &three}}, {.numerator = {1, 1, &two}},
                               {.numerator = {1, 1, &five}}, {.numerator = {1, 1, &seven}}};
    const MeshSymbolicInput spectrum = {2, 4, output_ids, masks, coeff, MESH_DOMAIN_Z};
    MeshAffineGF2Input affine = {2, 3, input_ids, output_ids, rows, &bias};
    const MeshRequest pullback = {.operation_id = "function.pullback"};
    MeshContext *ctx = NULL;
    MeshValue *map = NULL, *source = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &map) == MESH_OK);
    for (size_t variant = 0; variant < 2; ++variant) {
        const int64_t weight = variant ? 2 : 5;
        if (variant) coeff[2].numerator.limbs = &two;
        assert(mesh_value_import(ctx, "function.walsh@1", &spectrum, sizeof spectrum, &source) == MESH_OK);
        const MeshValue *inputs[] = {source, map};
        MeshValue *pinned = NULL, *routed = NULL;
        assert(mesh_call_specialist(ctx, "S24", &pullback, inputs, 2, NULL, &pinned) == MESH_OK);
        assert(mesh_call(ctx, &pullback, inputs, 2, NULL, &routed) == MESH_OK);
        MeshValueInfo info;
        assert(mesh_value_describe(routed, &info) == MESH_OK && info.terms_upper == (variant ? 1u : 2u));
        for (uint64_t t = 0; t < 8; ++t) {
            const uint64_t x[] = {t & 1u, (t >> 1) & 1u, t >> 2};
            const uint64_t y1 = x[0] ^ x[2], y0 = y1 ^ 1u;
            const int64_t chi0 = y0 ? -1 : 1, chi1 = y1 ? -1 : 1;
            const int64_t expected = 3 + 2 * chi0 + weight * chi1 + 7 * chi0 * chi1;
            assert(eval_point(ctx, pinned, x, 3) == expected);
            assert(eval_point(ctx, routed, x, 3) == expected);
        }
        mesh_value_release(routed);
        mesh_value_release(pinned);
        mesh_value_release(source);
    }
    assert(mesh_value_import(ctx, "function.walsh@1", &spectrum, sizeof spectrum, &source) == MESH_OK);
    MeshValue *wrong = NULL, *unchanged = source;
    affine.output_ids = wrong_order;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &wrong) == MESH_OK);
    const MeshValue *inputs[] = {source, wrong};
    assert(mesh_call_specialist(ctx, "S24", &pullback, inputs, 2, NULL, &unchanged) == MESH_INVALID);
    assert(unchanged == source);
    affine.bias = &invalid_bias;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &unchanged) == MESH_INVALID);
    assert(unchanged == source);
    mesh_value_release(wrong);
    mesh_value_release(source);
    mesh_value_release(map);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_walsh_merge_width(void)
{
    /* A sum of 32 singleton characters has polynomial constant 32,
     * wider than any individual expansion coefficient. */
    const uint32_t one = 1;
    uint64_t ids[32], masks[32];
    MeshNumberInput coefficients[32];
    for (size_t i = 0; i < 32; ++i) {
        ids[i] = i;
        masks[i] = UINT64_C(1) << i;
        coefficients[i] = (MeshNumberInput){.numerator = {1, 1, &one}};
    }
    const MeshSymbolicInput input = {32, 32, ids, masks, coefficients, MESH_DOMAIN_Z};
    MeshContext *ctx = NULL;
    MeshValue *walsh = NULL, *cp = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = UINT32_MAX;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.walsh@1", &input, sizeof input, &walsh) == MESH_OK);
    const MeshValue *inputs[] = {walsh};
    MeshGraph *graph = NULL;
    MeshNodeId input_slot, polynomial, product;
    const MeshRequest to_poly = {.operation_id = "convert.polynomial_boolean"};
    const MeshRequest to_cp = {.operation_id = "convert.cp"};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input_slot) == MESH_OK);
    assert(mesh_graph_add(graph, &to_poly, &input_slot, 1, &polynomial) == MESH_OK);
    assert(mesh_graph_add(graph, &to_cp, &polynomial, 1, &product) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &product, 1) == MESH_OK);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, inputs, 1, NULL, &plan) == MESH_OK);
    const MeshApiStatus status = mesh_plan_run(ctx, plan, inputs, 1, &cp, 1);
    if (status != MESH_OK)
        fprintf(stderr, "Walsh merge width: %s\n", mesh_status_string(status));
    assert(status == MESH_OK);
    MeshAttr range[] = {
        {.key = "offset", .kind = MESH_ATTR_U64},
        {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 1},
    };
    for (size_t i = 0; i < 2; ++i) {
        range[0].as.u64 = i ? UINT32_MAX : 0;
        MeshBlob result = {0};
        assert(mesh_value_export(ctx, cp, "array/row-major-i64", range, 2, &result) == MESH_OK);
        assert(result.size == sizeof(int64_t) && *(const int64_t *)result.data == (i ? -32 : 32));
        mesh_blob_release(ctx, &result);
    }
    mesh_value_release(cp);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(walsh);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_fixed_width_symbolic(void)
{
    const uint64_t axes[] = {4, 8}, supports[] = {0, 1, 3}, point[] = {0, 0};
    const uint32_t one = 1;
    const MeshNumberInput bit_coefficients[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &one}}};
    const MeshNumberInput boxes[] = {{.interval = {3, 3}}, {.interval = {-2, -2}}, {.interval = {1, 1}}};
    const MeshSymbolicInput bool_model = {2, 2, axes, supports + 1, bit_coefficients, MESH_DOMAIN_GF2},
                            walsh_model = {2, 3, axes, supports, boxes, MESH_DOMAIN_INTERVAL};
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 1;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *bits = import_symbolic(ctx, "polynomial.boolean_sparse@1", &bool_model);
    const uint64_t active[] = {1, 0};
    expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", bits, active, 2, NULL), 1, 1);
    expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", bits, point, 2, NULL), 0, 1);
    mesh_value_release(bits);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    config.budget.max_coefficient_bits = 64;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *spectrum = import_symbolic(ctx, "function.walsh@1", &walsh_model);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *scalar = pinned_point(ctx, "S24.walsh.evaluate.v1", spectrum, point, 2, &policy);
    encloses(ctx, scalar, 2);
    mesh_value_release(scalar);
    const MeshAttr rho[] = {{.key = "numerator", .kind = MESH_ATTR_I64, .as.i64 = -1},
                            {.key = "denominator", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    const MeshRequest total = {"function.sum", NULL, 0}, inner = {"function.inner_mean", NULL, 0},
                      noise = {"spectral.noise", rho, 2}, laplacian = {"spectral.hypercube_laplacian", NULL, 0},
                      product = {"function.multiply", NULL, 0}, pullback = {"function.pullback", NULL, 0};
    const MeshValue *args[] = {spectrum, spectrum};
    scalar = invoke(ctx, "S24.walsh.sum.v1", &total, args, 1, &policy);
    encloses(ctx, scalar, 12);
    mesh_value_release(scalar);
    scalar = invoke(ctx, "S24.walsh.inner_mean.v1", &inner, args, 2, &policy);
    encloses(ctx, scalar, 14);
    mesh_value_release(scalar);
    assert(mesh_call(ctx, &total, args, 1, &policy, &scalar) == MESH_OK);
    encloses(ctx, scalar, 12);
    mesh_value_release(scalar);
    assert(mesh_call(ctx, &inner, args, 2, &policy, &scalar) == MESH_OK);
    encloses(ctx, scalar, 14);
    mesh_value_release(scalar);
    const uint64_t matrix[] = {1, 1}, bias = 1;
    const MeshAffineGF2Input affine = {2, 2, axes, axes, matrix, &bias};
    MeshValue *map = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &map) == MESH_OK);
    const MeshValue *map_args[] = {spectrum, map};
    MeshValue *results[] = {
        invoke(ctx, "S24.walsh.noise.v1", &noise, args, 1, &policy),
        invoke(ctx, "S24.walsh.laplacian.v1", &laplacian, args, 1, &policy),
        invoke(ctx, "S24.walsh.multiply.v1", &product, args, 2, &policy),
        invoke(ctx, "S24.walsh.pullback.v1", &pullback, map_args, 2, &policy),
    };
    const double exact[] = {17.0 / 4, 0, 4, 4};
    const MeshRequest *operations[] = {&noise, &laplacian, &product, &pullback};
    const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
    const MeshRequest evaluate = {"function.evaluate", &indices, 1};
    assert(mesh_call(ctx, &evaluate, args, 1, &policy, &scalar) == MESH_OK);
    encloses(ctx, scalar, 2);
    mesh_value_release(scalar);
    for (size_t i = 0; i < sizeof results / sizeof results[0]; ++i) {
        scalar = pinned_point(ctx, "S24.walsh.evaluate.v1", results[i], point, 2, &policy);
        encloses(ctx, scalar, exact[i]);
        mesh_value_release(scalar);
        mesh_value_release(results[i]);
        MeshValue *routed = NULL;
        assert(mesh_call(ctx, operations[i], i == 3 ? map_args : args, i >= 2 ? 2 : 1, &policy, &routed) == MESH_OK);
        const MeshValue *sample[] = {routed};
        assert(mesh_call(ctx, &evaluate, sample, 1, &policy, &scalar) == MESH_OK);
        encloses(ctx, scalar, exact[i]);
        mesh_value_release(scalar);
        mesh_value_release(routed);
    }
    mesh_value_release(map);
    mesh_value_release(spectrum);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshValue *symbolic_choice(MeshContext *ctx, bool pinned, const char *implementation,
                                  const MeshRequest *request, const MeshValue *const *args, size_t count)
{
    if (pinned)
        return invoke(ctx, implementation, request, args, count, NULL);
    MeshValue *result = NULL;
    const MeshApiStatus status = mesh_call(ctx, request, args, count, NULL, &result);
    if (status != MESH_OK) {
        MeshValueInfo info;
        assert(mesh_value_describe(args[0], &info) == MESH_OK);
        fprintf(stderr, "routed %s for %s in domain %d (%zu terms, %zu bits): %s (%s), work=%zu\n", implementation,
                info.format_id, (int)info.domain, info.terms_upper, info.coefficient_bits_upper,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message, mesh_context_usage(ctx).charged_work);
    }
    assert(status == MESH_OK && result);
    return result;
}

static MeshValue *symbolic_choice_point(MeshContext *ctx, bool pinned, const char *implementation,
                                        const MeshValue *input, uint64_t assignment, size_t axes)
{
    uint64_t bits[3];
    assert(axes <= sizeof bits / sizeof bits[0]);
    unpack(assignment, bits, axes);
    const MeshAttr point = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, axes}};
    const MeshRequest request = {"function.evaluate", &point, 1};
    const MeshValue *args[] = {input};
    return symbolic_choice(ctx, pinned, implementation, &request, args, 1);
}

static MeshValue *symbolic_conversion_choice(MeshContext *ctx, bool pinned, const char *implementation,
                                            const MeshRequest *request, const MeshValue *const *args,
                                            const char *format)
{
    MeshPolicy policy = mesh_policy_default();
    policy.result_format = format;
    if (pinned)
        return invoke(ctx, implementation, request, args, 1, &policy);
    MeshValue *result = NULL;
    assert(mesh_call(ctx, request, args, 1, &policy, &result) == MESH_OK && result);
    MeshValueInfo info;
    assert(mesh_value_describe(result, &info) == MESH_OK && !strcmp(info.format_id, format));
    return result;
}

static void check_walsh_alternate_domains(void)
{
    enum { axes = 3, points = 1 << axes, terms = 4 };
    const uint64_t labels[] = {4, 7, 12}, input_axes[] = {4, 9}, left_masks[] = {0, 1, 3, 4}, right_masks[] = {0, 2, 3, 5};
    const int64_t left[] = {-3, 4, -2, 5}, right[] = {6, -1, 3, 2};
    const uint32_t divisor = 6;
    const MeshDomain domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_Z};
    const uint64_t affine_rows[] = {1, 1, 0}, bias = 5;
    const MeshAffineGF2Input affine = {3, 2, input_axes, labels, affine_rows, &bias};
    int64_t u[points], v[points], sum = 0, inner = 0;
    for (size_t x = 0; x < points; ++x) {
        u[x] = v[x] = 0;
        for (size_t k = 0; k < terms; ++k) {
            u[x] += left[k] * character(left_masks[k], x);
            v[x] += right[k] * character(right_masks[k], x);
        }
        sum += u[x];
        inner += u[x] * v[x];
    }
    for (size_t d = 0; d < sizeof domains / sizeof domains[0]; ++d) {
        const MeshDomain domain = domains[d];
        const bool rational = domain == MESH_DOMAIN_Q;
        const int64_t scale = rational ? divisor : 1;
        MeshNumberInput coefficients[2 * terms];
        uint32_t magnitude[2 * terms];
        for (size_t i = 0; i < 2 * terms; ++i) {
            const int64_t term = i < terms ? left[i] : right[i - terms];
            magnitude[i] = (uint32_t)(term < 0 ? -term : term);
            coefficients[i] = (MeshNumberInput){.numerator = {term < 0 ? -1 : 1, 1, &magnitude[i]},
                                                .denominator = {rational ? 1 : 0, rational ? 1u : 0u, rational ? &divisor : NULL}};
        }
        const MeshSymbolicInput a = {axes, terms, labels, left_masks, coefficients, domain},
                                b = {axes, terms, labels, right_masks, coefficients + terms, domain};
        for (unsigned mode = 0; mode < 2; ++mode) {
            const bool pinned = mode == 0;
            MeshConfig config = mesh_config_default();
            config.budget.work_units = SIZE_MAX;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *f = import_symbolic(ctx, "function.walsh@1", &a), *g = import_symbolic(ctx, "function.walsh@1", &b);
            const MeshValue *args[] = {f, g};
            MeshAttr rho[] = {{.key = "numerator", .kind = MESH_ATTR_I64, .as.i64 = -1},
                              {.key = "denominator", .kind = MESH_ATTR_U64, .as.u64 = rational ? 3u : 1u}};
            const MeshRequest multiply = {"function.multiply", NULL, 0}, total = {"function.sum", NULL, 0},
                              dot = {"function.inner_mean", NULL, 0}, lap = {"spectral.hypercube_laplacian", NULL, 0},
                              inverse = {"spectral.hypercube_inverse", NULL, 0}, noise = {"spectral.noise", rho, 2},
                              pull = {"function.pullback", NULL, 0}, reverse = {"convert.polynomial_boolean", NULL, 0};
            expect_fraction(ctx, symbolic_choice(ctx, pinned, "S24.walsh.sum.v1", &total, args, 1), sum, scale);
            expect_fraction(ctx, symbolic_choice(ctx, pinned, "S24.walsh.inner_mean.v1", &dot, args, 2), inner,
                            points * scale * scale);
            MeshValue *product = symbolic_choice(ctx, pinned, "S24.walsh.multiply.v1", &multiply, args, 2);
            MeshValue *laplacian = symbolic_choice(ctx, pinned, "S24.walsh.laplacian.v1", &lap, args, 1);
            MeshValue *noised = symbolic_choice(ctx, pinned, "S24.walsh.noise.v1", &noise, args, 1);
            rho[0].as.i64 = 0;
            MeshValue *dc = symbolic_choice(ctx, pinned, "S24.walsh.noise.v1", &noise, args, 1);
            MeshValue *polynomial = symbolic_choice(ctx, pinned, "B08.walsh.boolean.v1", &reverse, args, 1);
            const MeshValue *lap_args[] = {laplacian};
            MeshValue *inverted = rational ? symbolic_choice(ctx, pinned, "S24.walsh.inverse.v1", &inverse, lap_args, 1) : NULL;
            MeshValue *map = NULL;
            assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &map) == MESH_OK);
            const MeshValue *pull_args[] = {f, map};
            MeshValue *pulled = symbolic_choice(ctx, pinned, "S24.walsh.pullback.v1", &pull, pull_args, 2);
            const char *walsh = "S24.walsh.evaluate.v1", *poly = "S23.boolean.evaluate.v1";
            for (uint64_t x = 0; x < points; ++x) {
                int64_t neighbor = axes * u[x], signed_noise = u[x ^ (points - 1)];
                for (size_t i = 0; i < axes; ++i)
                    neighbor -= u[x ^ (UINT64_C(1) << i)];
                if (rational) {
                    signed_noise = 0;
                    for (uint64_t mask = 0; mask < points; ++mask) {
                        int64_t probability_numerator = 1;
                        for (size_t i = 0; i < axes; ++i)
                            if (mask & (UINT64_C(1) << i)) probability_numerator *= 2;
                        signed_noise += probability_numerator * u[x ^ mask];
                    }
                    expect_fraction(ctx, symbolic_choice_point(ctx, pinned, walsh, inverted, x, axes), points * u[x] - sum,
                                    points * scale);
                }
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, walsh, f, x, axes), u[x], scale);
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, walsh, product, x, axes), u[x] * v[x], scale * scale);
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, walsh, laplacian, x, axes), neighbor, scale);
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, walsh, noised, x, axes), signed_noise,
                                rational ? 27 * scale : scale);
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, walsh, dc, x, axes), sum, points * scale);
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, poly, polynomial, x, axes), u[x], scale);
                if (x < 4) {
                    const uint64_t source = ((x & 1u) ^ 1u) | ((x & 1u) << 1) | 4u;
                    expect_fraction(ctx, symbolic_choice_point(ctx, pinned, walsh, pulled, x, 2), u[source], scale);
                }
            }
            if (pinned) {
                const int id = (int)domain;
                printf("registration_oracle S24.walsh.evaluate.v1 inputs=%d domain=%d case=spectral-truth-tables checks=%d\n",
                       id, id, (rational ? 6 : 5) * points + 4);
                printf("registration_oracle S24.walsh.multiply.v1 inputs=%d,%d domain=%d case=spectral-truth-tables checks=%d\n",
                       id, id, id, points);
                printf("registration_oracle S24.walsh.laplacian.v1 inputs=%d domain=%d case=spectral-truth-tables checks=%d\n",
                       id, id, points);
                printf("registration_oracle S24.walsh.noise.v1 inputs=%d domain=%d case=spectral-truth-tables checks=%d\n",
                       id, id, 2 * points);
                printf("registration_oracle S24.walsh.pullback.v1 inputs=%d,2 domain=%d case=spectral-truth-tables checks=4\n",
                       id, id);
                printf("registration_oracle S24.walsh.sum.v1 inputs=%d domain=%d case=spectral-truth-tables checks=1\n",
                       id, id);
                printf("registration_oracle S24.walsh.inner_mean.v1 inputs=%d,%d domain=%d case=spectral-truth-tables checks=1\n",
                       id, id, id);
                printf("registration_oracle B08.walsh.boolean.v1 inputs=%d domain=%d case=spectral-truth-tables checks=%d\n",
                       id, id, points);
                if (rational)
                    puts("registration_oracle S24.walsh.inverse.v1 inputs=4 domain=4 case=mean-zero-spectral-inverse checks=8");
            }
            mesh_value_release(pulled);
            mesh_value_release(map);
            mesh_value_release(inverted);
            mesh_value_release(polynomial);
            mesh_value_release(dc);
            mesh_value_release(noised);
            mesh_value_release(laplacian);
            mesh_value_release(product);
            mesh_value_release(g);
            mesh_value_release(f);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void check_routed_polynomial_and_bridges(void)
{
    enum { axes = 3, terms = 4, points = 1 << axes };
    const uint64_t labels[] = {10, 17, 40}, supports[] = {0, 3, 4, 7};
    const int64_t numerators[] = {-3, 4, 1, -2};
    const uint32_t magnitudes[] = {3, 4, 1, 2}, five = 5;
    const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_Q};
    const MeshRequest forward = {"convert.walsh", NULL, 0}, backward = {"convert.polynomial_boolean", NULL, 0},
                      separated = {"convert.cp", NULL, 0}, sum = {"function.sum", NULL, 0};
    const MeshRequest add = {"function.add", NULL, 0}, multiply = {"function.multiply", NULL, 0};
    const MeshAttr axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = labels[0]};
    const MeshRequest partial = {"calculus.partial", &axis, 1};
    const uint64_t pn[] = {1, 2, 3}, pd[] = {2, 3, 4}, lo[] = {0, 1, 1}, hi[] = {4, 6, 4}, denominators[] = {1, 2, 1};
    const MeshAttr probabilities[] = {{.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pn, axes}},
                                      {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pd, axes}}};
    const MeshAttr bounds[] = {{.key = "lower_numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {lo, axes}},
                               {.key = "lower_denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {denominators, axes}},
                               {.key = "upper_numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {hi, axes}},
                               {.key = "upper_denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {denominators, axes}}};
    const MeshRequest expectation = {"distribution.expectation", probabilities, 2}, integral = {"calculus.box_integral", bounds, 4};
    for (size_t i = 0; i < sizeof domains / sizeof domains[0]; ++i) {
        const bool rational = domains[i] == MESH_DOMAIN_Q;
        const int64_t divisor = rational ? five : 1;
        MeshNumberInput coefficients[terms];
        for (size_t j = 0; j < terms; ++j)
            coefficients[j] = (MeshNumberInput){.numerator = {numerators[j] < 0 ? -1 : 1, 1, &magnitudes[j]},
                                               .denominator = {rational ? 1 : 0, rational ? 1u : 0u, rational ? &five : NULL}};
        const MeshSymbolicInput input = {axes, terms, labels, supports, coefficients, domains[i]};
        for (unsigned mode = 0; mode < 2; ++mode) {
            const bool pinned = mode == 0;
            MeshConfig config = mesh_config_default();
            config.budget.work_units = SIZE_MAX;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *polynomial = import_symbolic(ctx, "polynomial.boolean_sparse@1", &input);
            const MeshValue *args[] = {polynomial, polynomial};
            MeshPolicy polynomial_result = mesh_policy_default();
            polynomial_result.result_format = "polynomial.boolean_sparse@1";
            const MeshRequest *operations[] = {&add, &multiply, &partial};
            const char *pins[] = {"S23.boolean.add.v1", "S23.boolean.multiply.v1", "S23.boolean.partial.v1"};
            MeshValue *results[3] = {0};
            for (size_t k = 0; k < 3; ++k) {
                const size_t count = k == 2 ? 1 : 2;
                if (pinned)
                    results[k] = invoke(ctx, pins[k], operations[k], args, count, &polynomial_result);
                else
                    assert(mesh_call(ctx, operations[k], args, count, &polynomial_result, &results[k]) == MESH_OK);
                MeshValueInfo info;
                assert(mesh_value_describe(results[k], &info) == MESH_OK &&
                       !strcmp(info.format_id, polynomial_result.result_format));
            }
            MeshValue *walsh = symbolic_conversion_choice(ctx, pinned, "B07.boolean.walsh.v1", &forward, args,
                                                          "function.walsh@1");
            const MeshValue *spectrum[] = {walsh};
            MeshValue *reversed = symbolic_conversion_choice(ctx, pinned, "B08.walsh.boolean.v1", &backward,
                                                             spectrum, "polynomial.boolean_sparse@1");
            MeshValue *cp = symbolic_conversion_choice(ctx, pinned, "B09.boolean.cp.v1", &separated, args,
                                                       "function.cp@1");
            int64_t total = 0, mean = 0;
            for (uint64_t point = 0; point < points; ++point) {
                const int64_t expected = monomial_value(point, supports, numerators, terms);
                total += expected;
                uint64_t mass = 1;
                for (size_t j = 0; j < axes; ++j)
                    mass *= (point >> j) & 1u ? pn[j] : pd[j] - pn[j];
                mean += expected * (int64_t)mass;
                const int64_t slope = monomial_value(point | 1, supports, numerators, terms) -
                                      monomial_value(point & ~UINT64_C(1), supports, numerators, terms);
                const char *boolean = "S23.boolean.evaluate.v1";
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, boolean, results[0], point, axes), 2 * expected, divisor);
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, boolean, results[1], point, axes), expected * expected,
                                divisor * divisor);
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, boolean, results[2], point, axes), slope, divisor);
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, "S24.walsh.evaluate.v1", walsh, point, axes),
                                expected, divisor);
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, "S23.boolean.evaluate.v1", reversed, point, axes),
                                expected, divisor);
                expect_fraction(ctx, symbolic_choice_point(ctx, pinned, "S15.cp.evaluate.v1", cp, point, axes),
                                expected, divisor);
            }
            const MeshValue *product[] = {cp};
            expect_fraction(ctx, symbolic_choice(ctx, pinned, "S15.cp.sum.v1", &sum, product, 1), total, divisor);
            expect_fraction(ctx, symbolic_choice(ctx, pinned, "S23.boolean.expectation.v1", &expectation, args, 1), mean,
                            24 * divisor);
            /* The box has volume 12 and midpoint (1, 1/2, 1/2), where the
             * continuous multilinear extension has value -1/divisor. */
            expect_fraction(ctx, symbolic_choice(ctx, pinned, "S23.boolean.box_integral.v1", &integral, args, 1), -12, divisor);
            if (pinned) {
                const int id = (int)domains[i];
                printf("registration_oracle S23.boolean.add.v1 inputs=%d,%d domain=%d case=polynomial-truth-tables checks=%d\n",
                       id, id, id, points);
                printf("registration_oracle S23.boolean.multiply.v1 inputs=%d,%d domain=%d case=polynomial-truth-tables checks=%d\n",
                       id, id, id, points);
                printf("registration_oracle S23.boolean.partial.v1 inputs=%d domain=%d case=polynomial-truth-tables checks=%d\n",
                       id, id, points);
                printf("registration_oracle S23.boolean.evaluate.v1 inputs=%d domain=%d case=polynomial-truth-tables checks=%d\n",
                       id, id, (rational ? 4 : 3) * points);
                printf("registration_oracle S23.boolean.expectation.v1 inputs=%d domain=4 case=weighted-truth-table checks=1\n",
                       id);
                printf("registration_oracle S23.boolean.box_integral.v1 inputs=%d domain=4 case=multilinear-box-integral checks=1\n",
                       id);
                printf("registration_oracle B07.boolean.walsh.v1 inputs=%d domain=4 case=polynomial-truth-tables checks=%d\n",
                       id, points);
                printf("registration_oracle B09.boolean.cp.v1 inputs=%d domain=%d case=polynomial-truth-tables checks=%d\n",
                       id, id, points + 1);
            }
            mesh_value_release(cp);
            mesh_value_release(reversed);
            mesh_value_release(walsh);
            for (size_t k = 0; k < 3; ++k)
                mesh_value_release(results[k]);
            mesh_value_release(polynomial);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
        /* Without a requested result format, multiplication can select CP.
         * Evaluate that representation in a fresh context with its own work allowance. */
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *polynomial = import_symbolic(ctx, "polynomial.boolean_sparse@1", &input);
        const MeshValue *args[] = {polynomial, polynomial};
        MeshValue *automatic = symbolic_choice(ctx, false, "S23.boolean.multiply.v1", &multiply, args, 2);
        const uint64_t point = 5;
        const int64_t expected = monomial_value(point, supports, numerators, terms);
        expect_fraction(ctx, symbolic_choice_point(ctx, false, "function.evaluate", automatic, point, axes), expected * expected,
                        divisor * divisor);
        mesh_value_release(automatic);
        mesh_value_release(polynomial);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

typedef struct {
    const char *pin;
    MeshRequest request;
    unsigned domains;
    size_t input_count;
    bool walsh, affine_rhs, previous_q_faults;
} SymbolicRouteCase;

static MeshApiStatus symbolic_resource_input(MeshContext *ctx, MeshDomain domain, bool walsh, bool rhs,
                                             bool no_constant, bool malformed, MeshValue **out)
{
    const uint64_t axis_ids[] = {7, 12}, ordinary[] = {0, 3}, other[] = {0, 1}, no_dc[] = {1, 3};
    const uint32_t one = 1, zero = 0, three = 3, five = 5, wide[] = {7, 2, 1};
    MeshNumberInput coefficients[2] = {0};
    if (domain == MESH_DOMAIN_INTERVAL) {
        coefficients[0].interval = rhs ? (MeshInterval){3, 4} : (MeshInterval){-2, -1};
        coefficients[1].interval = rhs ? (MeshInterval){-3, -2} : (MeshInterval){1, 2};
    } else if (domain == MESH_DOMAIN_GF2) {
        coefficients[0].numerator = coefficients[1].numerator = (MeshIntegerInput){1, 1, &one};
    } else {
        coefficients[0].numerator = (MeshIntegerInput){rhs ? 1 : -1, 3, wide};
        coefficients[1].numerator = (MeshIntegerInput){rhs ? -1 : 1, 1, &three};
        if (domain == MESH_DOMAIN_Q) {
            coefficients[0].denominator = (MeshIntegerInput){1, 1, &five};
            coefficients[1].denominator = (MeshIntegerInput){1, 1, malformed ? &zero : &three};
        }
    }
    const MeshSymbolicInput data = {2, 2, axis_ids, no_constant ? no_dc : rhs ? other : ordinary, coefficients, domain};
    return mesh_value_import(ctx, walsh ? "function.walsh@1" : "polynomial.boolean_sparse@1", &data, sizeof data, out);
}

static MeshApiStatus prepare_symbolic_case(MeshContext *ctx, const SymbolicRouteCase *test, MeshDomain domain,
                                           MeshValue **input)
{
    const bool no_dc = !strcmp(test->request.operation_id, "spectral.hypercube_inverse");
    MeshApiStatus status = symbolic_resource_input(ctx, domain, test->walsh, false, no_dc, false, &input[0]);
    if (status != MESH_OK || test->input_count == 1)
        return status;
    if (test->affine_rhs) {
        const uint64_t ids[] = {7, 12}, matrix[] = {1, 1}, bias = 1;
        const MeshAffineGF2Input map = {2, 2, ids, ids, matrix, &bias};
        return mesh_value_import(ctx, "bool.affine@1", &map, sizeof map, &input[1]);
    }
    return symbolic_resource_input(ctx, domain, test->walsh, true, false, false, &input[1]);
}

typedef struct { MeshApiStatus status; size_t charged, allocations; bool inputs_ready; } SymbolicTrial;

static SymbolicTrial symbolic_trial(const SymbolicRouteCase *test, const MeshPolicy *policy, MeshDomain domain,
                                    MeshConfig config, size_t fail_on)
{
    SymbolicFault fault = {0};
    config.allocator = (MeshAllocator){&fault, fault_alloc, fault_realloc, fault_free};
    MeshContext *ctx = NULL;
    SymbolicTrial trial = {.status = mesh_context_create(&config, &ctx)};
    if (trial.status != MESH_OK) {
        assert(!ctx && !fault.live && !fail_on);
        return trial;
    }
    MeshValue *input[2] = {0};
    trial.status = prepare_symbolic_case(ctx, test, domain, input);
    if (trial.status == MESH_OK) {
        trial.inputs_ready = true;
        MeshValue *output = input[0];
        const MeshValue *args[] = {input[0], input[1]};
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t prior = fault.calls, live = fault.live;
        fault.stop = fail_on ? prior + fail_on : 0;
        trial.status = mesh_call_specialist(ctx, test->pin, &test->request, args, test->input_count, policy, &output);
        trial.allocations = fault.calls - prior;
        if (trial.status == MESH_OK) {
            assert(output != input[0] && output != input[1]);
            mesh_value_release(output);
        } else {
            assert(output == input[0]);
        }
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes && fault.live == live);
        if (fail_on) {
            if (trial.status != MESH_NOMEM)
                fprintf(stderr, "%s domain %d allocation %zu status %s\n", test->pin, (int)domain, fail_on,
                        mesh_status_string(trial.status));
            assert(trial.status == MESH_NOMEM && trial.allocations >= fail_on && after.charged_work > before.charged_work);
        }
    } else {
        assert(!fail_on);
    }
    trial.charged = mesh_context_usage(ctx).charged_work;
    mesh_value_release(input[1]);
    mesh_value_release(input[0]);
    assert(mesh_context_destroy(ctx) == MESH_OK && fault.live == 0);
    return trial;
}

static size_t symbolic_resource_route(const SymbolicRouteCase *test, MeshDomain domain, size_t *live_refusals)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_GF2)
        config.budget.max_coefficient_bits = 1;
    if (domain == MESH_DOMAIN_INTERVAL) {
        config.budget.max_coefficient_bits = 64;
        policy.precision = MESH_PRECISION_ENCLOSED;
    }
    const SymbolicTrial full = symbolic_trial(test, &policy, domain, config, 0);
    if (full.status != MESH_OK)
        fprintf(stderr, "%s domain %d baseline: %s\n", test->pin, (int)domain, mesh_status_string(full.status));
    assert(full.status == MESH_OK && full.charged > 1 && full.allocations > 0);
    size_t injected = 0;
    if (!(domain == MESH_DOMAIN_Q && test->previous_q_faults)) {
        for (size_t i = 1; i <= full.allocations; ++i)
            assert(symbolic_trial(test, &policy, domain, config, i).status == MESH_NOMEM);
        injected = full.allocations;
    }

    config.budget.work_units = full.charged;
    assert(symbolic_trial(test, &policy, domain, config, 0).status == MESH_OK);
    config.budget.work_units = full.charged - 1;
    const SymbolicTrial work_edge = symbolic_trial(test, &policy, domain, config, 0);
    assert(work_edge.inputs_ready && work_edge.status == MESH_BUDGET);
    config.budget.work_units = SIZE_MAX;
    size_t refused = 0, admitted = config.budget.live_bytes;
    while (admitted - refused > 1) {
        config.budget.live_bytes = refused + (admitted - refused) / 2;
        const SymbolicTrial trial = symbolic_trial(test, &policy, domain, config, 0);
        if (trial.status == MESH_OK) {
            admitted = config.budget.live_bytes;
        } else {
            assert(trial.status == MESH_BUDGET);
            refused = config.budget.live_bytes;
        }
    }
    config.budget.live_bytes = refused;
    const SymbolicTrial live_edge = symbolic_trial(test, &policy, domain, config, 0);
    assert(live_edge.status == MESH_BUDGET);
    *live_refusals += live_edge.inputs_ready;
    config.budget.live_bytes = admitted;
    assert(symbolic_trial(test, &policy, domain, config, 0).status == MESH_OK);

    MeshContext *ctx = NULL, *foreign = NULL;
    config.budget.live_bytes = mesh_config_default().budget.live_bytes;
    MeshValue *local_values[2] = {0}, *foreign_values[2] = {0};
    assert(mesh_context_create(&config, &ctx) == MESH_OK && mesh_context_create(&config, &foreign) == MESH_OK);
    assert(prepare_symbolic_case(ctx, test, domain, local_values) == MESH_OK);
    assert(prepare_symbolic_case(foreign, test, domain, foreign_values) == MESH_OK);
    const MeshAccounting before = mesh_context_usage(foreign);
    for (size_t i = 0; i < test->input_count; ++i) {
        const MeshValue *args[] = {local_values[0], local_values[1]};
        args[i] = foreign_values[i];
        rejected(ctx, test->pin, &test->request, args, test->input_count, &policy, local_values[0], MESH_INVALID);
    }
    const MeshAccounting after = mesh_context_usage(foreign);
    assert(after.live_bytes == before.live_bytes && after.charged_work == before.charged_work);
    for (size_t i = 0; i < test->input_count; ++i) {
        mesh_value_release(foreign_values[i]);
        mesh_value_release(local_values[i]);
    }
    assert(mesh_context_destroy(foreign) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
    return injected;
}

static size_t symbolic_resource_import(MeshDomain domain, bool walsh)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    SymbolicFault fault = {0};
    config.allocator = (MeshAllocator){&fault, fault_alloc, fault_realloc, fault_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *source = NULL;
    assert(symbolic_resource_input(ctx, domain, walsh, false, false, false, &source) == MESH_OK);
    const size_t before = fault.calls, retained = fault.live;
    const MeshAccounting accounting = mesh_context_usage(ctx);
    MeshValue *new_value = NULL;
    assert(symbolic_resource_input(ctx, domain, walsh, true, false, false, &new_value) == MESH_OK);
    const size_t allocations = fault.calls - before;
    mesh_value_release(new_value);
    if (domain == MESH_DOMAIN_Q) {
        new_value = source;
        assert(symbolic_resource_input(ctx, domain, walsh, false, false, true, &new_value) == MESH_INVALID);
        assert(new_value == source && fault.live == retained && mesh_context_usage(ctx).live_bytes == accounting.live_bytes);
    }
    for (size_t i = 1; i <= allocations; ++i) {
        fault.stop = fault.calls + i;
        new_value = source;
        assert(symbolic_resource_input(ctx, domain, walsh, true, false, false, &new_value) == MESH_NOMEM);
        assert(new_value == source && fault.calls >= fault.stop && fault.live == retained);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == accounting.live_bytes && after.emitted_bytes == accounting.emitted_bytes);
        fault.stop = 0;
    }
    assert(allocations > 0);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK && fault.live == 0);
    return allocations;
}

static void symbolic_resource_matrix(void)
{
    const uint64_t p[] = {1, 1}, zero[] = {0, 0}, one[] = {1, 1}, two[] = {2, 2}, three[] = {3, 3};
    const MeshAttr point = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {p, 2}},
                   axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 7};
    const MeshAttr probabilities[] = {{.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {one, 2}},
                                      {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {three, 2}}};
    const MeshAttr box[] = {{.key = "lower_numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {zero, 2}},
                            {.key = "lower_denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {one, 2}},
                            {.key = "upper_numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {two, 2}},
                            {.key = "upper_denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {one, 2}}};
    const MeshAttr exact_noise[] = {{.key = "numerator", .kind = MESH_ATTR_I64, .as.i64 = -1},
                                   {.key = "denominator", .kind = MESH_ATTR_U64, .as.u64 = 1}};
    const MeshAttr fractional_noise[] = {{.key = "numerator", .kind = MESH_ATTR_I64, .as.i64 = -1},
                                        {.key = "denominator", .kind = MESH_ATTR_U64, .as.u64 = 3}};
    enum { z_domain = 1u << MESH_DOMAIN_Z, q_domain = 1u << MESH_DOMAIN_Q, gf2 = 1u << MESH_DOMAIN_GF2,
           enclosed = 1u << MESH_DOMAIN_INTERVAL, exact = z_domain | q_domain, boolean = exact | gf2, walsh = exact | enclosed };
    const SymbolicRouteCase cases[] = {
        {"S23.boolean.evaluate.v1", {"function.evaluate", &point, 1}, boolean, 1, false, false, false},
        {"S23.boolean.add.v1", {"function.add", NULL, 0}, boolean, 2, false, false, false},
        {"S23.boolean.multiply.v1", {"function.multiply", NULL, 0}, boolean, 2, false, false, false},
        {"S23.boolean.partial.v1", {"calculus.partial", &axis, 1}, boolean, 1, false, false, false},
        {"S23.boolean.expectation.v1", {"distribution.expectation", probabilities, 2}, exact, 1, false, false, true},
        {"S23.boolean.box_integral.v1", {"calculus.box_integral", box, 4}, exact, 1, false, false, false},
        {"S24.walsh.evaluate.v1", {"function.evaluate", &point, 1}, walsh, 1, true, false, false},
        {"S24.walsh.multiply.v1", {"function.multiply", NULL, 0}, walsh, 2, true, false, false},
        {"S24.walsh.sum.v1", {"function.sum", NULL, 0}, walsh, 1, true, false, false},
        {"S24.walsh.inner_mean.v1", {"function.inner_mean", NULL, 0}, walsh, 2, true, false, true},
        {"S24.walsh.laplacian.v1", {"spectral.hypercube_laplacian", NULL, 0}, walsh, 1, true, false, false},
        {"S24.walsh.inverse.v1", {"spectral.hypercube_inverse", NULL, 0}, q_domain, 1, true, false, false},
        {"S24.walsh.noise.v1", {"spectral.noise", exact_noise, 2}, z_domain, 1, true, false, false},
        {"S24.walsh.noise.v1", {"spectral.noise", fractional_noise, 2}, q_domain | enclosed, 1, true, false, false},
        {"S24.walsh.pullback.v1", {"function.pullback", NULL, 0}, walsh, 2, true, true, false},
        {"B07.boolean.walsh.v1", {"convert.walsh", NULL, 0}, exact, 1, false, false, true},
        {"B08.walsh.boolean.v1", {"convert.polynomial_boolean", NULL, 0}, exact, 1, true, false, true},
        {"B09.boolean.cp.v1", {"convert.cp", NULL, 0}, exact, 1, false, false, true},
    };
    const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_Q, MESH_DOMAIN_GF2, MESH_DOMAIN_INTERVAL};
    size_t imports = 0, calls = 0, live_refusals = 0, trials = 0;
    for (size_t i = 0; i < sizeof domains / sizeof domains[0]; ++i) {
        const MeshDomain domain = domains[i];
        if (domain != MESH_DOMAIN_INTERVAL)
            imports += symbolic_resource_import(domain, false);
        if (domain != MESH_DOMAIN_GF2)
            imports += symbolic_resource_import(domain, true);
        for (size_t j = 0; j < sizeof cases / sizeof cases[0]; ++j)
            if (cases[j].domains & (1u << domain)) {
                calls += symbolic_resource_route(&cases[j], domain, &live_refusals);
                ++trials;
            }
    }
    printf("Symbolic resource matrix: %zu route/domain work and live edges (%zu refusals during call), "
           "%zu import faults and %zu additional call faults.\n", trials, live_refusals, imports, calls);
}

static void check_symbolic_bridge_plan_rollback(void)
{
    const uint64_t ids[] = {7, 12}, masks[] = {1, 2};
    const uint32_t one = 1, three = 3, five = 5;
    const MeshNumberInput coefficients[] = {{.numerator = {1, 1, &three}, .denominator = {1, 1, &five}},
                                             {.numerator = {-1, 1, &one}, .denominator = {1, 1, &three}}};
    const MeshSymbolicInput model = {2, 2, ids, masks, coefficients, MESH_DOMAIN_Q};
    SymbolicFault fault = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&fault, fault_alloc, fault_realloc, fault_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *input = import_symbolic(ctx, "polynomial.boolean_sparse@1", &model);
    const MeshValue *args[] = {input};
    const MeshRequest forward = {"convert.walsh", NULL, 0}, reverse = {"convert.polynomial_boolean", NULL, 0},
                      separated = {"convert.cp", NULL, 0};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, spectrum, polynomial, cp;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, &forward, &slot, 1, &spectrum) == MESH_OK);
    assert(mesh_graph_add(graph, &reverse, &spectrum, 1, &polynomial) == MESH_OK);
    assert(mesh_graph_add(graph, &separated, &polynomial, 1, &cp) == MESH_OK);
    const MeshNodeId exports[] = {spectrum, cp};
    assert(mesh_graph_set_outputs(graph, exports, 2) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
    MeshBlob explain = {0};
    assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
    assert(strstr(explain.data, "B07.boolean.walsh.v1") && strstr(explain.data, "B08.walsh.boolean.v1") &&
           strstr(explain.data, "B09.boolean.cp.v1"));
    mesh_blob_release(ctx, &explain);

    const size_t before_calls = fault.calls, live = fault.live;
    MeshValue *answers[2] = {NULL, NULL};
    assert(mesh_plan_run(ctx, plan, args, 1, answers, 2) == MESH_OK);
    const size_t count = fault.calls - before_calls;
    mesh_value_release(answers[1]);
    mesh_value_release(answers[0]);
    assert(count > 0 && fault.live == live);
    for (size_t i = 1; i <= count; ++i) {
        answers[0] = answers[1] = input;
        const MeshAccounting before = mesh_context_usage(ctx);
        fault.stop = fault.calls + i;
        assert(mesh_plan_run(ctx, plan, args, 1, answers, 2) == MESH_NOMEM);
        assert(answers[0] == input && answers[1] == input && fault.calls >= fault.stop && fault.live == live);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
               after.charged_work > before.charged_work);
        fault.stop = 0;
    }
    assert(mesh_plan_run(ctx, plan, args, 1, answers, 2) == MESH_OK);
    const uint64_t point[] = {1, 1};
    expect_fraction(ctx, pinned_point(ctx, "S24.walsh.evaluate.v1", answers[0], point, 2, NULL), 4, 15);
    expect_fraction(ctx, pinned_point(ctx, "S15.cp.evaluate.v1", answers[1], point, 2, NULL), 4, 15);
    mesh_value_release(answers[1]);
    mesh_value_release(answers[0]);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(input);
    assert(mesh_context_destroy(ctx) == MESH_OK && fault.live == 0);
    printf("Compiled two-output B07-B09 bridge chain survived %zu allocation faults and replayed.\n", count);
}

enum { PRODUCT_AXES = 130, PRODUCT_ACTIVE = 4, PRODUCT_TERMS = 8, PRODUCT_WORDS = 3 };

static const size_t product_axes[] = {129, 64, 0, 63};
static const unsigned product_supports[2][PRODUCT_TERMS] = {
    {0, 1, 2, 3, 4, 5, 8, 10}, {0, 1, 4, 5, 6, 8, 9, 12},
};
static const int product_numerators[2][PRODUCT_TERMS] = {
    {-3, 6, 4, -2, 1, -5, 3, -4}, {1, -2, 3, -4, 5, -6, 2, 1},
};
static const uint32_t product_denominators[] = {2, 3, 5, 7, 3, 2, 7, 5};

static MeshValue *import_wide_product_operand(MeshContext *ctx, MeshDomain domain, size_t operand,
                                              bool different_axis)
{
    uint64_t ids[PRODUCT_AXES], supports[PRODUCT_TERMS][PRODUCT_WORDS] = {{0}};
    MeshNumberInput coefficients[PRODUCT_TERMS] = {0};
    uint32_t magnitudes[PRODUCT_TERMS];
    for (size_t i = 0; i < PRODUCT_AXES; ++i)
        ids[i] = 11 + 3 * i;
    ids[64] += different_axis;
    for (size_t i = 0; i < PRODUCT_TERMS; ++i) {
        for (size_t j = 0; j < PRODUCT_ACTIVE; ++j) {
            const size_t axis = product_axes[j];
            if (product_supports[operand][i] & (1u << j))
                supports[i][axis / 64] |= UINT64_C(1) << (axis % 64);
        }
        const int numerator = domain == MESH_DOMAIN_GF2 ? 1 : product_numerators[operand][i];
        magnitudes[i] = (uint32_t)(numerator < 0 ? -numerator : numerator);
        coefficients[i].numerator = (MeshIntegerInput){numerator < 0 ? -1 : 1, 1, &magnitudes[i]};
        if (domain == MESH_DOMAIN_Q)
            coefficients[i].denominator = (MeshIntegerInput){1, 1, &product_denominators[i]};
    }
    MeshSymbolicInput input = {PRODUCT_AXES, PRODUCT_TERMS, ids, &supports[0][0], coefficients, domain};
    return import_symbolic(ctx, "polynomial.boolean_sparse@1", &input);
}

static int64_t wide_product_oracle(MeshDomain domain, unsigned point)
{
    int64_t factor[2] = {0};
    for (size_t side = 0; side < 2; ++side) {
        for (size_t i = 0; i < PRODUCT_TERMS; ++i) {
            if ((point & product_supports[side][i]) != product_supports[side][i])
                continue;
            if (domain == MESH_DOMAIN_GF2)
                ++factor[side];
            else
                factor[side] += product_numerators[side][i] *
                                (domain == MESH_DOMAIN_Q ? 210 / (int64_t)product_denominators[i] : 1);
        }
    }
    const int64_t product = factor[0] * factor[1];
    return domain == MESH_DOMAIN_GF2 ? product % 2 : product;
}

static void check_wide_product_value(MeshContext *ctx, MeshValue *value, MeshDomain domain)
{
    MeshValueInfo info;
    assert(mesh_value_describe(value, &info) == MESH_OK && info.domain == domain &&
           info.logical_axis_count == PRODUCT_AXES && !strcmp(info.format_id, "polynomial.boolean_sparse@1"));
    int64_t coefficients[1u << PRODUCT_ACTIVE];
    size_t term_count = 0;
    for (unsigned point = 0; point < (1u << PRODUCT_ACTIVE); ++point) {
        const int64_t expected = wide_product_oracle(domain, point);
        int64_t coefficient = expected;
        for (unsigned support = 0; support < point; ++support)
            if ((point & support) == support)
                coefficient -= coefficients[support];
        coefficients[point] = domain == MESH_DOMAIN_GF2 ? (coefficient % 2 + 2) % 2 : coefficient;
        term_count += coefficients[point] != 0;
        uint64_t coordinates[PRODUCT_AXES];
        for (size_t j = 0; j < PRODUCT_AXES; ++j)
            coordinates[j] = (j + point) % 2;
        for (size_t j = 0; j < PRODUCT_ACTIVE; ++j)
            coordinates[product_axes[j]] = (point >> j) & 1u;
        MeshValue *actual = pinned_point(ctx, "S23.boolean.evaluate.v1", value, coordinates, PRODUCT_AXES, NULL);
        if (domain == MESH_DOMAIN_Q)
            expect_fraction(ctx, actual, expected, 44100);
        else {
            int64_t converted;
            assert(mesh_value_get_i64(ctx, actual, &converted) == MESH_OK && converted == expected);
            mesh_value_release(actual);
        }
    }
    assert(info.terms_upper == term_count && term_count < PRODUCT_TERMS * PRODUCT_TERMS);
}

static void check_wide_products(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_Q, MESH_DOMAIN_GF2};
    const MeshRequest multiply = {.operation_id = "function.multiply"};
    MeshPolicy policy = mesh_policy_default();
    policy.result_format = "polynomial.boolean_sparse@1";
    const size_t default_work = mesh_config_default().budget.work_units;
    size_t charged[3][3] = {{0}};
    size_t rational_pinned_work = 0;
    for (size_t i = 0; i < sizeof domains / sizeof domains[0]; ++i) {
        for (size_t trial = 0; trial < 2; ++trial) {
            MeshConfig config = mesh_config_default();
            config.budget.max_terms = PRODUCT_TERMS * PRODUCT_TERMS - (trial == 0);
            config.budget.work_units = SIZE_MAX;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *left = import_wide_product_operand(ctx, domains[i], 0, false);
            MeshValue *right = import_wide_product_operand(ctx, domains[i], 1, false);
            const MeshValue *pair[] = {left, right};
            MeshValue *result = left;
            MeshAccounting before = mesh_context_usage(ctx);
            if (!trial) {
                rejected(ctx, "S23.boolean.multiply.v1", &multiply, pair, 2, &policy, left, MESH_BUDGET);
                assert(mesh_call(ctx, &multiply, pair, 2, &policy, &result) == MESH_BUDGET && result == left);
                MeshAccounting after = mesh_context_usage(ctx);
                assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            } else {
                result = invoke(ctx, "S23.boolean.multiply.v1", &multiply, pair, 2, &policy);
                charged[i][0] = mesh_context_usage(ctx).charged_work - before.charged_work;
                assert(mesh_context_usage(ctx).charged_work < default_work);
                if (domains[i] == MESH_DOMAIN_Q)
                    rational_pinned_work = mesh_context_usage(ctx).charged_work;
                check_wide_product_value(ctx, result, domains[i]);
                mesh_value_release(result);

                before = mesh_context_usage(ctx);
                assert(mesh_call(ctx, &multiply, pair, 2, &policy, &result) == MESH_OK);
                charged[i][1] = mesh_context_usage(ctx).charged_work - before.charged_work;
                check_wide_product_value(ctx, result, domains[i]);
                mesh_value_release(result);

                MeshGraph *graph = NULL;
                MeshPlan *plan = NULL;
                MeshNodeId slots[2], product;
                assert(mesh_graph_create(ctx, &graph) == MESH_OK);
                assert(mesh_graph_input(graph, 0, &slots[0]) == MESH_OK);
                assert(mesh_graph_input(graph, 1, &slots[1]) == MESH_OK);
                assert(mesh_graph_add(graph, &multiply, slots, 2, &product) == MESH_OK);
                assert(mesh_graph_set_outputs(graph, &product, 1) == MESH_OK);
                assert(mesh_plan_compile(ctx, graph, pair, 2, &policy, &plan) == MESH_OK);
                before = mesh_context_usage(ctx);
                assert(mesh_plan_run(ctx, plan, pair, 2, &result, 1) == MESH_OK);
                charged[i][2] = mesh_context_usage(ctx).charged_work - before.charged_work;
                check_wide_product_value(ctx, result, domains[i]);
                mesh_value_release(result);

                MeshValue *wrong = import_wide_product_operand(ctx, domains[i], 1, true);
                const MeshValue *mismatch[] = {left, wrong};
                rejected(ctx, "S23.boolean.multiply.v1", &multiply, mismatch, 2, &policy, left, MESH_INVALID);
                before = mesh_context_usage(ctx);
                result = left;
                assert(mesh_plan_run(ctx, plan, mismatch, 2, &result, 1) == MESH_STALE_PLAN && result == left);
                const MeshAccounting after = mesh_context_usage(ctx);
                assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
                assert(mesh_plan_run(ctx, plan, pair, 2, &result, 1) == MESH_OK);
                mesh_value_release(result);
                mesh_value_release(wrong);
                mesh_plan_release(plan);
                mesh_graph_release(graph);
                printf("registration_oracle S23.boolean.multiply.v1 inputs=%d,%d domain=%d case=wide-product checks=48\n",
                       (int)domains[i], (int)domains[i], (int)domains[i]);
            }
            mesh_value_release(right);
            mesh_value_release(left);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
    /* Each operand has common denominator 210, bounded by eight bits
     * in the base-two logarithm. Add six product bits and seven bits
     * for the numerator envelope of up to 64 merged pairs. */
    assert(rational_pinned_work > 0);
    for (size_t trial = 0; trial < 3; ++trial) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = 29 - (trial == 0);
        if (trial == 2)
            config.budget.work_units = rational_pinned_work - 1;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *left = import_wide_product_operand(ctx, MESH_DOMAIN_Q, 0, false);
        MeshValue *right = import_wide_product_operand(ctx, MESH_DOMAIN_Q, 1, false);
        const MeshValue *pair[] = {left, right};
        if (trial == 1) {
            MeshValue *result = invoke(ctx, "S23.boolean.multiply.v1", &multiply, pair, 2, &policy);
            assert(mesh_context_usage(ctx).charged_work == rational_pinned_work);
            mesh_value_release(result);
        } else {
            rejected(ctx, "S23.boolean.multiply.v1", &multiply, pair, 2, &policy, left, MESH_BUDGET);
        }
        mesh_value_release(right);
        mesh_value_release(left);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("130-axis Boolean products matched 144 exact points. Pinned/routed/reused work Z=%zu/%zu/%zu, "
           "Q=%zu/%zu/%zu, GF2=%zu/%zu/%zu.\n", charged[0][0], charged[0][1], charged[0][2],
           charged[1][0], charged[1][1], charged[1][2], charged[2][0], charged[2][1], charged[2][2]);
}

static void check_multilimb_support_product(void)
{
    const char *pin = "S23.boolean.multiply.v1";
    const MeshRequest multiply = {.operation_id = "function.multiply"};
    MeshPolicy policy = mesh_policy_default();
    policy.result_format = "polynomial.boolean_sparse@1";
    /* (1-x)/(2^65+1) times (1+y)/(2^67+3). The independent
     * denominator below is 2^132 + 3*2^65 + 2^67 + 3. */
    const uint32_t one = 1, da[] = {1, 0, 2}, db[] = {3, 0, 8};
    const uint64_t ids[] = {1, 4}, supports[][2] = {{0, 1}, {0, 2}};
    const MeshNumberInput left[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 3, da}},
        {.numerator = {-1, 1, &one}, .denominator = {1, 3, da}},
    }, right[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 3, db}},
        {.numerator = {1, 1, &one}, .denominator = {1, 3, db}},
    };
    const MeshSymbolicInput a = {2, 2, ids, supports[0], left, MESH_DOMAIN_Q};
    const MeshSymbolicInput b = {2, 2, ids, supports[1], right, MESH_DOMAIN_Q};
    const char *const expected[] = {
        "1/5444517870735015415672248135940225105923", "0",
        "2/5444517870735015415672248135940225105923", "0",
    };
    size_t faults = 0;
    for (size_t mode = 0; mode < 2; ++mode) {
        SymbolicFault allocator = {0};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.allocator = (MeshAllocator){&allocator, fault_alloc, fault_realloc, fault_free};
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *x = import_symbolic(ctx, policy.result_format, &a);
        MeshValue *y = import_symbolic(ctx, policy.result_format, &b);
        const MeshValue *args[] = {x, y};
        const size_t start = allocator.calls, live = allocator.live;
        MeshValue *answer = NULL;
        if (mode)
            assert(mesh_call(ctx, &multiply, args, 2, &policy, &answer) == MESH_OK);
        else
            answer = invoke(ctx, pin, &multiply, args, 2, &policy);
        const size_t count = allocator.calls - start;
        MeshValueInfo info;
        assert(mesh_value_describe(answer, &info) == MESH_OK && info.terms_upper == 4 && info.coefficient_bits_upper == 133);
        for (uint64_t point = 0; point < 4; ++point) {
            const uint64_t xy[] = {point & 1u, point >> 1};
            MeshValue *value = pinned_point(ctx, "S23.boolean.evaluate.v1", answer, xy, 2, NULL);
            expect_canonical(ctx, value, expected[point]);
            mesh_value_release(value);
        }
        mesh_value_release(answer);
        assert(count && allocator.live == live);
        size_t previous_work = 0;
        for (size_t turn = 1; turn <= count; ++turn) {
            const MeshAccounting before = mesh_context_usage(ctx);
            allocator.stop = allocator.calls + turn;
            answer = x;
            const MeshApiStatus status = mode ? mesh_call(ctx, &multiply, args, 2, &policy, &answer)
                : mesh_call_specialist(ctx, pin, &multiply, args, 2, &policy, &answer);
            assert(status == MESH_NOMEM && answer == x && allocator.calls >= allocator.stop && allocator.live == live);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
                   after.charged_work >= before.charged_work);
            const size_t work = after.charged_work - before.charged_work;
            assert(work >= previous_work);
            previous_work = work;
            allocator.stop = 0;
        }
        assert(previous_work > 0);
        faults += count;
        mesh_value_release(y);
        mesh_value_release(x);
        assert(mesh_context_destroy(ctx) == MESH_OK && !allocator.live);
    }
    printf("133-bit rational support product passed %zu pinned and routed allocation failures.\n", faults);
    puts("registration_oracle S23.boolean.multiply.v1 inputs=4,4 domain=4 case=multilimb-product checks=8");
}

static void check_high_degree_multilimb_product(void)
{
    enum { AXES = 130, ACTIVE = 10, BATCH_POINTS = 32, SUPPORT_A = 0x3f8, SUPPORT_B = 0x31f, UNION = 0x3ff };
    const size_t active[] = {0, 1, 17, 33, 63, 64, 65, 93, 127, 129};
    const unsigned small_supports[] = {0, SUPPORT_A, SUPPORT_B, UNION};
    uint64_t ids[AXES], supports[4][3] = {{0}};
    for (size_t a = 0; a < AXES; ++a)
        ids[a] = 37 + 5 * a;
    for (size_t i = 1; i < 4; ++i)
        for (size_t bit = 0; bit < ACTIVE; ++bit)
            if (small_supports[i] & (1u << bit))
                supports[i][active[bit] / 64] |= UINT64_C(1) << (active[bit] % 64);
    const uint32_t l[] = {5, 0, 4}, m[] = {3, 0, 16}, sum[] = {8, 0, 20};
    const uint32_t da[] = {1, 0, 2}, db[] = {3, 0, 8}, one = 1, two = 2, three = 3;
    /* Treat the two degree-seven monomials A and B as Boolean indicators.
     * ((L+MA-(L+M)B) * (-1+2A+2B-3AB)) has the four numerators
     * -L, L+M, -M and 0. The shared denominator is (2^65+1)(2^67+3). */
    const MeshNumberInput left[] = {
        {.numerator = {1, 3, l}, .denominator = {1, 3, da}},
        {.numerator = {1, 3, m}, .denominator = {1, 3, da}},
        {.numerator = {-1, 3, sum}, .denominator = {1, 3, da}},
    }, right[] = {
        {.numerator = {-1, 1, &one}, .denominator = {1, 3, db}},
        {.numerator = {1, 1, &two}, .denominator = {1, 3, db}},
        {.numerator = {1, 1, &two}, .denominator = {1, 3, db}},
        {.numerator = {-1, 1, &three}, .denominator = {1, 3, db}},
    };
    const MeshSymbolicInput a = {AXES, 3, ids, supports[0], left, MESH_DOMAIN_Q};
    const MeshSymbolicInput b = {AXES, 4, ids, supports[0], right, MESH_DOMAIN_Q};
    const char *const expected[] = {
        "-24595658764946068823/1814839290245005138557416045313408368641",
        "368934881474191032328/5444517870735015415672248135940225105923",
        "-295147905179352825859/5444517870735015415672248135940225105923",
        "0",
    };
    const char *pin = "S23.boolean.multiply.v1";
    const MeshRequest multiply = {.operation_id = "function.multiply"};
    MeshPolicy policy = mesh_policy_default();
    policy.result_format = "polynomial.boolean_sparse@1";
    for (size_t mode = 0; mode < 2; ++mode) {
        /* Separate contexts keep the cumulative work inside native
         * size_t while checking all 1,024 points in each call mode. */
        for (unsigned batch = 0; batch <= (UNION + 1) / BATCH_POINTS; ++batch) {
            MeshConfig config = mesh_config_default();
            config.budget.work_units = SIZE_MAX;
            config.budget.max_terms = batch ? 12 : 11;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *x = import_symbolic(ctx, policy.result_format, &a);
            MeshValue *y = import_symbolic(ctx, policy.result_format, &b);
            const MeshValue *args[] = {x, y};
            const MeshAccounting before = mesh_context_usage(ctx);
            MeshValue *answer = x;
            const MeshApiStatus status = mode ? mesh_call(ctx, &multiply, args, 2, &policy, &answer)
                : mesh_call_specialist(ctx, pin, &multiply, args, 2, &policy, &answer);
            if (!batch) {
                const MeshAccounting after = mesh_context_usage(ctx);
                assert(status == MESH_BUDGET && answer == x && after.live_bytes == before.live_bytes &&
                       after.emitted_bytes == before.emitted_bytes);
            } else {
                MeshValueInfo info;
                assert(status == MESH_OK && answer != x && mesh_value_describe(answer, &info) == MESH_OK);
                assert(info.logical_axis_count == AXES && info.terms_upper == 4 && info.coefficient_bits_upper == 133);
                for (unsigned point = BATCH_POINTS * (batch - 1); point < BATCH_POINTS * batch; ++point) {
                    uint64_t coords[AXES];
                    for (size_t i = 0; i < AXES; ++i) coords[i] = (i + point) & 1u;
                    for (size_t bit = 0; bit < ACTIVE; ++bit) coords[active[bit]] = (point >> bit) & 1u;
                    const unsigned term = ((point & SUPPORT_A) == SUPPORT_A) + 2 * ((point & SUPPORT_B) == SUPPORT_B);
                    MeshValue *value = pinned_point(ctx, "S23.boolean.evaluate.v1", answer, coords, AXES, NULL);
                    expect_canonical(ctx, value, expected[term]);
                    mesh_value_release(value);
                }
                mesh_value_release(answer);
            }
            mesh_value_release(y);
            mesh_value_release(x);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
    puts("130-axis degree-ten rational product passed 2,048 exact point checks and both adjacent term caps.");
    puts("registration_oracle S23.boolean.multiply.v1 inputs=4,4 domain=4 case=high-degree-multilimb checks=2048");
}

static const size_t degree_active[] = {0, 2, 17, 63, 64, 65, 127, 129};
static const MeshRequest degree_forward = {.operation_id = "convert.walsh"};
static const MeshRequest degree_reverse = {.operation_id = "convert.polynomial_boolean"};

static void degree_layout(uint64_t ids[BRIDGE_WIDE_AXES], uint64_t mask[3], size_t degree, uint64_t subset)
{
    for (size_t a = 0; a < BRIDGE_WIDE_AXES; ++a)
        ids[a] = 5 + 5 * a;
    memset(mask, 0, 3 * sizeof *mask);
    for (size_t bit = 0; bit < degree; ++bit) {
        const size_t axis = degree_active[bit];
        mask[axis / 64] |= ((subset >> bit) & 1u) << (axis % 64);
    }
}

static MeshValue *degree_source(MeshContext *ctx, size_t degree)
{
    uint64_t ids[BRIDGE_WIDE_AXES], mask[3];
    const uint32_t five = 5, seven = 7;
    const MeshNumberInput coefficient = {.numerator = {-1, 1, &five}, .denominator = {1, 1, &seven}};
    degree_layout(ids, mask, degree, (UINT64_C(1) << degree) - 1);
    const MeshSymbolicInput input = {BRIDGE_WIDE_AXES, 1, ids, mask, &coefficient, MESH_DOMAIN_Q};
    return import_symbolic(ctx, "polynomial.boolean_sparse@1", &input);
}

static void verify_degree_point(MeshContext *ctx, size_t degree, uint64_t point, MeshValue *spectrum, MeshValue *restored)
{
    uint64_t ids[BRIDGE_WIDE_AXES], mask[3], coordinate[BRIDGE_WIDE_AXES] = {0};
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshRequest inner = {.operation_id = "function.inner_mean"};
    degree_layout(ids, mask, degree, point);
    const MeshSymbolicInput input = {BRIDGE_WIDE_AXES, 1, ids, mask, &unit, MESH_DOMAIN_Q};
    MeshValue *basis = import_symbolic(ctx, "function.walsh@1", &input);
    const MeshValue *factors[] = {spectrum, basis};
    const uint64_t points = UINT64_C(1) << degree;
    expect_fraction(ctx, invoke(ctx, "S24.walsh.inner_mean.v1", &inner, factors, 2, NULL),
                    -5 * character(point, points - 1), 7 * (int64_t)points);
    mesh_value_release(basis);

    for (size_t b = 0; b < degree; ++b)
        coordinate[degree_active[b]] = (point >> b) & 1u;
    expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", restored, coordinate, BRIDGE_WIDE_AXES, NULL),
                    point == points - 1 ? -5 : 0, 7);
}

static void check_degree_roundtrips(void)
{
    size_t work[3], candidates = 81;
    for (size_t i = 0; i < 3; ++i, candidates *= 9) {
        const size_t degree = 4 + 2 * i;
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.budget.max_terms = candidates;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *source = degree_source(ctx, degree);
        MeshValue *spectrum = call_unary(ctx, source, "B07.boolean.walsh.v1", degree_forward.operation_id);
        MeshValue *restored = call_unary(ctx, spectrum, "B08.walsh.boolean.v1", degree_reverse.operation_id);
        work[i] = mesh_context_usage(ctx).charged_work;
        MeshValueInfo info;
        assert(mesh_value_describe(spectrum, &info) == MESH_OK && info.terms_upper == ((size_t)1 << degree));
        assert(mesh_value_describe(restored, &info) == MESH_OK && info.terms_upper == 1);
        for (uint64_t point = 0; point < (UINT64_C(1) << degree); ++point)
            verify_degree_point(ctx, degree, point, spectrum, restored);
        mesh_value_release(restored);
        mesh_value_release(spectrum);
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }

    for (size_t trial = 0; trial < 3; ++trial) {
        MeshConfig config = mesh_config_default();
        const size_t degree = trial ? 8 : 6;
        config.budget.max_terms = trial == 1 ? 6560 : trial == 2 ? 6561 : 729;
        if (trial)
            config.budget.work_units = trial == 2 ? work[2] - 1 : SIZE_MAX;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *source = degree_source(ctx, degree);
        MeshValue *spectrum = call_unary(ctx, source, "B07.boolean.walsh.v1", degree_forward.operation_id);
        const MeshValue *args[] = {spectrum};
        if (trial) {
            rejected(ctx, "B08.walsh.boolean.v1", &degree_reverse, args, 1, NULL, source, MESH_BUDGET);
        } else {
            MeshValue *restored = invoke(ctx, "B08.walsh.boolean.v1", &degree_reverse, args, 1, NULL);
            assert(mesh_context_usage(ctx).charged_work == work[1]);
            verify_degree_point(ctx, degree, 63, spectrum, restored);
            mesh_value_release(restored);
        }
        mesh_value_release(spectrum);
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }

    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.max_terms = 6561;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *source = degree_source(ctx, 8), *spectrum = NULL, *restored = NULL;
    const MeshValue *inputs[] = {source};
    assert(mesh_call(ctx, &degree_forward, inputs, 1, NULL, &spectrum) == MESH_OK);
    const MeshValue *spectra[] = {spectrum};
    assert(mesh_call(ctx, &degree_reverse, spectra, 1, NULL, &restored) == MESH_OK);
    verify_degree_point(ctx, 8, 255, spectrum, restored);
    mesh_value_release(restored);
    mesh_value_release(spectrum);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    source = degree_source(ctx, 8);
    const MeshValue *plan_inputs[] = {source};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, outputs[2];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, &degree_forward, &slot, 1, &outputs[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &degree_reverse, &outputs[0], 1, &outputs[1]) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, outputs, 2) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, plan_inputs, 1, NULL, &plan) == MESH_OK);
    MeshValue *answers[2] = {NULL, NULL};
    assert(mesh_plan_run(ctx, plan, plan_inputs, 1, answers, 2) == MESH_OK);
    verify_degree_point(ctx, 8, 0, answers[0], answers[1]);
    verify_degree_point(ctx, 8, 255, answers[0], answers[1]);
    mesh_value_release(answers[1]);
    mesh_value_release(answers[0]);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("Degree 4/6/8 B07-B08 round trips matched all 672 coefficients and points. Charged work %zu/%zu/%zu.\n",
           work[0], work[1], work[2]);
    puts("registration_oracle B07.boolean.walsh.v1 inputs=4 domain=4 case=degree-roundtrip checks=336");
    puts("registration_oracle B08.walsh.boolean.v1 inputs=4 domain=4 case=degree-roundtrip checks=336");
}

static void check_bridge_denominator_signature(void)
{
    const uint64_t ids[] = {0, 3}, masks[] = {0, 3};
    const uint32_t one = 1, five = 5, seven = 7;
    MeshNumberInput coefficients[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &five}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &five}},
    };
    const MeshSymbolicInput descriptor = {2, 2, ids, masks, coefficients, MESH_DOMAIN_Q};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *source = import_symbolic(ctx, "polynomial.boolean_sparse@1", &descriptor);
    coefficients[1].denominator.limbs = &seven;
    MeshValue *wider = import_symbolic(ctx, "polynomial.boolean_sparse@1", &descriptor);
    coefficients[0].denominator.limbs = &seven;
    MeshValue *same_bound = import_symbolic(ctx, "polynomial.boolean_sparse@1", &descriptor);
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, output;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, &degree_forward, &slot, 1, &output) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
    const MeshValue *args[] = {source};
    assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
    MeshValue *result = source;
    args[0] = wider;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_STALE_PLAN && result == source);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    args[0] = same_bound;
    const uint64_t point[] = {1, 1};
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
    expect_fraction(ctx, pinned_point(ctx, "S24.walsh.evaluate.v1", result, point, 2, NULL), 2, 7);
    mesh_value_release(result);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(same_bound);
    mesh_value_release(wider);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

enum { MULTILIMB_BRIDGE_POINTS = 256, MULTILIMB_BRIDGE_FORWARD = 320, MULTILIMB_BRIDGE_REVERSE = 3645 };
static const uint64_t multilimb_supports[] = {252, 254, 127};
static const int64_t multilimb_scaled[] = {15, -21, 35};

static MeshValue *multilimb_bridge_source(MeshContext *ctx, uint64_t ids[BRIDGE_WIDE_AXES])
{
    uint64_t masks[3][3];
    const uint32_t value[] = {1, 0, 1}, divisors[] = {7, 5, 3};
    MeshNumberInput coefficients[3];
    for (size_t i = 0; i < 3; ++i) {
        degree_layout(ids, masks[i], 8, multilimb_supports[i]);
        coefficients[i] = (MeshNumberInput){.numerator = {i == 1 ? -1 : 1, 3, value},
                                            .denominator = {1, 1, &divisors[i]}};
    }
    const MeshSymbolicInput input = {BRIDGE_WIDE_AXES, 3, ids, &masks[0][0], coefficients, MESH_DOMAIN_Q};
    return import_symbolic(ctx, "polynomial.boolean_sparse@1", &input);
}

static void verify_multilimb_bridge(MeshContext *ctx, MeshValue *spectrum, MeshValue *restored, MeshValue *cp)
{
    const MeshRequest inner = {.operation_id = "function.inner_mean"};
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    int64_t values[MULTILIMB_BRIDGE_POINTS];
    for (unsigned point = 0; point < MULTILIMB_BRIDGE_POINTS; ++point)
        values[point] = monomial_value(point, multilimb_supports, multilimb_scaled, 3);
    for (unsigned point = 0; point < MULTILIMB_BRIDGE_POINTS; ++point) {
        uint64_t ids[BRIDGE_WIDE_AXES], mask[3], coordinate[BRIDGE_WIDE_AXES] = {0};
        int64_t expected = 0;
        for (unsigned x = 0; x < MULTILIMB_BRIDGE_POINTS; ++x)
            expected += values[x] * character(point, x);
        degree_layout(ids, mask, 8, point);
        const MeshSymbolicInput probe = {BRIDGE_WIDE_AXES, 1, ids, mask, &unit, MESH_DOMAIN_Q};
        MeshValue *basis = import_symbolic(ctx, "function.walsh@1", &probe);
        const MeshValue *args[] = {spectrum, basis};
        expect_wide_bridge_value(ctx, invoke(ctx, "S24.walsh.inner_mean.v1", &inner, args, 2, NULL),
                                 expected, 105 * MULTILIMB_BRIDGE_POINTS);
        mesh_value_release(basis);
        for (size_t bit = 0; bit < 8; ++bit)
            coordinate[degree_active[bit]] = (point >> bit) & 1u;
        expect_wide_bridge_value(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", restored, coordinate,
                                                BRIDGE_WIDE_AXES, NULL), values[point], 105);
        /* Inspect the five assignments that activate at least one large support. */
        if (values[point])
            expect_wide_bridge_value(ctx, pinned_point(ctx, "S15.cp.evaluate.v1", cp, coordinate,
                                                      BRIDGE_WIDE_AXES, NULL), values[point], 105);
    }
}

static void verify_multilimb_bridge_total(MeshContext *ctx, MeshValue *cp)
{
    MeshValue *sum = call_unary(ctx, cp, "S15.cp.sum.v1", "function.sum");
    /* Two degree-seven supports and one degree-six support give
     * 44*(2^64+1)*2^123 / 105. */
    expect_canonical(ctx, sum, "8631014886156686050742098711426831709402878821356728745984/105");
    mesh_value_release(sum);
}

static void check_multilimb_bridge_chain(void)
{
    const char *forward = "B07.boolean.walsh.v1", *reverse = "B08.walsh.boolean.v1", *separate = "B09.boolean.cp.v1";
    const MeshRequest to_cp = {.operation_id = "convert.cp"};
    size_t work[2] = {0};
    for (size_t trial = 0; trial < 6; ++trial) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.budget.max_terms = trial == 0 ? MULTILIMB_BRIDGE_FORWARD - 1 : MULTILIMB_BRIDGE_REVERSE - (trial == 1);
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        uint64_t ids[BRIDGE_WIDE_AXES];
        MeshValue *source = multilimb_bridge_source(ctx, ids);
        const MeshValue *args[] = {source};
        if (!trial) {
            rejected(ctx, forward, &degree_forward, args, 1, NULL, source, MESH_BUDGET);
        } else {
            const bool pinned = trial == 1 || trial == 2 || trial == 4;
            MeshValue *spectrum = symbolic_conversion_choice(ctx, pinned, forward, &degree_forward, args, "function.walsh@1");
            const MeshValue *spectra[] = {spectrum};
            if (trial == 1) {
                rejected(ctx, reverse, &degree_reverse, spectra, 1, NULL, source, MESH_BUDGET);
            } else {
                MeshValue *restored = symbolic_conversion_choice(ctx, pinned, reverse, &degree_reverse,
                                                                 spectra, "polynomial.boolean_sparse@1");
                MeshValueInfo info;
                assert(mesh_value_describe(spectrum, &info) == MESH_OK && info.terms_upper == 192);
                assert(mesh_value_describe(restored, &info) == MESH_OK && info.terms_upper == 3);
                const MeshValue *poly[] = {restored};
                MeshValue *cp = symbolic_conversion_choice(ctx, pinned, separate, &to_cp, poly, "function.cp@1");
                assert(mesh_value_describe(cp, &info) == MESH_OK && info.rank_upper == 3);
                if (trial < 4) {
                    work[trial - 2] = mesh_context_usage(ctx).charged_work;
                    verify_multilimb_bridge(ctx, spectrum, restored, cp);
                } else {
                    /* The total and exhaustive point checks use fresh
                     * contexts so their combined work fits native sizes. */
                    verify_multilimb_bridge_total(ctx, cp);
                }
                mesh_value_release(cp);
                mesh_value_release(restored);
            }
            mesh_value_release(spectrum);
        }
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("Overlapping degree-seven bridges verified 1024 coefficients and points at %zu/%zu pinned/routed work.\n",
           work[0], work[1]);
    puts("registration_oracle B07.boolean.walsh.v1 inputs=4 domain=4 case=overlapping-large-supports checks=512");
    puts("registration_oracle B08.walsh.boolean.v1 inputs=4 domain=4 case=overlapping-large-supports checks=512");
    puts("registration_oracle B09.boolean.cp.v1 inputs=4 domain=4 case=overlapping-large-supports checks=12");
}

static void check_multilimb_bridge_plan(void)
{
    /* Repeated ceiling of 3/2 times the 320-candidate forward bound. */
    const size_t planned_candidates = 5468;
    for (size_t trial = 0; trial < 2; ++trial) {
        MeshConfig config = mesh_config_default();
        config.budget.max_terms = planned_candidates - (trial == 0);
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        uint64_t ids[BRIDGE_WIDE_AXES];
        MeshValue *source = multilimb_bridge_source(ctx, ids);
        const MeshValue *inputs[] = {source};
        MeshGraph *graph = NULL;
        MeshPlan *plan = NULL;
        MeshNodeId slot, outputs[2];
        assert(mesh_graph_create(ctx, &graph) == MESH_OK);
        assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
        assert(mesh_graph_add(graph, &degree_forward, &slot, 1, &outputs[0]) == MESH_OK);
        assert(mesh_graph_add(graph, &degree_reverse, &outputs[0], 1, &outputs[1]) == MESH_OK);
        assert(mesh_graph_set_outputs(graph, outputs, 2) == MESH_OK);
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = mesh_plan_compile(ctx, graph, inputs, 1, NULL, &plan);
        if (trial) {
            assert(status == MESH_OK);
            MeshBlob explanation = {0};
            assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
            assert(strstr(explanation.data, "B07.boolean.walsh.v1") && strstr(explanation.data, "B08.walsh.boolean.v1"));
            mesh_blob_release(ctx, &explanation);
            MeshValue *answers[2] = {NULL, NULL};
            assert(mesh_plan_run(ctx, plan, inputs, 1, answers, 2) == MESH_OK);
            MeshValueInfo info;
            assert(mesh_value_describe(answers[0], &info) == MESH_OK && info.terms_upper == 192);
            assert(mesh_value_describe(answers[1], &info) == MESH_OK && info.terms_upper == 3);
            uint64_t point[BRIDGE_WIDE_AXES] = {0};
            for (size_t i = 0; i < 8; ++i)
                point[degree_active[i]] = 1;
            const int64_t expected = monomial_value(255, multilimb_supports, multilimb_scaled, 3);
            expect_wide_bridge_value(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", answers[1], point,
                                                      BRIDGE_WIDE_AXES, NULL), expected, 105);
            expect_wide_bridge_value(ctx, pinned_point(ctx, "S24.walsh.evaluate.v1", answers[0], point,
                                                      BRIDGE_WIDE_AXES, NULL), expected, 105);
            mesh_value_release(answers[1]);
            mesh_value_release(answers[0]);
        } else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(status == MESH_BUDGET && plan == NULL && after.live_bytes == before.live_bytes &&
                   after.emitted_bytes == before.emitted_bytes);
        }
        mesh_plan_release(plan);
        mesh_graph_release(graph);
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    puts("Observed multi-output bridge plan passed adjacent 5467/5468 candidate caps.");
}

static void check_bridge_degree_overflow(void)
{
    uint64_t ids[BRIDGE_WIDE_AXES], mask[] = {UINT64_MAX, 1, 0};
    for (size_t a = 0; a < BRIDGE_WIDE_AXES; ++a)
        ids[a] = 9 + 2 * a;
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshSymbolicInput descriptor = {BRIDGE_WIDE_AXES, 1, ids, mask, &unit, MESH_DOMAIN_Z};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *polynomial = import_symbolic(ctx, "polynomial.boolean_sparse@1", &descriptor);
    MeshValue *spectrum = import_symbolic(ctx, "function.walsh@1", &descriptor);
    const MeshValue *args[] = {polynomial};
    rejected(ctx, "B07.boolean.walsh.v1", &degree_forward, args, 1, NULL, polynomial, MESH_BUDGET);
    args[0] = spectrum;
    rejected(ctx, "B08.walsh.boolean.v1", &degree_reverse, args, 1, NULL, spectrum, MESH_BUDGET);
    mesh_value_release(spectrum);
    mesh_value_release(polynomial);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void)
{
    check_degree_roundtrips();
    check_bridge_denominator_signature();
    check_multilimb_bridge_chain();
    check_multilimb_bridge_plan();
    check_bridge_degree_overflow();
    check_wide_products();
    check_multilimb_support_product();
    check_high_degree_multilimb_product();
    check_fixed_width_symbolic();
    check_walsh_alternate_domains();
    check_routed_polynomial_and_bridges();
    symbolic_resource_matrix();
    check_symbolic_bridge_plan_rollback();
    rational_mixed_degree();
    gf2_polynomial();
    sparse_expectation_bound();
    walsh_inner_bound();
    interval_walsh();
    rational_inverse_and_conversion();
    multiword_bridges_and_malformed();
    wide_bridge_caps();
    check_wide_symbolic_bridges();
    check_bridge_candidate_replay();
    symbolic_fault_sweeps();
    check_rectangular_walsh_pullback();
    check_walsh_merge_width();
    check_signed_conversions();
    check_zero_axis_conversions();
    check_expansion_caps();
    MeshContext *ctx = NULL;
    MeshValue *f = NULL, *g = NULL, *sum = NULL, *prod = NULL, *deriv = NULL;
    uint64_t ids[] = {0, 1}, masks[] = {2, 3};
    uint32_t two = 2, three = 3;
    MeshNumberInput coeffs[] = {{.numerator = {1, 1, &three}}, {.numerator = {1, 1, &two}}};
    MeshSymbolicInput input = {2, 2, ids, masks, coeffs, MESH_DOMAIN_Z};
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &input, sizeof input, &f) == MESH_OK);
    assert(eval(ctx, f, 0, 0) == 0 && eval(ctx, f, 0, 1) == 3 && eval(ctx, f, 1, 1) == 5);
    const MeshValue *both[] = {f, f};
    MeshRequest add = {"function.add", NULL, 0}, mul = {"function.multiply", NULL, 0};
    assert(mesh_call(ctx, &add, both, 2, NULL, &sum) == MESH_OK);
    assert(mesh_call(ctx, &mul, both, 2, NULL, &prod) == MESH_OK);
    assert(eval(ctx, sum, 1, 1) == 10 && eval(ctx, prod, 0, 1) == 9 && eval(ctx, prod, 1, 1) == 25);
    MeshAttr axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 0};
    MeshRequest partial = {"calculus.partial", &axis, 1};
    const MeshValue *single[] = {f};
    assert(mesh_call(ctx, &partial, single, 1, NULL, &deriv) == MESH_OK);
    assert(eval(ctx, deriv, 0, 0) == 0 && eval(ctx, deriv, 0, 1) == 2);
    MeshValue *cp = NULL;
    MeshRequest to_cp = {"convert.cp", NULL, 0};
    assert(mesh_call(ctx, &to_cp, single, 1, NULL, &cp) == MESH_OK);
    for (uint64_t x = 0; x < 2; x++)
        for (uint64_t y = 0; y < 2; y++)
            assert(eval(ctx, cp, x, y) == eval(ctx, f, x, y));
    mesh_value_release(cp);
    MeshValue *spectrum = NULL, *roundtrip = NULL;
    MeshRequest to_w = {"convert.walsh", NULL, 0}, to_p = {"convert.polynomial_boolean", NULL, 0};
    MeshApiStatus check = mesh_call(ctx, &to_w, single, 1, NULL, &spectrum);
    if (check != MESH_OK) {
        MeshDiagnostic diag = mesh_context_diagnostic(ctx);
        fprintf(stderr, "convert: %d %s\n", check, diag.message);
    }
    assert(check == MESH_OK);
    const MeshValue *sp[] = {spectrum};
    assert(mesh_call(ctx, &to_p, sp, 1, NULL, &roundtrip) == MESH_OK);
    for (uint64_t x = 0; x < 2; x++)
        for (uint64_t y = 0; y < 2; y++)
            assert(eval(ctx, roundtrip, x, y) == eval(ctx, f, x, y));
    mesh_value_release(roundtrip);
    mesh_value_release(spectrum);
    uint64_t ns[] = {1, 1}, ds[] = {2, 2};
    MeshAttr ps[] = {{.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ns, 2}},
                     {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ds, 2}}};
    MeshRequest expectation = {"distribution.expectation", ps, 2};
    MeshValue *mean = NULL;
    int64_t value = 0;
    assert(mesh_call(ctx, &expectation, single, 1, NULL, &mean) == MESH_OK);
    assert(mesh_value_get_i64(ctx, mean, &value) == MESH_OK && value == 2);
    mesh_value_release(mean);
    uint64_t zero[] = {0, 0}, one[] = {2, 2}, denominators[] = {1, 1};
    MeshAttr box[] = {
        {.key = "lower_numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {zero, 2}},
        {.key = "lower_denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {denominators, 2}},
        {.key = "upper_numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {one, 2}},
        {.key = "upper_denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {denominators, 2}}};
    MeshRequest integral = {"calculus.box_integral", box, 4};
    MeshValue *area = NULL;
    assert(mesh_call(ctx, &integral, single, 1, NULL, &area) == MESH_OK);
    assert(mesh_value_get_i64(ctx, area, &value) == MESH_OK && value == 2);
    mesh_value_release(area);
    uint64_t wm[] = {0, 1};
    MeshNumberInput wc[] = {{.numerator = {1, 1, &three}}, {.numerator = {1, 1, &two}}};
    MeshSymbolicInput walsh = {2, 2, ids, wm, wc, MESH_DOMAIN_Z};
    assert(mesh_value_import(ctx, "function.walsh@1", &walsh, sizeof walsh, &g) == MESH_OK);
    assert(eval(ctx, g, 0, 1) == 5 && eval(ctx, g, 1, 1) == 1);
    const MeshValue *wg[] = {g, g};
    MeshValue *wt = NULL, *wmn = NULL, *wl = NULL, *wp = NULL;
    MeshRequest wsum = {"function.sum", NULL, 0}, inner = {"function.inner_mean", NULL, 0},
                lap = {"spectral.hypercube_laplacian", NULL, 0};
    assert(mesh_call_specialist(ctx, "S24.walsh.sum.v1", &wsum, wg, 1, NULL, &wt) == MESH_OK);
    assert(mesh_value_get_i64(ctx, wt, &value) == MESH_OK && value == 12);
    assert(mesh_call_specialist(ctx, "S24.walsh.inner_mean.v1", &inner, wg, 2, NULL, &wmn) == MESH_OK);
    assert(mesh_value_get_i64(ctx, wmn, &value) == MESH_OK && value == 13);
    assert(mesh_call_specialist(ctx, "S24.walsh.laplacian.v1", &lap, wg, 1, NULL, &wl) == MESH_OK);
    assert(eval(ctx, wl, 0, 1) == 4 && eval(ctx, wl, 1, 1) == -4);
    assert(mesh_call_specialist(ctx, "S24.walsh.multiply.v1", &mul, wg, 2, NULL, &wp) == MESH_OK);
    assert(eval(ctx, wp, 0, 1) == 25 && eval(ctx, wp, 1, 1) == 1);
    mesh_value_release(wp);
    mesh_value_release(wl);
    mesh_value_release(wmn);
    mesh_value_release(wt);
    uint64_t matrix[] = {2, 1}, bias[] = {1};
    MeshAffineGF2Input affine = {2, 2, ids, ids, matrix, bias};
    MeshValue *map = NULL, *pulled = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &map) == MESH_OK);
    const MeshValue *pullin[] = {g, map};
    MeshRequest pull = {"function.pullback", NULL, 0};
    assert(mesh_call(ctx, &pull, pullin, 2, NULL, &pulled) == MESH_OK);
    for (uint64_t x = 0; x < 2; x++)
        for (uint64_t y = 0; y < 2; y++)
            assert(eval(ctx, pulled, x, y) == eval(ctx, g, y ^ 1, x));
    mesh_value_release(pulled);
    mesh_value_release(map);
    uint64_t single_mask[] = {1};
    MeshNumberInput single_coeff[] = {{.numerator = {1, 1, &two}}};
    MeshSymbolicInput qin = {2, 1, ids, single_mask, single_coeff, MESH_DOMAIN_Q};
    MeshValue *q = NULL, *inv = NULL, *noised = NULL;
    assert(mesh_value_import(ctx, "function.walsh@1", &qin, sizeof qin, &q) == MESH_OK);
    const MeshValue *qi[] = {q};
    MeshRequest inverse = {"spectral.hypercube_inverse", NULL, 0};
    assert(mesh_call_specialist(ctx, "S24.walsh.inverse.v1", &inverse, qi, 1, NULL, &inv) == MESH_OK);
    assert(eval(ctx, inv, 0, 0) == 1 && eval(ctx, inv, 1, 0) == -1);
    MeshAttr rho[] = {{.key = "numerator", .kind = MESH_ATTR_I64, .as.i64 = 1},
                      {.key = "denominator", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    MeshRequest noise = {"spectral.noise", rho, 2};
    check = mesh_call_specialist(ctx, "S24.walsh.noise.v1", &noise, qi, 1, NULL, &noised);
    if (check != MESH_OK)
        fprintf(stderr, "noise: %d\n", check);
    assert(check == MESH_OK);
    assert(eval(ctx, noised, 0, 0) == 1 && eval(ctx, noised, 1, 0) == -1);
    mesh_value_release(noised);
    mesh_value_release(inv);
    mesh_value_release(q);
    MeshNumberInput ic[] = {{.interval = {2.0, 2.0}}};
    MeshSymbolicInput interval = {2, 1, ids, single_mask, ic, MESH_DOMAIN_INTERVAL};
    MeshValue *iv = NULL, *ir = NULL;
    assert(mesh_value_import(ctx, "function.walsh@1", &interval, sizeof interval, &iv) == MESH_OK);
    const uint64_t ip[] = {1, 0};
    MeshAttr ia = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ip, 2}};
    MeshRequest ie = {"function.evaluate", &ia, 1};
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const MeshValue *ivi[] = {iv};
    MeshInterval result;
    assert(mesh_call(ctx, &ie, ivi, 1, &enclosed, &ir) == MESH_OK);
    assert(mesh_value_get_interval(ctx, ir, &result) == MESH_OK && result.lower <= -2 &&
           result.upper >= -2);
    mesh_value_release(ir);
    mesh_value_release(iv);
    MeshSymbolicInput qdc = {2, 2, ids, wm, wc, MESH_DOMAIN_Q};
    MeshValue *dc = NULL, *bad = NULL;
    assert(mesh_value_import(ctx, "function.walsh@1", &qdc, sizeof qdc, &dc) == MESH_OK);
    const MeshValue *dci[] = {dc};
    assert(mesh_call(ctx, &inverse, dci, 1, NULL, &bad) != MESH_OK && bad == NULL);
    mesh_value_release(dc);
    uint64_t dup[] = {1, 1};
    MeshSymbolicInput invalid = {2, 2, ids, dup, wc, MESH_DOMAIN_Z};
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &invalid, sizeof invalid, &bad) ==
           MESH_INVALID);
    ds[0] = 0;
    assert(mesh_call(ctx, &expectation, single, 1, NULL, &bad) != MESH_OK && bad == NULL);
    ds[0] = 2;
    mesh_value_release(g);
    mesh_value_release(deriv);
    mesh_value_release(prod);
    mesh_value_release(sum);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return 0;
}
