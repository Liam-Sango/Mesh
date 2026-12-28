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
