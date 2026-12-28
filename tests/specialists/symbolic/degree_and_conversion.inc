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
