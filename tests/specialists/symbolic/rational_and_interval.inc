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
    /* The 256 products of two 8-bit coefficients sum to a 24-bit integer. */
    for (size_t cap = 23; cap <= 24; ++cap) {
        config.budget.max_coefficient_bits = cap;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        all = import_symbolic(ctx, "function.walsh@1", &complete);
        const MeshValue *pair[] = {all, all};
        if (cap == 23)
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
