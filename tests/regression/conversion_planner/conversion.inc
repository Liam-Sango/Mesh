static void assert_result(MeshContext *ctx, const MeshValue *value, const char *expected)
{
    MeshBlob result = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &result) == MESH_OK);
    assert(!strcmp(result.data, expected));
    mesh_blob_release(ctx, &result);
}

static void assert_fusion_skip(const MeshBlob *explain, const char *id, const char *reason)
{
    char candidate[32], decision[64];
    snprintf(candidate, sizeof candidate, "fusion_candidate=%s ", id);
    snprintf(decision, sizeof decision, " reason=%s\n", reason);
    const char *line = strstr(explain->data, candidate);
    assert(line);
    const char *detail = strstr(line, decision);
    const char *end = strchr(line, '\n');
    assert(detail && end && detail < end);
}

static void test_fusion(MeshContext *ctx, const MeshValue *value, const char *inner, const MeshAttr *attrs,
                        size_t attr_count, const char *outer, const char *id, const char *expected,
                        bool binary_inner, bool binary_outer, bool prefer_fused)
{
    const bool two_inputs = binary_inner || binary_outer;
    const MeshValue *inputs[] = {value, value};
    MeshNodeId slots[2], intermediate, output;
    MeshGraph *graph = NULL;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slots[0]) == MESH_OK);
    if (two_inputs)
        assert(mesh_graph_input(graph, 1, &slots[1]) == MESH_OK);
    const MeshRequest first = {inner, attrs, attr_count};
    assert(mesh_graph_add(graph, &first, slots, binary_inner ? 2 : 1, &intermediate) == MESH_OK);
    const MeshRequest last = {.operation_id = outer};
    const MeshNodeId downstream[] = {intermediate, two_inputs ? slots[1] : slots[0]};
    assert(mesh_graph_add(graph, &last, downstream, binary_outer ? 2 : 1, &output) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);

    MeshPolicy policy = mesh_policy_default();
    for (size_t version = 0; version < 2; ++version) {
        policy.disable_fusion = version != 0;
        MeshPlan *plan = NULL;
        MeshValue *result = NULL;
        MeshBlob explain = {0};
        MeshApiStatus status = mesh_plan_compile(ctx, graph, inputs, two_inputs ? 2 : 1, &policy, &plan);
        if (status != MESH_OK)
            fprintf(stderr, "%s compile: %s\n", id, mesh_context_diagnostic(ctx).message);
        assert(status == MESH_OK);
        assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
        assert((strstr(explain.data, id) != NULL) == (prefer_fused && !policy.disable_fusion));
        if (version) assert_fusion_skip(&explain, id + strlen("fusion="), "disabled_by_policy");
        else if (!prefer_fused) assert_fusion_skip(&explain, id + strlen("fusion="), "alternative_not_selected");
        else assert(!strstr(explain.data, "fusion_candidate="));
        status = mesh_plan_run(ctx, plan, inputs, two_inputs ? 2 : 1, &result, 1);
        if (status != MESH_OK)
            fprintf(stderr, "%s run: %s\n", id, mesh_context_diagnostic(ctx).message);
        assert(status == MESH_OK);
        assert_result(ctx, result, expected);
        mesh_value_release(result);
        mesh_blob_release(ctx, &explain);
        mesh_plan_release(plan);
    }
    policy.disable_fusion = false;
    const MeshNodeId roots[] = {output, intermediate};
    assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
    MeshPlan *plan = NULL;
    MeshBlob explain = {0};
    assert(mesh_plan_compile(ctx, graph, inputs, two_inputs ? 2 : 1, &policy, &plan) == MESH_OK);
    assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
    /* F05 can still reuse the computed mass when the normalized value is
     * itself requested. The other fusions cannot remove that intermediate. */
    assert((strstr(explain.data, id) != NULL) == !strcmp(id, "fusion=F05"));
    if (strcmp(id, "fusion=F05")) assert_fusion_skip(&explain, id + strlen("fusion="), "intermediate_observed");
    else assert(!strstr(explain.data, "fusion_candidate="));
    MeshValue *results[2] = {0};
    assert(mesh_plan_run(ctx, plan, inputs, two_inputs ? 2 : 1, results, 2) == MESH_OK);
    assert_result(ctx, results[0], expected);
    mesh_value_release(results[1]);
    mesh_value_release(results[0]);
    mesh_blob_release(ctx, &explain);
    mesh_plan_release(plan);
    if (!strcmp(id, "fusion=F01")) {
        MeshNodeId shared[] = {output, 0};
        assert(mesh_graph_add(graph, &last, downstream, 1, &shared[1]) == MESH_OK);
        assert(mesh_graph_set_outputs(graph, shared, 2) == MESH_OK);
        plan = NULL;
        assert(mesh_plan_compile(ctx, graph, inputs, two_inputs ? 2 : 1, &policy, &plan) == MESH_OK);
        assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
        assert(!strstr(explain.data, "fusion=F01"));
        assert_fusion_skip(&explain, "F01", "intermediate_shared");
        const char *first_skip = strstr(explain.data, "reason=intermediate_shared");
        assert(first_skip && strstr(first_skip + 1, "reason=intermediate_shared"));
        mesh_blob_release(ctx, &explain);
        mesh_plan_release(plan);
    }
    mesh_graph_release(graph);
}

static void test_fusion_retry(const MeshCpI64Input *input, const MeshAttr *condition)
{
    MeshConfig config = mesh_config_default();
    config.budget.max_plan_states = 1;
    config.budget.max_conversion_depth = 0;
    /* The fused CP width is 268 bits. Condition then sum admits 213. */
    config.budget.max_coefficient_bits = 220;
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", input, sizeof *input, &v) == MESH_OK);
    MeshGraph *graph = NULL;
    MeshNodeId source, conditioned, output;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &source) == MESH_OK);
    const MeshRequest restrict_axis = {"function.condition", condition, 2};
    const MeshRequest sum = {.operation_id = "function.sum"};
    assert(mesh_graph_add(graph, &restrict_axis, &source, 1, &conditioned) == MESH_OK);
    assert(mesh_graph_add(graph, &sum, &conditioned, 1, &output) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
    const MeshValue *values[] = {v};
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, values, 1, NULL, &plan) == MESH_OK);
    MeshBlob explain = {0};
    assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
    assert_fusion_skip(&explain, "F03", "unfused_retry");
    assert(!strstr(explain.data, "fusion=F03"));
    MeshValue *result = NULL;
    assert(mesh_plan_run(ctx, plan, values, 1, &result, 1) == MESH_OK);
    assert_result(ctx, result, "11");
    mesh_value_release(result);
    mesh_blob_release(ctx, &explain);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void test_interval_cp_f03(void)
{
    const uint64_t axes[] = {7, 15}, dims[] = {2, 2}, zero = 0;
    const MeshNumberInput factors[] = {{.interval = {1, 1.5}}, {.interval = {2, 2.25}},
                                       {.interval = {3, 4}}, {.interval = {-1, -0.5}}};
    const MeshCpInput cp = {MESH_DOMAIN_INTERVAL, axes, dims, 2, 1, factors, 4};
    const MeshAttr selection[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {axes, 1}}},
                                  {"indices", MESH_ATTR_U64_LIST, {.u64_list = {&zero, 1}}}};
    const MeshRequest condition = {"function.condition", selection, 2}, sum = {.operation_id = "function.sum"};
    MeshConfig config = mesh_config_default();
    config.budget.max_conversion_depth = 0;
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshValue *input = NULL;
    MeshNodeId slot, slice, total;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &input) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, &condition, &slot, 1, &slice) == MESH_OK);
    assert(mesh_graph_add(graph, &sum, &slice, 1, &total) == MESH_OK);
    const MeshValue *args[] = {input};
    const MeshNodeId roots[] = {slice, total};

    /* Enumerate the shared selected factor and both free-coordinate
     * factors independently. All corner arithmetic is exact in binary64. */
    double dense[8][2];
    for (unsigned corner = 0; corner < 8; ++corner) {
        const double fixed = corner & 1u ? factors[0].interval.upper : factors[0].interval.lower;
        for (unsigned i = 0; i < 2; ++i) {
            const MeshInterval factor = factors[2 + i].interval;
            dense[corner][i] = fixed * (corner & (2u << i) ? factor.upper : factor.lower);
        }
    }
    double fused_width = 0;
    size_t fused_work = 0;
    for (size_t mode = 0; mode < 3; ++mode) {
        const bool observed = mode == 2;
        const size_t count = observed ? 2 : 1, total_slot = count - 1;
        assert(mesh_graph_set_outputs(graph, observed ? roots : roots + 1, count) == MESH_OK);
        for (size_t tolerance = 0; tolerance < 3; ++tolerance) {
            MeshPolicy policy = mesh_policy_default();
            policy.precision = MESH_PRECISION_ENCLOSED;
            policy.disable_fusion = mode == 1;
            policy.use_abs_tolerance = tolerance != 0;
            policy.abs_tolerance = tolerance == 1 ? 3.5 : 3.0;
            MeshPlan *plan = NULL;
            MeshBlob explain = {0};
            assert(mesh_plan_compile(ctx, graph, args, 1, &policy, &plan) == MESH_OK);
            assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
            assert((strstr(explain.data, "fusion=F03") != NULL) == (mode == 0));
            assert((strstr(explain.data, "implementation=S15.cp.sum_conditioned.v1") != NULL) == (mode == 0));
            assert((strstr(explain.data, "operation=function.condition ") != NULL) == (mode != 0));
            if (mode) assert_fusion_skip(&explain, "F03", observed ? "intermediate_observed" : "disabled_by_policy");
            mesh_blob_release(ctx, &explain);

            MeshValue *results[] = {input, input};
            const MeshAccounting before = mesh_context_usage(ctx);
            const bool succeeds = tolerance == 0 || (mode == 0 && tolerance == 1);
            assert(mesh_plan_run(ctx, plan, args, 1, results, count) == (succeeds ? MESH_OK : MESH_GUARANTEE));
            const MeshAccounting after = mesh_context_usage(ctx);
            if (succeeds) {
                MeshInterval interval, points[2];
                assert(mesh_value_get_interval(ctx, results[total_slot], &interval) == MESH_OK);
                if (mode == 0 && !tolerance) {
                    fused_width = interval.upper - interval.lower;
                    fused_work = after.charged_work - before.charged_work;
                } else if (mode) {
                    assert(interval.upper - interval.lower > fused_width);
                    assert(after.charged_work - before.charged_work > fused_work);
                }
                if (observed) {
                    MeshAxisGroup axis;
                    assert(mesh_value_axis_group(results[0], "domain", 0, &axis) == MESH_OK && axis.id_base == axes[1]);
                    for (uint64_t i = 0; i < 2; ++i) {
                        const MeshAttr coordinate = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {&i, 1}}};
                        const MeshRequest evaluate = {"function.evaluate", &coordinate, 1};
                        const MeshValue *operands[] = {results[0]};
                        MeshValue *point = NULL;
                        assert(mesh_call_specialist(ctx, "S15.cp.evaluate.v1", &evaluate, operands, 1, &policy, &point) == MESH_OK);
                        assert(mesh_value_get_interval(ctx, point, &points[i]) == MESH_OK);
                        mesh_value_release(point);
                    }
                }
                for (size_t corner = 0; corner < 8; ++corner) {
                    const double exact = dense[corner][0] + dense[corner][1];
                    assert(interval.lower <= exact && exact <= interval.upper);
                    if (observed)
                        for (size_t i = 0; i < 2; ++i)
                            assert(points[i].lower <= dense[corner][i] && dense[corner][i] <= points[i].upper);
                }
                for (size_t i = 0; i < count; ++i) mesh_value_release(results[i]);
            } else {
                const MeshDiagnostic diagnosis = mesh_context_diagnostic(ctx);
                assert(diagnosis.node == (observed ? slice : total) && diagnosis.message &&
                       !strcmp(diagnosis.message, "requested interval tolerance not met"));
                assert(results[0] == input && results[1] == input);
                assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
                assert(after.charged_work > before.charged_work);
            }
            mesh_plan_release(plan);
        }
    }
    mesh_graph_release(graph);
    mesh_value_release(input);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

typedef struct { size_t calls, fail_at; } F05Allocator;
