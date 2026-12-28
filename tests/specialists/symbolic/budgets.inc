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
