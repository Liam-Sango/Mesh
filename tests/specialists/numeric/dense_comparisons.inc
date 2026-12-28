static int64_t interpolation_cubic(int64_t x)
{
    return x * x * x - 2 * x + 3;
}

static void rational_interpolation_growth(void)
{
    enum { N = 8 };
    const int64_t sites[N] = {0, 2, -1, 4, 1, 3, -2, 6};
    uint32_t node_limbs[N], value_limbs[N];
    MeshNumberInput nodes[N] = {0}, values[N] = {0};
    for (size_t i = 0; i < N; ++i) {
        const int64_t site = sites[i], y = interpolation_cubic(site);
        node_limbs[i] = (uint32_t)(site < 0 ? -site : site);
        if (site)
            nodes[i].numerator = (MeshIntegerInput){site < 0 ? -1 : 1, 1, &node_limbs[i]};
        value_limbs[i] = (uint32_t)(y < 0 ? -y : y);
        values[i].numerator = (MeshIntegerInput){y < 0 ? -1 : 1, 1, &value_limbs[i]};
    }
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, N, NULL, nodes}, y = {MESH_DOMAIN_Q, N, NULL, values};
    const MeshRequest interpolate = {.operation_id = "polynomial.interpolate"};
    const MeshRequest monomial = {.operation_id = "polynomial.to_monomial"};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *nx = numeric_value(ctx, "vector.number@1", &x, sizeof x);
    MeshValue *ny = numeric_value(ctx, "vector.number@1", &y, sizeof y);
    const MeshValue *args[] = {nx, ny};
    MeshValue *code = numeric_call(ctx, "S40.interpolate.v1", &interpolate, args, 2, NULL);
    const MeshValue *converted[] = {code};
    MeshValue *poly = numeric_call(ctx, "S40.monomial.v1", &monomial, converted, 1, NULL);
    MeshValueInfo info;
    assert(mesh_value_describe(poly, &info) == MESH_OK && info.terms_upper == 3);
    const int64_t queries[] = {-5, -3, 0, 5, 8};
    for (size_t i = 0; i < sizeof queries / sizeof *queries; ++i) {
        const int64_t q = queries[i];
        const uint32_t magnitude = (uint32_t)(q < 0 ? -q : q);
        const MeshNumberInput point = {.numerator = {q < 0 ? -1 : q > 0, q != 0, &magnitude}};
        MeshValue *query = numeric_value(ctx, "scalar.rational@1", &point, sizeof point);
        const MeshValue *evaluation[] = {poly, query};
        MeshValue *out = numeric_call(ctx, "S25.poly.evaluate.v1", &evaluate, evaluation, 2, NULL);
        char expected[32];
        snprintf(expected, sizeof expected, "%" PRId64, interpolation_cubic(q));
        check_rational_text(ctx, out, expected);
        mesh_value_release(out);
        mesh_value_release(query);
    }
    mesh_value_release(poly);
    mesh_value_release(code);
    mesh_value_release(ny);
    mesh_value_release(nx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void wide_interpolation_coefficients(void)
{
    const uint32_t one = 1, three = 3, wide[] = {2, 0, 1};
    const MeshNumberInput zero = {0}, minus_one = {.numerator = {-1, 1, &one}};
    const MeshNumberInput nodes[] = {zero, {.numerator = {1, 1, &one}}};
    const MeshNumberInput values[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
        {.numerator = {1, 3, wide}, .denominator = {1, 1, &three}},
    };
    const MeshNumericVectorInput nx = {MESH_DOMAIN_Q, 2, NULL, nodes}, vy = {MESH_DOMAIN_Q, 2, NULL, values};
    const MeshRequest interpolate = {.operation_id = "polynomial.interpolate"};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *x = numeric_value(ctx, "vector.number@1", &nx, sizeof nx);
    MeshValue *y = numeric_value(ctx, "vector.number@1", &vy, sizeof vy);
    const MeshValue *args[] = {x, y};
    MeshValue *poly = numeric_call(ctx, "S40.interpolate.v1", &interpolate, args, 2, NULL);
    MeshValueInfo info;
    assert(mesh_value_describe(poly, &info) == MESH_OK && info.coefficient_bits_upper == 65);
    MeshValue *query = numeric_value(ctx, "scalar.rational@1", &minus_one, sizeof minus_one);
    const MeshValue *query_args[] = {poly, query};
    MeshValue *answer = numeric_call(ctx, "S40.evaluate.v1", &evaluate, query_args, 2, NULL);
    /* Linear extrapolation to -1 gives 2f(0) - f(1), or -2^64/3. */
    check_rational_text(ctx, answer, "-18446744073709551616/3");
    mesh_value_release(answer);
    mesh_value_release(query);
    mesh_value_release(poly);
    mesh_value_release(y);
    mesh_value_release(x);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

enum { DENSE_POLYNOMIAL_TERMS = 8 };
static const int64_t dense_coefficients[] = {3, -2, 5, 1, -3, 2, -1, 1};
static const int64_t dense_node_numerators[] = {1, -2, -3, 0, 3, 1, 2, -1};
static const uint32_t dense_node_denominators[] = {2, 3, 2, 1, 4, 3, 1, 2};

static MeshNumberInput dense_rational_atom(int64_t numerator, uint32_t *magnitude, const uint32_t *denominator)
{
    const uint64_t absolute = numerator < 0 ? (uint64_t)(-numerator) : (uint64_t)numerator;
    assert(absolute <= UINT32_MAX);
    *magnitude = (uint32_t)absolute;
    return (MeshNumberInput){.numerator = {numerator < 0 ? -1 : numerator > 0, numerator != 0, magnitude},
                             .denominator = {1, 1, denominator}};
}

static int64_t dense_polynomial_sample(int64_t x, uint32_t divisor, uint32_t *denominator)
{
    int64_t scale = 1;
    for (size_t i = 1; i < DENSE_POLYNOMIAL_TERMS; ++i) scale *= divisor;
    *denominator = (uint32_t)(15 * scale);
    int64_t sum = 0, power = 1;
    for (size_t i = 0; i < DENSE_POLYNOMIAL_TERMS; ++i) {
        sum += dense_coefficients[i] * power * scale;
        power *= x;
        scale /= divisor;
    }
    return sum;
}

static void dense_rational_text(char expected[32], int64_t numerator, int64_t denominator)
{
    int64_t gcd = denominator, remainder = numerator < 0 ? -numerator : numerator;
    while (remainder) {
        const int64_t next = gcd % remainder;
        gcd = remainder;
        remainder = next;
    }
    if (denominator == gcd) snprintf(expected, 32, "%" PRId64, numerator / gcd);
    else snprintf(expected, 32, "%" PRId64 "/%" PRId64, numerator / gcd, denominator / gcd);
}

static void dense_rational_interpolation_caps(void)
{
    /* Eight value widths of 17 bits, 28 node differences of at most seven
     * bits, three reduction bits and a carry give the 336-bit envelope. */
    const size_t interpolation_bits = 336;
    const uint64_t labels[] = {13, 6, 99, UINT64_MAX, 14, 12, 3, 18};
    MeshNumberInput nodes[DENSE_POLYNOMIAL_TERMS], samples[DENSE_POLYNOMIAL_TERMS];
    uint32_t node_limbs[DENSE_POLYNOMIAL_TERMS], value_limbs[DENSE_POLYNOMIAL_TERMS],
             value_denominators[DENSE_POLYNOMIAL_TERMS];
    for (size_t i = 0; i < DENSE_POLYNOMIAL_TERMS; ++i) {
        nodes[i] = dense_rational_atom(dense_node_numerators[i], &node_limbs[i], dense_node_denominators + i);
        const int64_t numerator = dense_polynomial_sample(dense_node_numerators[i], dense_node_denominators[i],
                                                          value_denominators + i);
        samples[i] = dense_rational_atom(numerator, &value_limbs[i], value_denominators + i);
    }
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, DENSE_POLYNOMIAL_TERMS, labels, nodes},
                                 y = {MESH_DOMAIN_Q, DENSE_POLYNOMIAL_TERMS, labels, samples};
    const MeshRequest interpolate = {.operation_id = "polynomial.interpolate"}, evaluate = {.operation_id = "polynomial.evaluate"},
                      convert = {.operation_id = "polynomial.to_monomial"}, derivative = {.operation_id = "calculus.partial"};
    for (unsigned routed = 0; routed < 2; ++routed) {
        for (size_t cap = interpolation_bits - 1; cap <= interpolation_bits; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.max_coefficient_bits = cap;
            config.budget.work_units = SIZE_MAX;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *nx = numeric_value(ctx, "vector.number@1", &x, sizeof x);
            MeshValue *ny = numeric_value(ctx, "vector.number@1", &y, sizeof y);
            const MeshValue *args[] = {nx, ny};
            if (cap < interpolation_bits) {
                numeric_rejected(ctx, routed ? NULL : "S40.interpolate.v1", &interpolate, args, 2, NULL, nx, MESH_BUDGET);
                mesh_value_release(ny);
                mesh_value_release(nx);
            } else {
                MeshValue *code = numeric_call(ctx, routed ? NULL : "S40.interpolate.v1", &interpolate, args, 2, NULL);
                mesh_value_release(ny);
                mesh_value_release(nx);
                MeshValueInfo info;
                assert(mesh_value_describe(code, &info) == MESH_OK && info.terms_upper == DENSE_POLYNOMIAL_TERMS);
                assert(info.domain == MESH_DOMAIN_Q && !strcmp(info.format_id, "polynomial.newton@1"));
                const MeshValue *interpolant[] = {code};
                MeshValue *poly = numeric_call(ctx, routed ? NULL : "S40.monomial.v1", &convert, interpolant, 1, NULL);
                mesh_value_release(code);
                assert(mesh_value_describe(poly, &info) == MESH_OK && info.terms_upper == DENSE_POLYNOMIAL_TERMS);
                assert(info.domain == MESH_DOMAIN_Q && !strcmp(info.format_id, "polynomial.univariate@1"));

                const int64_t extrapolate_numerators[] = {-7, 3, 5};
                const uint32_t extrapolate_denominators[] = {4, 5, 4};
                for (size_t i = 0; i < sizeof extrapolate_numerators / sizeof *extrapolate_numerators; ++i) {
                    uint32_t limb, denominator;
                    const int64_t numerator = dense_polynomial_sample(extrapolate_numerators[i],
                                                                      extrapolate_denominators[i], &denominator);
                    const MeshNumberInput query = dense_rational_atom(extrapolate_numerators[i], &limb,
                                                                      extrapolate_denominators + i);
                    MeshValue *point = numeric_value(ctx, "scalar.rational@1", &query, sizeof query);
                    const MeshValue *query_args[] = {poly, point};
                    MeshValue *result = numeric_call(ctx, "S25.poly.evaluate.v1", &evaluate, query_args, 2, NULL);
                    char expected[32];
                    dense_rational_text(expected, numerator, denominator);
                    check_rational_text(ctx, result, expected);
                    mesh_value_release(result);
                    mesh_value_release(point);
                }
                const MeshNumberInput zero = {0};
                MeshValue *point = numeric_value(ctx, "scalar.rational@1", &zero, sizeof zero);
                int64_t factorial = 1;
                for (size_t i = 0; i < DENSE_POLYNOMIAL_TERMS; ++i) {
                    const MeshValue *query_args[] = {poly, point};
                    MeshValue *result = numeric_call(ctx, "S25.poly.evaluate.v1", &evaluate, query_args, 2, NULL);
                    char expected[32];
                    dense_rational_text(expected, dense_coefficients[i] * factorial, 15);
                    check_rational_text(ctx, result, expected);
                    mesh_value_release(result);
                    if (i + 1 < DENSE_POLYNOMIAL_TERMS) {
                        MeshValue *next = numeric_call(ctx, "S25.poly.derivative.v1", &derivative, query_args, 1, NULL);
                        mesh_value_release(poly);
                        poly = next;
                    }
                    factorial *= (int64_t)(i + 1);
                }
                mesh_value_release(point);
                mesh_value_release(poly);
            }
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }

    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint32_t two = 2, four = 4;
    nodes[DENSE_POLYNOMIAL_TERMS - 1] = (MeshNumberInput){.numerator = {1, 1, &two}, .denominator = {1, 1, &four}};
    MeshValue *duplicate = numeric_value(ctx, "vector.number@1", &x, sizeof x);
    MeshValue *target = numeric_value(ctx, "vector.number@1", &y, sizeof y);
    const MeshValue *args[] = {duplicate, target};
    /* The final stored node is 2/4, equal to the first node 1/2. */
    numeric_rejected(ctx, "S40.interpolate.v1", &interpolate, args, 2, NULL, target, MESH_INVALID);
    numeric_rejected(ctx, NULL, &interpolate, args, 2, NULL, target, MESH_INVALID);
    mesh_value_release(target);
    mesh_value_release(duplicate);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void wide_monomial_and_evaluation_caps(void)
{
    const uint32_t one = 1, two = 2, three = 3, five = 5, seven = 7, eleven = 11,
                   power64[] = {0, 0, 1}, power64_plus_one[] = {1, 0, 1}, power64_plus_five[] = {5, 0, 1};
    const MeshNumberInput nodes[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {-1, 1, &one}, .denominator = {1, 1, &three}},
        {.numerator = {1, 1, &two}, .denominator = {1, 1, &five}},
        {.numerator = {-1, 1, &three}, .denominator = {1, 1, &seven}},
    };
    const MeshNumberInput coefficients[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &eleven}},
        {.numerator = {-1, 3, power64}, .denominator = {1, 1, &five}},
        {.numerator = {1, 3, power64_plus_one}, .denominator = {1, 1, &three}},
        {.numerator = {-1, 3, power64_plus_five}, .denominator = {1, 1, &seven}},
    };
    const MeshNewtonPolynomialInput input = {MESH_DOMAIN_Q, 4, nodes, coefficients};
    /* Expansion uses elementary sums/products of the roots 1/2, -1/3,
     * and 2/5. Each coefficient is checked via its derivative at zero. */
    const char *monomial_derivatives[] = {"637730295119673070141/990", "-200278935657417988973/45",
                                          "229266676344675855821/15", "-15811494920322472818"};
    const char at_one[] = "594248684088786269929/495";
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}};
    const MeshRequest convert = {.operation_id = "polynomial.to_monomial"}, evaluate = {.operation_id = "polynomial.evaluate"},
                      derivative = {.operation_id = "calculus.partial"};
    for (unsigned routed = 0; routed < 2; ++routed)
        for (unsigned evaluation = 0; evaluation < 2; ++evaluation) {
            /* The 65-bit input bound grows to 65 + 3(3×65 + 2) for
             * evaluation, or 7×65 + 3 + 2 after expansion. */
            const size_t admitted = evaluation ? 656 : 460;
            const MeshRequest *request = evaluation ? &evaluate : &convert;
            const char *pin = routed ? NULL : evaluation ? "S40.evaluate.v1" : "S40.monomial.v1";
            for (size_t cap = admitted - 1; cap <= admitted; ++cap) {
                MeshConfig config = mesh_config_default();
                config.budget.work_units = SIZE_MAX;
                config.budget.max_coefficient_bits = cap;
                MeshContext *ctx = NULL;
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                MeshValue *code = numeric_value(ctx, "polynomial.newton@1", &input, sizeof input);
                MeshValue *point = numeric_value(ctx, "scalar.rational@1", evaluation ? &unit : &zero, sizeof zero);
                const MeshValue *args[] = {code, point};
                if (cap < admitted) {
                    numeric_rejected(ctx, pin, request, args, evaluation ? 2 : 1, NULL, code, MESH_BUDGET);
                    mesh_value_release(code);
                } else {
                    MeshValue *result = numeric_call(ctx, pin, request, args, evaluation ? 2 : 1, NULL);
                    mesh_value_release(code);
                    if (evaluation) {
                        check_rational_text(ctx, result, at_one);
                    } else {
                        MeshValueInfo info;
                        assert(mesh_value_describe(result, &info) == MESH_OK && info.terms_upper == 4 &&
                               info.coefficient_bits_upper == 70);
                        for (size_t i = 0; i < sizeof monomial_derivatives / sizeof *monomial_derivatives; ++i) {
                            const MeshValue *query[] = {result, point};
                            MeshValue *scalar = numeric_call(ctx, "S25.poly.evaluate.v1", &evaluate, query, 2, NULL);
                            check_rational_text(ctx, scalar, monomial_derivatives[i]);
                            mesh_value_release(scalar);
                            if (i + 1 < sizeof monomial_derivatives / sizeof *monomial_derivatives) {
                                MeshValue *next = numeric_call(ctx, "S25.poly.derivative.v1", &derivative, query, 1, NULL);
                                mesh_value_release(result);
                                result = next;
                            }
                        }
                    }
                    mesh_value_release(result);
                }
                mesh_value_release(point);
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
        }

    MeshContext *ctx = NULL, *foreign = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &foreign) == MESH_OK);
    MeshValue *code = numeric_value(ctx, "polynomial.newton@1", &input, sizeof input);
    MeshValue *external_code = numeric_value(foreign, "polynomial.newton@1", &input, sizeof input);
    MeshValue *point = numeric_value(ctx, "scalar.rational@1", &unit, sizeof unit);
    MeshValue *external_point = numeric_value(foreign, "scalar.rational@1", &unit, sizeof unit);
    const MeshValue *foreign_first[] = {external_code, point}, *foreign_second[] = {code, external_point};
    MeshNewtonPolynomialInput missing = input;
    missing.coefficients = NULL;
    numeric_bad_import(ctx, "polynomial.newton@1", &missing, sizeof missing, code, MESH_INVALID);
    numeric_bad_import(ctx, "polynomial.newton@1", &input, sizeof input - 1, code, MESH_INVALID);
    for (unsigned routed = 0; routed < 2; ++routed) {
        const char *pin = routed ? NULL : "S40.evaluate.v1";
        numeric_rejected(ctx, pin, &evaluate, foreign_first, 2, NULL, code, MESH_INVALID);
        numeric_rejected(ctx, pin, &evaluate, foreign_second, 2, NULL, code, MESH_INVALID);
        numeric_rejected(ctx, routed ? NULL : "S40.monomial.v1", &convert, foreign_first, 1, NULL, code, MESH_INVALID);
    }
    mesh_value_release(external_point);
    mesh_value_release(point);
    mesh_value_release(external_code);
    mesh_value_release(code);
    assert(mesh_context_destroy(foreign) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
}

typedef struct {
    size_t requests, fail_on, outstanding;
} AnalyticFault;
