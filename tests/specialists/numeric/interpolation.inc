static void exact_interpolation_oracle(void)
{
    const uint32_t one = 1, two = 2, three = 3, six = 6, seven = 7, twenty_three = 23, twenty_four = 24;
    const MeshNumberInput zero = {0};
    MeshNumberInput nodes[] = {
        {.numerator = {1, 1, &two}},
        {.numerator = {-1, 1, &one}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
    };
    const MeshNumberInput values[] = {
        {.numerator = {1, 1, &seven}, .denominator = {1, 1, &three}},
        {.numerator = {1, 1, &twenty_three}, .denominator = {1, 1, &six}},
        {.numerator = {-1, 1, &seven}, .denominator = {1, 1, &twenty_four}},
    };
    const MeshNumberInput newton_coefficients[] = {
        values[0],
        {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}},
    };
    uint64_t labels[] = {81, 4, 19};
    const MeshNumericVectorInput nx = {MESH_DOMAIN_Q, 3, labels, nodes}, vy = {MESH_DOMAIN_Q, 3, labels, values};
    const MeshNewtonPolynomialInput exact = {MESH_DOMAIN_Q, 3, nodes, newton_coefficients};
    const MeshRequest make = {.operation_id = "polynomial.interpolate"};
    const MeshRequest convert = {.operation_id = "polynomial.to_monomial"};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshRequest partial = {.operation_id = "calculus.partial"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *x = numeric_value(ctx, "vector.number@1", &nx, sizeof nx);
    MeshValue *y = numeric_value(ctx, "vector.number@1", &vy, sizeof vy);
    MeshValue *direct = numeric_value(ctx, "polynomial.newton@1", &exact, sizeof exact);
    const MeshValue *data[] = {x, y};
    MeshValue *interpolated = numeric_call(ctx, "S40.interpolate.v1", &make, data, 2, NULL);
    const MeshValue *newton_args[] = {interpolated};
    MeshValue *monomial = numeric_call(ctx, "S40.monomial.v1", &convert, newton_args, 1, NULL);
    mesh_value_release(x);
    mesh_value_release(y);
    nodes[0] = zero;
    labels[0] = 99;

    const MeshNumberInput query[] = {
        {.numerator = {-1, 1, &two}},
        {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &three}},
    };
    const char *expected[] = {"31/3", "17/24", "47/6"};
    const MeshValue *models[] = {direct, interpolated, monomial};
    for (size_t i = 0; i < sizeof query / sizeof query[0]; ++i) {
        MeshValue *point = numeric_value(ctx, "scalar.rational@1", &query[i], sizeof query[i]);
        for (size_t j = 0; j < sizeof models / sizeof models[0]; ++j) {
            const MeshValue *args[] = {models[j], point};
            const char *implementation = j == 2 ? "S25.poly.evaluate.v1" : "S40.evaluate.v1";
            MeshValue *result = numeric_call(ctx, implementation, &evaluate, args, 2, NULL);
            /* The source points lie on 1/3 - 2x + 3x²/2. */
            check_rational_text(ctx, result, expected[i]);
            mesh_value_release(result);
        }
        mesh_value_release(point);
    }
    mesh_value_release(direct);
    mesh_value_release(interpolated);
    MeshValue *at_zero = numeric_value(ctx, "scalar.rational@1", &zero, sizeof zero);
    const char *derivatives[] = {"1/3", "-2", "3"};
    for (size_t i = 0; i < sizeof derivatives / sizeof derivatives[0]; ++i) {
        const MeshValue *args[] = {monomial, at_zero};
        MeshValue *value = numeric_call(ctx, "S25.poly.evaluate.v1", &evaluate, args, 2, NULL);
        check_rational_text(ctx, value, derivatives[i]);
        mesh_value_release(value);
        MeshValue *next = numeric_call(ctx, "S25.poly.derivative.v1", &partial, args, 1, NULL);
        mesh_value_release(monomial);
        monomial = next;
    }
    puts("registration_oracle S40.interpolate.v1 inputs=4,4 domain=4 case=exact-interpolation-polynomial checks=3");
    puts("registration_oracle S40.evaluate.v1 inputs=4,4 domain=4 case=exact-newton-point-values checks=6");
    puts("registration_oracle S40.monomial.v1 inputs=4 domain=4 case=exact-monomial-values-and-derivatives checks=6");
    mesh_value_release(at_zero);
    mesh_value_release(monomial);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void interval_interpolation_oracle(void)
{
    const MeshInterval node_ranges[] = {{1.75, 2}, {-1.25, -1}, {0.25, 0.5}};
    const MeshInterval value_ranges[] = {{2, 2.5}, {3.5, 4}, {-0.5, -0.25}};
    const MeshInterval eval_point = {1.5, 1.5}, eval_zero = {0, 0};
    MeshNumberInput nodes[3] = {0}, values[3] = {0};
    for (size_t i = 0; i < 3; ++i) {
        nodes[i].interval = node_ranges[i];
        values[i].interval = value_ranges[i];
    }
    const MeshNumericVectorInput nx = {MESH_DOMAIN_INTERVAL, 3, NULL, nodes},
                                 vy = {MESH_DOMAIN_INTERVAL, 3, NULL, values};
    const MeshRequest make = {.operation_id = "polynomial.interpolate"};
    const MeshRequest convert = {.operation_id = "polynomial.to_monomial"};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshRequest partial = {.operation_id = "calculus.partial"};
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *x = numeric_value(ctx, "vector.number@1", &nx, sizeof nx);
    MeshValue *y = numeric_value(ctx, "vector.number@1", &vy, sizeof vy);
    const MeshValue *inputs[] = {x, y};
    MeshValue *interpolated = numeric_call(ctx, "S40.interpolate.v1", &make, inputs, 2, &enclosed);
    MeshValue *point = numeric_value(ctx, "scalar.interval@1", &eval_point, sizeof eval_point);
    const MeshValue *args[] = {interpolated, point};
    MeshValue *value = numeric_call(ctx, "S40.evaluate.interval.v1", &evaluate, args, 2, &enclosed);
    MeshInterval at_point, coefficient_enclosures[3];
    assert(mesh_value_get_interval(ctx, value, &at_point) == MESH_OK);
    mesh_value_release(value);
    MeshValue *p = numeric_call(ctx, "S40.monomial.v1", &convert, args, 1, &enclosed);
    numeric_rejected(ctx, "S40.evaluate.interval.v1", &evaluate, args, 2, NULL, interpolated, MESH_GUARANTEE);
    mesh_value_release(point);
    mesh_value_release(interpolated);
    point = numeric_value(ctx, "scalar.interval@1", &eval_zero, sizeof eval_zero);
    for (size_t i = 0; i < 3; ++i) {
        const MeshValue *current[] = {p, point};
        value = numeric_call(ctx, "S25.poly.evaluate.interval.v1", &evaluate, current, 2, &enclosed);
        assert(mesh_value_get_interval(ctx, value, &coefficient_enclosures[i]) == MESH_OK);
        mesh_value_release(value);
        MeshValue *next = numeric_call(ctx, "S25.poly.derivative.v1", &partial, current, 1, &enclosed);
        mesh_value_release(p);
        p = next;
    }
    for (unsigned corner = 0; corner < 64; ++corner) {
        int64_t xs[3], ys[3], denominator[3], numerator[4] = {0};
        for (size_t i = 0; i < 3; ++i) {
            const double corner_x = (corner & (1u << i)) ? node_ranges[i].upper : node_ranges[i].lower;
            const double corner_y = (corner & (1u << (i + 3))) ? value_ranges[i].upper : value_ranges[i].lower;
            xs[i] = (int64_t)(4 * corner_x);
            ys[i] = (int64_t)(4 * corner_y);
        }
        /* The source corners are integers in quarter units. Form an exact
         * Lagrange sum for the point and the three derivatives at zero. */
        int64_t common = 1;
        for (size_t i = 0; i < 3; ++i) {
            const size_t j = (i + 1) % 3, k = (i + 2) % 3;
            denominator[i] = (xs[i] - xs[j]) * (xs[i] - xs[k]);
            common *= denominator[i];
        }
        if (common < 0) common = -common;
        for (size_t i = 0; i < 3; ++i) {
            const size_t j = (i + 1) % 3, k = (i + 2) % 3;
            const int64_t factor = ys[i] * (common / denominator[i]);
            numerator[0] += factor * (6 - xs[j]) * (6 - xs[k]);
            numerator[1] += factor * xs[j] * xs[k];
            numerator[2] -= 4 * factor * (xs[j] + xs[k]);
            numerator[3] += 32 * factor;
        }
        const MeshInterval enclosures[] = {at_point, coefficient_enclosures[0],
                                           coefficient_enclosures[1], coefficient_enclosures[2]};
        for (size_t i = 0; i < 4; ++i) {
            /* Each integer fits exactly in binary64. The quotient's
             * neighboring floats bracket the rational value. */
            const double rounded = (double)numerator[i] / (double)(4 * common);
            assert(enclosures[i].lower <= nextafter(rounded, -INFINITY));
            assert(enclosures[i].upper >= nextafter(rounded, INFINITY));
        }
    }
    puts("registration_oracle S40.interpolate.v1 inputs=7,7 domain=7 case=exact-rational-corner-interpolation checks=256");
    puts("registration_oracle S40.evaluate.interval.v1 inputs=7,7 domain=7 case=exact-rational-corner-point checks=64");
    puts("registration_oracle S40.monomial.v1 inputs=7 domain=7 case=exact-rational-corner-derivatives checks=192");
    mesh_value_release(p);
    mesh_value_release(point);
    mesh_value_release(y);
    mesh_value_release(x);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static const uint32_t ntt_prime = 998244353;
