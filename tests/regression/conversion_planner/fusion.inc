static void *f05_alloc(void *user, size_t bytes)
{
    F05Allocator *allocator = user;
    return ++allocator->calls == allocator->fail_at ? NULL : malloc(bytes);
}

static void *f05_realloc(void *user, void *storage, size_t bytes)
{
    F05Allocator *allocator = user;
    return ++allocator->calls == allocator->fail_at ? NULL : realloc(storage, bytes);
}

static void f05_free(void *user, void *storage)
{
    (void)user;
    free(storage);
}

static void check_cp_f05_faults(MeshContext *ctx, F05Allocator *allocator,
                                const MeshRequest *request, const MeshValue *const *inputs,
                                MeshValue *marker, const MeshPolicy *policy)
{
    const size_t start = allocator->calls;
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, "S15.cp.expectation_unit_mass.v1", request, inputs, 2, policy, &result) == MESH_OK);
    const size_t count = allocator->calls - start;
    assert(count);
    mesh_value_release(result);
    for (size_t fault = 1; fault <= count; ++fault) {
        const MeshAccounting before = mesh_context_usage(ctx);
        allocator->fail_at = allocator->calls + fault;
        result = marker;
        assert(mesh_call_specialist(ctx, "S15.cp.expectation_unit_mass.v1", request, inputs, 2, policy, &result) == MESH_NOMEM);
        assert(allocator->calls >= allocator->fail_at);
        allocator->fail_at = 0;
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(result == marker && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        assert(after.charged_work >= before.charged_work);
    }
    printf("Certified CP %s expectation passed %zu allocation failures.\n", policy ? "interval" : "rational", count);
}

static MeshApiStatus cp_unit_mass_trial(const MeshConfig *config, MeshDomain domain, bool *reached_expectation)
{
    const uint32_t one = 1, two = 2, three = 3;
    const uint64_t axis = 9, arity = 2;
    const MeshNumberInput weights[] = {{.numerator = {1, 1, &one}, .interval = {1, 2}},
                                       {.numerator = {1, 1, &three}, .interval = {2, 3}}};
    const MeshNumberInput values[] = {{.numerator = {1, 1, &two}, .interval = {2, 2}},
                                      {.numerator = {-1, 1, &one}, .interval = {-1, -1}}};
    const MeshCpInput weight_input = {domain, &axis, &arity, 1, 1, weights, 2};
    const MeshCpInput value_input = {domain, &axis, &arity, 1, 1, values, 2};
    const MeshRequest normalize = {.operation_id = "distribution.normalize"};
    const MeshRequest expectation = {.operation_id = "distribution.expectation_unit_mass"};
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL)
        policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    MeshValue *source = NULL, *probability = NULL, *observable = NULL;
    MeshApiStatus status = mesh_context_create(config, &ctx);
    if (status == MESH_OK)
        status = mesh_value_import(ctx, "function.cp@1", &weight_input, sizeof weight_input, &source);
    if (status == MESH_OK) {
        const MeshValue *input[] = {source};
        status = mesh_call_specialist(ctx, "S15", &normalize, input, 1, &policy, &probability);
    }
    mesh_value_release(source);
    if (status == MESH_OK)
        status = mesh_value_import(ctx, "function.cp@1", &value_input, sizeof value_input, &observable);
    *reached_expectation = status == MESH_OK;
    if (status == MESH_OK) {
        const MeshValue *args[] = {probability, observable};
        MeshValue *result = probability;
        const MeshAccounting before = mesh_context_usage(ctx);
        status = mesh_call_specialist(ctx, "S15.cp.expectation_unit_mass.v1", &expectation, args, 2, &policy, &result);
        if (status == MESH_OK)
            mesh_value_release(result);
        else
            assert(result == probability);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    }
    assert(status == MESH_OK || status == MESH_BUDGET);
    mesh_value_release(observable);
    mesh_value_release(probability);
    if (ctx)
        assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void check_cp_f05_bounds(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
    for (size_t i = 0; i < sizeof domains / sizeof *domains; ++i)
        for (size_t live = 0; live < 2; ++live) {
            MeshConfig config = mesh_config_default();
            size_t *cap = live ? &config.budget.live_bytes : &config.budget.work_units;
            size_t low = 0, high = *cap;
            bool reached = false;
            assert(cp_unit_mass_trial(&config, domains[i], &reached) == MESH_OK && reached);
            while (high - low > 1) {
                *cap = low + (high - low) / 2;
                if (cp_unit_mass_trial(&config, domains[i], &reached) == MESH_OK)
                    high = *cap;
                else
                    low = *cap;
            }
            *cap = high;
            assert(cp_unit_mass_trial(&config, domains[i], &reached) == MESH_OK && reached);
            *cap = low;
            assert(cp_unit_mass_trial(&config, domains[i], &reached) == MESH_BUDGET && reached);
        }
}

static void test_shared_f05(const char *format, const char *specialist)
{
    const uint64_t ids[] = {3}, dims[] = {2}, ranks[] = {1, 1};
    const size_t arities[] = {2}, order[] = {0};
    const uint32_t one = 1, two = 2, three = 3, five = 5;
    const MeshNumberInput entries[3][2] = {
        {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &three}}},
        {{.numerator = {1, 1, &two}}, {.numerator = {-1, 1, &one}}},
        {[1] = {.numerator = {1, 1, &five}}},
    };
    MeshContext *ctx = NULL;
    MeshValue *values[3] = {0};
    MeshGraph *graph = NULL;
    MeshNodeId slots[3], outputs[3];
    MeshConfig config = mesh_config_default();
    config.budget.max_conversion_depth = 0;
    F05Allocator allocator = {0};
    if (!strcmp(specialist, "S15"))
        config.allocator = (MeshAllocator){&allocator, f05_alloc, f05_realloc, f05_free};
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    for (size_t i = 0; i < 3; ++i) {
        if (!strcmp(format, "function.cp@1")) {
            const MeshCpInput input = {MESH_DOMAIN_Q, ids, dims, 1, 1, entries[i], 2};
            assert(mesh_value_import(ctx, format, &input, sizeof input, &values[i]) == MESH_OK);
        } else if (!strcmp(format, "function.tt@1")) {
            const MeshTtInput input = {MESH_DOMAIN_Q, ids, dims, ranks, 1, entries[i], 2};
            assert(mesh_value_import(ctx, format, &input, sizeof input, &values[i]) == MESH_OK);
        } else {
            const MeshFactorInput factor = {1, 2, entries[i]};
            const MeshFactorGraphInput input = {MESH_DOMAIN_Q, 1, 1, 1, ids, arities, order, &factor};
            const char *selector = i ? "factor.graph@1/observable-input" : format;
            assert(mesh_value_import(ctx, selector, &input, sizeof input, &values[i]) == MESH_OK);
        }
        assert(mesh_graph_input(graph, i, &slots[i]) == MESH_OK);
    }
    const MeshRequest normalize = {.operation_id = "distribution.normalize"};
    const MeshRequest expect = {.operation_id = "distribution.expectation"};
    const MeshRequest specialized = {.operation_id = "distribution.expectation_unit_mass"};
    const MeshRequest sum = {.operation_id = "function.sum"};
    const MeshValue *inputs[] = {values[0], values[1], values[2]};
    MeshValue *unchanged = values[0];
    assert(mesh_call_specialist(ctx, specialist, &specialized, inputs, 2, NULL, &unchanged) == MESH_NO_ROUTE);
    assert(unchanged == values[0]);
    assert(mesh_graph_add(graph, &normalize, &slots[0], 1, &outputs[2]) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) {
        const MeshNodeId operands[] = {outputs[2], slots[i + 1]};
        assert(mesh_graph_add(graph, &expect, operands, 2, &outputs[i]) == MESH_OK);
    }
    for (size_t count = 2; count <= 3; ++count) {
        assert(mesh_graph_set_outputs(graph, outputs, count) == MESH_OK);
        size_t fused_work = 0;
        for (size_t disabled = 0; disabled < 2; ++disabled) {
            MeshPolicy policy = mesh_policy_default();
            policy.disable_fusion = disabled != 0;
            MeshPlan *plan = NULL;
            MeshBlob explain = {0};
            assert(mesh_plan_compile(ctx, graph, inputs, 3, &policy, &plan) == MESH_OK);
            assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
            const char *normal = strstr(explain.data, "operation=distribution.normalize ");
            assert(normal && !strstr(normal + 1, "operation=distribution.normalize "));
            const char *first = strstr(explain.data, "fusion=F05");
            if (disabled)
                assert(!first);
            else {
                assert(first);
                const char *second = strstr(first + 1, "fusion=F05");
                assert(second && !strstr(second + 1, "fusion=F05"));
            }
            if (disabled) assert_fusion_skip(&explain, "F05", "disabled_by_policy");
            else assert(!strstr(explain.data, "fusion_candidate="));
            MeshValue *results[3] = {0};
            const size_t before = mesh_context_usage(ctx).charged_work;
            assert(mesh_plan_run(ctx, plan, inputs, 3, results, count) == MESH_OK);
            const size_t charged = mesh_context_usage(ctx).charged_work - before;
            if (disabled) assert(fused_work < charged);
            else fused_work = charged;
            /* Explicit two-point enumeration with probabilities 1/4 and 3/4. */
            assert_result(ctx, results[0], "-1/4");
            assert_result(ctx, results[1], "15/4");
            if (count == 3) {
                const MeshValue *normalized[] = {results[2]};
                MeshValue *mass = NULL;
                assert(mesh_call_specialist(ctx, specialist, &sum, normalized, 1, NULL, &mass) == MESH_OK);
                assert_result(ctx, mass, "1");
                mesh_value_release(mass);
                if (!disabled) {
                    const MeshValue *probability[] = {results[2], values[2]};
                    MeshValue *expected = NULL;
                    assert(mesh_call_specialist(ctx, specialist, &specialized, probability, 2, NULL, &expected) == MESH_OK);
                    assert_result(ctx, expected, "15/4");
                    mesh_value_release(expected);
                    if (!strcmp(specialist, "S15"))
                        check_cp_f05_faults(ctx, &allocator, &specialized, probability, values[0], NULL);
                }
            }
            for (size_t i = 0; i < count; ++i) mesh_value_release(results[i]);
            mesh_blob_release(ctx, &explain);
            mesh_plan_release(plan);
        }
    }
    mesh_graph_release(graph);
    for (size_t i = 0; i < 3; ++i) mesh_value_release(values[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static const uint64_t f05_axis[] = {3};

static MeshValue *import_f05_interval(MeshContext *ctx, const char *format,
                                      const MeshNumberInput *entries, bool observable,
                                      const MeshNumberInput *scale)
{
    const uint64_t dims[] = {2}, ranks[] = {1, 1};
    MeshValue *value = NULL;
    if (!strcmp(format, "function.cp@1")) {
        const MeshCpInput input = {MESH_DOMAIN_INTERVAL, f05_axis, dims, 1, 1, entries, 2};
        assert(mesh_value_import(ctx, format, &input, sizeof input, &value) == MESH_OK);
    } else if (!strcmp(format, "function.tt@1")) {
        const MeshTtInput input = {MESH_DOMAIN_INTERVAL, f05_axis, dims, ranks, 1, entries, 2};
        assert(mesh_value_import(ctx, format, &input, sizeof input, &value) == MESH_OK);
    } else {
        const size_t arities[] = {2}, order[] = {0};
        const MeshFactorInput factors[] = {{1, 2, entries}, {0, 1, scale}};
        const MeshFactorGraphInput input = {MESH_DOMAIN_INTERVAL, 1, scale ? 2u : 1u, 1,
                                            f05_axis, arities, order, factors};
        const char *selector = observable ? "factor.graph@1/observable-input" : format;
        assert(mesh_value_import(ctx, selector, &input, sizeof input, &value) == MESH_OK);
    }
    return value;
}

static void check_f05_interval(MeshContext *ctx, const MeshValue *value, size_t observable)
{
    MeshInterval result;
    assert(mesh_value_get_interval(ctx, value, &result) == MESH_OK);
    const long double h[2][2][2] = {{{-2, -1}, {1, 3}}, {{0, 0}, {1, 1}}};
    for (int w = 10; w <= 20; w += 10)
        for (size_t a = 0; a < 2; ++a)
            for (size_t b = 0; b < 2; ++b) {
                const long double exact = (w * h[observable][0][a] + h[observable][1][b]) / (w + 1);
                assert(result.lower <= exact && exact <= result.upper);
            }
}

static MeshInterval evaluate_f05_interval(MeshContext *ctx, const char *specialist,
                                          const MeshValue *distribution, uint64_t x,
                                          const MeshPolicy *policy)
{
    const MeshAttr at = {.key = !strcmp(specialist, "S33") ? "input" : "indices",
                         .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&x, 1}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    const MeshValue *input[] = {distribution};
    MeshValue *value = NULL;
    MeshInterval interval;
    assert(mesh_call_specialist(ctx, specialist, &evaluate, input, 1, policy, &value) == MESH_OK);
    assert(mesh_value_get_interval(ctx, value, &interval) == MESH_OK);
    mesh_value_release(value);
    return interval;
}

static void test_interval_f05(const char *format, const char *specialist)
{
    const MeshNumberInput entries[3][2] = {
        {{.interval = {10, 20}}, {.interval = {1, 1}}},
        {{.interval = {-2, -1}}, {.interval = {1, 3}}},
        {{.interval = {0, 0}}, {.interval = {1, 1}}},
    };
    const MeshRequest normalize = {.operation_id = "distribution.normalize"};
    const MeshRequest expect = {.operation_id = "distribution.expectation"};
    const MeshRequest specialized = {.operation_id = "distribution.expectation_unit_mass"};
    MeshConfig config = mesh_config_default();
    config.budget.max_conversion_depth = 0;
    F05Allocator allocator = {0};
    if (!strcmp(specialist, "S15"))
        config.allocator = (MeshAllocator){&allocator, f05_alloc, f05_realloc, f05_free};
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshValue *values[3];
    MeshNodeId slots[3], outputs[3];
    for (size_t i = 0; i < 3; ++i) {
        values[i] = import_f05_interval(ctx, format, entries[i], i != 0, NULL);
        assert(mesh_graph_input(graph, i, &slots[i]) == MESH_OK);
    }
    const MeshValue *inputs[] = {values[0], values[1], values[2]};
    assert(mesh_graph_add(graph, &normalize, slots, 1, &outputs[2]) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) {
        const MeshNodeId operands[] = {outputs[2], slots[i + 1]};
        assert(mesh_graph_add(graph, &expect, operands, 2, &outputs[i]) == MESH_OK);
    }
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.use_abs_tolerance = true;
    policy.abs_tolerance = 100;
    MeshValue *marker = values[0];
    assert(mesh_call_specialist(ctx, specialist, &specialized, inputs, 2, &policy, &marker) == MESH_NO_ROUTE);
    assert(marker == values[0]);
    MeshValue *normalized = NULL;
    MeshPolicy preparation = policy;
    preparation.use_abs_tolerance = false;
    assert(mesh_call_specialist(ctx, specialist, &normalize, inputs, 1, &preparation, &normalized) == MESH_OK);
    const MeshValue *probability[] = {normalized, values[2]};
    MeshValue *direct = NULL;
    assert(mesh_call_specialist(ctx, specialist, &specialized, probability, 2, &policy, &direct) == MESH_OK);
    check_f05_interval(ctx, direct, 1);
    MeshInterval one_hot;
    assert(mesh_value_get_interval(ctx, direct, &one_hot) == MESH_OK);
    mesh_value_release(direct);
    if (!strcmp(specialist, "S15"))
        check_cp_f05_faults(ctx, &allocator, &specialized, probability, values[0], &policy);

    MeshNumberInput box[2] = {0};
    for (uint64_t x = 0; x < 2; ++x) {
        box[x].interval = evaluate_f05_interval(ctx, specialist, normalized, x, &policy);
        for (int w = 10; w <= 20; w += 10) {
            const long double mass = (x ? 1.0L : w) / (w + 1);
            assert(box[x].interval.lower <= mass && mass <= box[x].interval.upper);
        }
    }

    const MeshNumberInput scale = {.interval = {0.04, 0.1}};
    const bool factor_graph = !strcmp(specialist, "S33");
    MeshValue *reimported = import_f05_interval(ctx, format, factor_graph ? entries[0] : box,
                                                false, factor_graph ? &scale : NULL);
    const MeshValue *uncertified[] = {reimported, values[2]};
    assert(mesh_call_specialist(ctx, specialist, &specialized, uncertified, 2, &policy, &marker) == MESH_NO_ROUTE);
    assert(marker == values[0]);
    MeshGraph *with_certificate = NULL;
    MeshNodeId weights, observable, expectation;
    assert(mesh_graph_create(ctx, &with_certificate) == MESH_OK);
    assert(mesh_graph_input(with_certificate, 0, &weights) == MESH_OK);
    assert(mesh_graph_input(with_certificate, 1, &observable) == MESH_OK);
    const MeshNodeId operands[] = {weights, observable};
    assert(mesh_graph_add(with_certificate, &specialized, operands, 2, &expectation) == MESH_OK);
    assert(mesh_graph_set_outputs(with_certificate, &expectation, 1) == MESH_OK);
    MeshPlan *certified = NULL;
    assert(mesh_plan_compile(ctx, with_certificate, probability, 2, &policy, &certified) == MESH_OK);
    assert(mesh_plan_run(ctx, certified, uncertified, 2, &marker, 1) == MESH_STALE_PLAN);
    assert(marker == values[0]);
    assert(mesh_plan_run(ctx, certified, probability, 2, &direct, 1) == MESH_OK);
    check_f05_interval(ctx, direct, 1);
    mesh_value_release(direct);
    mesh_plan_release(certified);
    mesh_graph_release(with_certificate);

    if (!factor_graph) {
        /* This independent realization belongs to the re-imported box.
         * Its normalized expectation 1/9 is above the certified bound. */
        const MeshNumberInput point[] = {{.interval = {0.5, 0.5}}, {.interval = {0.0625, 0.0625}}};
        for (size_t i = 0; i < 2; ++i)
            assert(box[i].interval.lower <= point[i].interval.lower && point[i].interval.upper <= box[i].interval.upper);
        assert(one_hot.upper < 1.0L / 9);
        assert(mesh_call_specialist(ctx, specialist, &expect, uncertified, 2, &policy, &direct) == MESH_OK);
        MeshInterval result;
        assert(mesh_value_get_interval(ctx, direct, &result) == MESH_OK);
        assert(result.lower <= 1.0L / 9 && 1.0L / 9 <= result.upper);
        mesh_value_release(direct);
        MeshValue *realization = import_f05_interval(ctx, format, point, false, NULL);
        const MeshValue *ordinary[] = {realization, values[2]};
        assert(mesh_call_specialist(ctx, specialist, &expect, ordinary, 2, &policy, &direct) == MESH_OK);
        assert(mesh_value_get_interval(ctx, direct, &result) == MESH_OK);
        assert(result.lower <= 1.0L / 9 && 1.0L / 9 <= result.upper);
        mesh_value_release(direct);
        mesh_value_release(realization);
    }

    const MeshNumberInput zero_entries[] = {{.interval = {0, 1}}, {.interval = {0, 0}}};
    MeshValue *zero = import_f05_interval(ctx, format, zero_entries, false, NULL);
    const MeshValue *invalid[] = {zero, values[1], values[2]};
    for (size_t count = 1; count <= 3; ++count) {
        assert(mesh_graph_set_outputs(graph, outputs, count) == MESH_OK);
        size_t fused_work = 0;
        for (size_t disabled = 0; disabled < 2; ++disabled) {
            policy.disable_fusion = disabled != 0;
            policy.use_abs_tolerance = count < 3;
            policy.abs_tolerance = 100;
            MeshPlan *plan = NULL;
            MeshBlob explain = {0};
            assert(mesh_plan_compile(ctx, graph, inputs, 3, &policy, &plan) == MESH_OK);
            assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
            const char *normal = strstr(explain.data, "operation=distribution.normalize ");
            assert((normal != NULL) == (count > 1 || disabled));
            if (normal) assert(!strstr(normal + 1, "operation=distribution.normalize "));
            const char *first = strstr(explain.data, "fusion=F05");
            assert((first != NULL) == !disabled);
            if (first) {
                const char *second = strstr(first + 1, "fusion=F05");
                assert((second != NULL) == (count > 1));
                if (second) assert(!strstr(second + 1, "fusion=F05"));
            } else assert_fusion_skip(&explain, "F05", "disabled_by_policy");
            mesh_blob_release(ctx, &explain);
            MeshValue *results[3] = {0};
            const size_t before = mesh_context_usage(ctx).charged_work;
            assert(mesh_plan_run(ctx, plan, inputs, 3, results, count) == MESH_OK);
            const size_t charged = mesh_context_usage(ctx).charged_work - before;
            if (disabled) assert(fused_work < charged);
            else fused_work = charged;
            for (size_t i = 0; i < (count > 1 ? 2u : 1u); ++i) check_f05_interval(ctx, results[i], i);
            if (count == 3) {
                MeshPolicy observation = policy;
                observation.use_abs_tolerance = true;
                for (uint64_t x = 0; x < 2; ++x) {
                    const MeshInterval observed = evaluate_f05_interval(ctx, specialist, results[2], x, &observation);
                    assert(observed.lower == box[x].interval.lower && observed.upper == box[x].interval.upper);
                }
            }
            for (size_t i = 0; i < count; ++i) mesh_value_release(results[i]);
            for (size_t i = 0; i < 3; ++i) results[i] = values[i];
            const MeshAccounting valid = mesh_context_usage(ctx);
            assert(mesh_plan_run(ctx, plan, invalid, 3, results, count) == MESH_GUARANTEE);
            const MeshAccounting rejected = mesh_context_usage(ctx);
            assert(valid.live_bytes == rejected.live_bytes && valid.emitted_bytes == rejected.emitted_bytes);
            for (size_t i = 0; i < 3; ++i) assert(results[i] == values[i]);
            mesh_plan_release(plan);

            policy.use_abs_tolerance = true;
            if (count == 3) {
                assert(mesh_plan_compile(ctx, graph, inputs, 3, &policy, &plan) == MESH_OK);
                const MeshAccounting prior = mesh_context_usage(ctx);
                assert(mesh_plan_run(ctx, plan, inputs, 3, results, count) == MESH_GUARANTEE);
                assert(mesh_context_diagnostic(ctx).node == outputs[2]);
                const MeshAccounting failed = mesh_context_usage(ctx);
                assert(prior.live_bytes == failed.live_bytes && prior.emitted_bytes == failed.emitted_bytes &&
                       failed.charged_work > prior.charged_work);
                for (size_t i = 0; i < 3; ++i) assert(results[i] == values[i]);
                mesh_plan_release(plan);
            }
            policy.abs_tolerance = 0.001;
            assert(mesh_plan_compile(ctx, graph, inputs, 3, &policy, &plan) == MESH_OK);
            const MeshAccounting narrow = mesh_context_usage(ctx);
            assert(mesh_plan_run(ctx, plan, inputs, 3, results, count) == MESH_GUARANTEE);
            const MeshAccounting too_wide = mesh_context_usage(ctx);
            assert(narrow.live_bytes == too_wide.live_bytes && narrow.emitted_bytes == too_wide.emitted_bytes);
            for (size_t i = 0; i < 3; ++i) assert(results[i] == values[i]);
            mesh_plan_release(plan);
        }
    }
    mesh_value_release(zero);
    mesh_value_release(reimported);
    mesh_value_release(normalized);
    mesh_graph_release(graph);
    for (size_t i = 0; i < 3; ++i) mesh_value_release(values[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}
