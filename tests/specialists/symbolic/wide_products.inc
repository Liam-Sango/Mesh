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
                MeshValueInfo info = {0};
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
