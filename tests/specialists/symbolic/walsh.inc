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
