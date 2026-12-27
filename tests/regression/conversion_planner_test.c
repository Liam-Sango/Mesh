#include <mesh/formats/arithmetic.h>
#include <mesh/formats/discrete.h>
#include <mesh/formats/legacy.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/structured_discrete.h>
#include <mesh/formats/symbolic.h>
#include <mesh/formats/tensor.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static void test_mixed_fusions(MeshContext *ctx, const MeshValue *value, const MeshAttr *condition)
{
    MeshGraph *graph = NULL;
    MeshNodeId input, product, conditioned, roots[2];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input) == MESH_OK);
    const MeshRequest multiply = {.operation_id = "function.multiply"};
    const MeshRequest slice = {"function.condition", condition, 2};
    const MeshRequest sum = {.operation_id = "function.sum"};
    const MeshNodeId pair[] = {input, input};
    assert(mesh_graph_add(graph, &multiply, pair, 2, &product) == MESH_OK);
    assert(mesh_graph_add(graph, &sum, &product, 1, &roots[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &slice, &input, 1, &conditioned) == MESH_OK);
    assert(mesh_graph_add(graph, &sum, &conditioned, 1, &roots[1]) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
    const MeshValue *inputs[] = {value};
    MeshPlan *plan = NULL;
    MeshBlob explanation = {0};
    assert(mesh_plan_compile(ctx, graph, inputs, 1, NULL, &plan) == MESH_OK);
    assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
    assert(strstr(explanation.data, "fusion=F01") && !strstr(explanation.data, "fusion=F03"));
    assert(strstr(explanation.data, "operation=function.condition"));
    MeshValue *outputs[2] = {0};
    assert(mesh_plan_run(ctx, plan, inputs, 1, outputs, 2) == MESH_OK);
    assert_result(ctx, outputs[0], "161");
    assert_result(ctx, outputs[1], "11");
    mesh_value_release(outputs[0]);
    mesh_value_release(outputs[1]);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
}

static size_t dense_control_row(uint64_t assignment, size_t n, size_t k, const uint64_t *control)
{
    size_t row = 0;
    for (size_t r = 0; r < k; ++r) {
        unsigned parity = 0;
        for (size_t axis = 0; axis < n; ++axis)
            parity += (unsigned)(((control[r] & assignment) >> axis) & 1u);
        row |= (size_t)(parity % 2) << r;
    }
    return row;
}

static MeshValue *test_control_map(MeshContext *ctx, const uint64_t axes[5], const uint64_t control[2],
                                  const uint64_t masks[4])
{
    const MeshControlXorInput input = {5, 2, axes, control, masks};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "bool.control_xor@1", &input, sizeof input, &value) == MESH_OK);
    return value;
}

static void check_composed_control(MeshContext *ctx, MeshValue *composed, const uint64_t expected[32])
{
    uint64_t point[5];
    const MeshAttr attr = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 5}};
    const MeshRequest evaluate = {"map.evaluate", &attr, 1};
    const MeshValue *in[] = {composed};
    for (size_t x = 0; x < 32; ++x) {
        for (size_t j = 0; j < 5; ++j) point[j] = (x >> j) & 1u;
        MeshValue *observed = NULL;
        assert(mesh_call(ctx, &evaluate, in, 1, NULL, &observed) == MESH_OK);
        MeshBlob bits = {0};
        assert(mesh_value_export(ctx, observed, "array/row-major-u64", NULL, 0, &bits) == MESH_OK);
        assert(bits.size == sizeof point);
        const uint64_t *actual = bits.data;
        for (size_t j = 0; j < 5; ++j) assert(actual[j] == ((expected[x] >> j) & 1u));
        mesh_blob_release(ctx, &bits);
        mesh_value_release(observed);
    }
}

static void test_control_fusion(MeshContext *ctx)
{
    const uint64_t axes[] = {9, 11, 17, 29, 41}, control[] = {7, 26};
    const uint64_t outer[] = {1, 12, 0, 19}, inner[] = {2, 0, 9, 1}, ref[] = {2, 12, 8, 1};
    MeshValue *maps[] = {
        test_control_map(ctx, axes, control, outer),
        test_control_map(ctx, axes, control, inner),
        test_control_map(ctx, axes, control, ref),
    };
    const MeshValue *values[] = {maps[0], maps[1], maps[2]};
    uint64_t composed[32], reference[32];
    int64_t agree = 0;
    bool order_matters = false;
    for (uint64_t x = 0; x < 32; ++x) {
        const size_t row = dense_control_row(x, 5, 2, control);
        const uint64_t middle = x ^ inner[row], reverse_middle = x ^ outer[row];
        composed[x] = middle ^ outer[dense_control_row(middle, 5, 2, control)];
        reference[x] = x ^ ref[row];
        agree += composed[x] == reference[x];
        order_matters |= composed[x] != (reverse_middle ^ inner[dense_control_row(reverse_middle, 5, 2, control)]);
    }
    assert(order_matters && agree > 0 && agree < 32);
    MeshGraph *graph = NULL;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId inputs[3], product, result;
    for (size_t i = 0; i < 3; ++i) assert(mesh_graph_input(graph, i, &inputs[i]) == MESH_OK);
    const MeshRequest compose = {.operation_id = "map.compose"};
    assert(mesh_graph_add(graph, &compose, inputs, 2, &product) == MESH_OK);
    const MeshRequest compare = {.operation_id = "map.compare"};
    MeshNodeId args[] = {product, inputs[2]};
    assert(mesh_graph_add(graph, &compare, args, 2, &result) == MESH_OK);
    const MeshNodeId roots[] = {result, product};
    uint64_t first_witness = UINT64_MAX;
    size_t fused_work = 0;
    for (size_t i = 0; i < 3; ++i) {
        const size_t outputs = i == 2 ? 2 : 1;
        assert(mesh_graph_set_outputs(graph, roots, outputs) == MESH_OK);
        MeshPolicy policy = mesh_policy_default();
        policy.disable_fusion = i == 1;
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, values, 3, &policy, &plan) == MESH_OK);
        MeshBlob explanation = {0};
        assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
        assert((strstr(explanation.data, "fusion=F04") != NULL) == (i == 0));
        assert((strstr(explanation.data, "operation=map.compose ") != NULL) == (i != 0));
        if (i) assert_fusion_skip(&explanation, "F04", i == 1 ? "disabled_by_policy" : "intermediate_observed");
        else assert(!strstr(explanation.data, "fusion_candidate="));
        mesh_blob_release(ctx, &explanation);
        MeshValue *results[2] = {0};
        const size_t before = mesh_context_usage(ctx).charged_work;
        assert(mesh_plan_run(ctx, plan, values, 3, results, outputs) == MESH_OK);
        const size_t work = mesh_context_usage(ctx).charged_work - before;
        if (i == 0) fused_work = work;
        if (i == 1) assert(fused_work < work);
        for (size_t j = 0; j < 2; ++j) {
            MeshValue *count = NULL;
            int64_t actual;
            assert(mesh_tuple_get(ctx, results[0], j, &count) == MESH_OK);
            assert(mesh_value_get_i64(ctx, count, &actual) == MESH_OK && actual == (j ? 32 - agree : agree));
            mesh_value_release(count);
        }
        MeshValue *witness = NULL;
        MeshBlob bytes = {0};
        assert(mesh_tuple_get(ctx, results[0], 2, &witness) == MESH_OK);
        assert(mesh_value_export(ctx, witness, "array/row-major-u64", NULL, 0, &bytes) == MESH_OK);
        assert(bytes.size == 5 * sizeof(uint64_t));
        const uint64_t *bits = bytes.data;
        uint64_t point = 0;
        for (size_t j = 0; j < 5; ++j) {
            assert(bits[j] <= 1);
            point |= bits[j] << j;
        }
        assert(composed[point] != reference[point]);
        if (!i) first_witness = point;
        else assert(first_witness == point);
        mesh_blob_release(ctx, &bytes);
        mesh_value_release(witness);
        if (outputs == 2) check_composed_control(ctx, results[1], composed);
        mesh_value_release(results[1]);
        mesh_value_release(results[0]);
        mesh_plan_release(plan);
    }

    /* Axis order and control rows must match, even at equal dimensions. */
    const uint64_t reversed[] = {11, 9, 17, 29, 41}, other_control[] = {7, 18};
    MeshValue *incompatible[] = {
        test_control_map(ctx, reversed, control, inner),
        test_control_map(ctx, axes, other_control, inner),
    };
    assert(mesh_graph_set_outputs(graph, roots, 1) == MESH_OK);
    uint64_t identical_masks[4] = {0};
    for (uint64_t x = 0; x < 32; ++x)
        identical_masks[dense_control_row(x, 5, 2, control)] = x ^ composed[x];
    MeshValue *identical = test_control_map(ctx, axes, control, identical_masks);
    const MeshValue *equivalent[] = {maps[0], maps[1], identical};
    for (size_t disabled = 0; disabled < 2; ++disabled) {
        MeshPolicy policy = mesh_policy_default();
        policy.disable_fusion = disabled != 0;
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, equivalent, 3, &policy, &plan) == MESH_OK);
        MeshValue *comparison = NULL, *entry = NULL;
        assert(mesh_plan_run(ctx, plan, equivalent, 3, &comparison, 1) == MESH_OK);
        int64_t count;
        assert(mesh_tuple_get(ctx, comparison, 0, &entry) == MESH_OK);
        assert(mesh_value_get_i64(ctx, entry, &count) == MESH_OK && count == 32);
        mesh_value_release(entry);
        entry = NULL;
        assert(mesh_tuple_get(ctx, comparison, 1, &entry) == MESH_OK);
        assert(mesh_value_get_i64(ctx, entry, &count) == MESH_OK && count == 0);
        mesh_value_release(entry);
        entry = comparison;
        assert(mesh_tuple_get(ctx, comparison, 2, &entry) == MESH_INVALID && entry == comparison);
        mesh_value_release(comparison);
        mesh_plan_release(plan);
    }
    mesh_value_release(identical);
    for (size_t i = 0; i < 2; ++i) {
        const MeshValue *invalid[] = {maps[0], incompatible[i], maps[2]};
        MeshPolicy policy = mesh_policy_default();
        for (size_t disabled = 0; disabled < 2; ++disabled) {
            policy.disable_fusion = disabled != 0;
            MeshPlan *plan = NULL;
            assert(mesh_plan_compile(ctx, graph, invalid, 3, &policy, &plan) == MESH_OK);
            MeshValue *untouched = maps[0];
            assert(mesh_plan_run(ctx, plan, invalid, 3, &untouched, 1) == MESH_INVALID);
            assert(untouched == maps[0]);
            mesh_plan_release(plan);
        }
        mesh_value_release(incompatible[i]);
    }

    /* Compiling a replacement operation must preserve validation of compose. */
    const MeshAttr unexpected = {.key = "unexpected", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest bad_compose = {"map.compose", &unexpected, 1};
    assert(mesh_graph_add(graph, &bad_compose, inputs, 2, &args[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &compare, args, 2, &result) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &result, 1) == MESH_OK);
    for (size_t disabled = 0; disabled < 2; ++disabled) {
        MeshPolicy policy = mesh_policy_default();
        policy.disable_fusion = disabled != 0;
        MeshPlan *untouched = NULL;
        assert(mesh_plan_compile(ctx, graph, values, 3, &policy, &untouched) == MESH_INVALID);
        assert(untouched == NULL);
    }
    mesh_graph_release(graph);
    for (size_t i = 0; i < 3; ++i) mesh_value_release(maps[i]);
}

static int64_t dense_control_pullback(uint64_t assignment, size_t n, size_t k,
                                      const uint64_t *control, const uint64_t *masks,
                                      const int64_t *factors)
{
    const uint64_t image = assignment ^ masks[dense_control_row(assignment, n, k, control)];
    int64_t value = 0;
    for (size_t r = 0; r < 2; ++r) {
        int64_t product = n ? 1 : factors[r];
        for (size_t axis = 0; axis < n; ++axis)
            product *= factors[2 * (r * n + axis) + ((image >> axis) & 1u)];
        value += product;
    }
    return value;
}

static void check_control_pullback_guards(MeshContext *ctx, MeshValue *cp, MeshValue *map,
                                         MeshCpI64Input observable, MeshControlXorInput mapping)
{
    const MeshRequest pullback = {.operation_id = "function.pullback"};
    assert(observable.axis_count == 8 && mapping.k == 3);
    uint64_t reordered[8], nonbinary[8];
    memcpy(reordered, observable.axis_ids, sizeof reordered);
    memcpy(nonbinary, observable.arities, sizeof nonbinary);
    reordered[0] = observable.axis_ids[1];
    reordered[1] = observable.axis_ids[0];
    nonbinary[0] = 1;
    nonbinary[1] = 3; /* Same factor count, with two incompatible local arities. */
    for (size_t i = 0; i < 2; ++i) {
        MeshCpI64Input invalid_pair = observable;
        if (i == 0) invalid_pair.axis_ids = reordered;
        else invalid_pair.arities = nonbinary;
        MeshValue *valid_import = NULL;
        assert(mesh_value_import(ctx, "function.cp@1", &invalid_pair, sizeof invalid_pair, &valid_import) == MESH_OK);
        const MeshValue *inputs[] = {valid_import, map};
        MeshValue *unchanged = cp;
        assert(mesh_call_specialist(ctx, "S15", &pullback, inputs, 2, NULL, &unchanged) == MESH_INVALID);
        assert(unchanged == cp);
        mesh_value_release(valid_import);
    }
    uint64_t dependent[] = {mapping.control[0], mapping.control[1], mapping.control[0] ^ mapping.control[1]};
    uint64_t padded[8];
    memcpy(padded, mapping.masks, sizeof padded);
    padded[0] |= UINT64_C(1) << mapping.n;
    const MeshControlXorInput invalid[] = {
        {mapping.n, mapping.k, mapping.axis_ids, dependent, mapping.masks},
        {mapping.n, mapping.k, mapping.axis_ids, mapping.control, padded},
    };
    for (size_t i = 0; i < 2; ++i) {
        MeshValue *unchanged = map;
        assert(mesh_value_import(ctx, "bool.control_xor@1", &invalid[i], sizeof invalid[i], &unchanged) == MESH_INVALID);
        assert(unchanged == map);
    }
}

static void test_control_pullback(size_t n, size_t k, bool rank_refusal)
{
    uint64_t ids[8], arities[8], control[3], masks[8];
    int64_t factors[32] = {2, -1};
    const int64_t pattern[2][4][2] = {
        {{2, -1}, {1, 0}, {-1, 2}, {1, -2}},
        {{-2, 1}, {-1, 1}, {2, 1}, {-1, -2}},
    };
    const uint64_t mask_pattern[] = {0x96, 0x3b, 0xe1, 0x5d, 0xcb, 0x12, 0x64, 0xf7};
    const size_t rows = (size_t)1 << k, points = (size_t)1 << n;
    const uint64_t high = (points - 1) & ~(uint64_t)(rows - 1);
    for (size_t axis = 0; axis < n; ++axis) {
        ids[axis] = 91 - 3 * axis;
        arities[axis] = 2;
        for (size_t term = 0; term < 2; ++term)
            for (size_t x = 0; x < 2; ++x)
                factors[2 * (term * n + axis) + x] = pattern[term][axis % 4][x];
    }
    for (size_t row = 0; row < k; ++row) {
        /* A triangular pivot block guarantees full rank. Free columns add
         * overlapping parities, and masks can also change pivot bits. */
        control[row] = (UINT64_C(1) << row) | (row ? UINT64_C(1) << (row - 1) : 0) |
                       (mask_pattern[row] & high) | (high ? UINT64_C(1) << (n - 1) : 0);
    }
    for (size_t row = 0; row < rows; ++row)
        masks[row] = mask_pattern[row] & (points - 1);

    MeshConfig config = mesh_config_default();
    config.budget.max_rank = 2 * rows * rows - (rank_refusal ? 1 : 0);
    config.budget.max_context_bits = k;
    config.budget.output_bytes = points * sizeof(int64_t);
    config.budget.work_units = UINT32_MAX;
    MeshContext *ctx = NULL;
    MeshValue *cp = NULL, *map = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const MeshCpI64Input observable = {ids, arities, n, 2, factors, n ? 4 * n : 2};
    const MeshControlXorInput mapping = {n, k, ids, control, masks};
    const MeshRequest pullback = {.operation_id = "function.pullback"};
    assert(mesh_value_import(ctx, "function.cp@1", &observable, sizeof observable, &cp) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.control_xor@1", &mapping, sizeof mapping, &map) == MESH_OK);
    const MeshValue *inputs[] = {cp, map};
    MeshValue *pulled = cp;
    const MeshApiStatus status = !rank_refusal && (n + k) % 2
                                     ? mesh_call(ctx, &pullback, inputs, 2, NULL, &pulled)
                                     : mesh_call_specialist(ctx, "S15.cp.control_pullback.v1", &pullback, inputs, 2,
                                                            NULL, &pulled);
    if (rank_refusal) {
        assert(status == MESH_BUDGET && pulled == cp);
    } else {
        assert(status == MESH_OK && pulled != cp);
        MeshValueInfo info;
        assert(mesh_value_describe(pulled, &info) == MESH_OK);
        assert(info.domain == MESH_DOMAIN_Q && info.guarantee == MESH_PRECISION_EXACT);
        assert(info.logical_axis_count == n && info.rank_upper <= 2 * rows * rows);
        MeshAttr range[] = {
            {.key = "offset", .kind = MESH_ATTR_U64, .as.u64 = 0},
            {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = points},
        };
        MeshBlob block = {0};
        const MeshApiStatus export_status = mesh_value_export(ctx, pulled, "array/row-major-i64", range, 2, &block);
        if (export_status != MESH_OK)
            fprintf(stderr, "CP pullback n=%zu k=%zu readout: %s\n", n, k, mesh_status_string(export_status));
        assert(export_status == MESH_OK && block.size == points * sizeof(int64_t));
        const int64_t *actual = block.data;
        for (size_t offset = 0; offset < points; ++offset) {
            uint64_t assignment = 0;
            for (size_t axis = 0; axis < n; ++axis)
                assignment |= (uint64_t)((offset >> (n - 1 - axis)) & 1u) << axis;
            assert(actual[offset] == dense_control_pullback(assignment, n, k, control, masks, factors));
        }
        assert(mesh_context_usage(ctx).emitted_bytes == points * sizeof(int64_t));
        range[1].as.u64 = 1;
        MeshBlob unchanged = block;
        assert(mesh_value_export(ctx, pulled, "array/row-major-i64", range, 2, &unchanged) == MESH_BUDGET);
        assert(unchanged.data == block.data && unchanged.size == block.size);
        mesh_blob_release(ctx, &block);
        mesh_value_release(pulled);
        if (n == 8 && k == 3) check_control_pullback_guards(ctx, cp, map, observable, mapping);
    }
    mesh_value_release(map);
    mesh_value_release(cp);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    if (rank_refusal) {
        config.budget.max_context_bits = k - 1;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "function.cp@1", &observable, sizeof observable, &cp) == MESH_OK);
        map = cp;
        assert(mesh_value_import(ctx, "bool.control_xor@1", &mapping, sizeof mapping, &map) == MESH_BUDGET);
        assert(map == cp);
        mesh_value_release(cp);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void test_routed_conversion(MeshContext *ctx)
{
    const uint64_t axis[] = {9};
    const uint32_t one = 1;
    const uint64_t mask[] = {1};
    const uint8_t invert[] = {1};
    const MeshNumberInput coefficient[] = {{.numerator = {1, 1, &one}}};
    const MeshSymbolicInput function = {1, 1, axis, mask, coefficient, MESH_DOMAIN_Z};
    const MeshUnaryInput unary = {1, axis, invert};
    MeshValue *poly = NULL, *map = NULL;
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &function, sizeof function, &poly) ==
           MESH_OK);
    assert(mesh_value_import(ctx, "bool.unary_product@1", &unary, sizeof unary, &map) == MESH_OK);
    const MeshValue *inputs[] = {poly, map};
    const MeshRequest pullback = {.operation_id = "function.pullback"};
    MeshGraph *graph = NULL;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId slots[2], root;
    assert(mesh_graph_input(graph, 0, &slots[0]) == MESH_OK);
    assert(mesh_graph_input(graph, 1, &slots[1]) == MESH_OK);
    assert(mesh_graph_add(graph, &pullback, slots, 2, &root) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, inputs, 2, NULL, &plan) == MESH_OK);
    MeshBlob explanation = {0};
    assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
    assert(strstr(explanation.data, "conversion=B03.") != NULL);
    assert(strstr(explanation.data, "conversion=B07.") != NULL);
    MeshValue *pulled = NULL;
    assert(mesh_plan_run(ctx, plan, inputs, 2, &pulled, 1) == MESH_OK);
    const MeshValue *pulled_input[] = {pulled};
    for (uint64_t bit = 0; bit <= 1; ++bit) {
        const MeshAttr x = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&bit, 1}};
        const MeshRequest eval = {"function.evaluate", &x, 1};
        MeshValue *at = NULL;
        assert(mesh_call(ctx, &eval, pulled_input, 1, NULL, &at) == MESH_OK);
        int64_t result;
        assert(mesh_value_get_i64(ctx, at, &result) == MESH_OK && result == (int64_t)(1 - bit));
        mesh_value_release(at);
    }
    const uint64_t renamed_axis[] = {10};
    const MeshUnaryInput renamed = {1, renamed_axis, invert};
    MeshValue *different_axis = NULL;
    assert(mesh_value_import(ctx, "bool.unary_product@1", &renamed, sizeof renamed, &different_axis) ==
           MESH_OK);
    const MeshValue *replacement[] = {poly, different_axis};
    MeshValue *untouched = pulled;
    assert(mesh_plan_run(ctx, plan, replacement, 2, &untouched, 1) == MESH_STALE_PLAN &&
           untouched == pulled);
    mesh_value_release(different_axis);
    mesh_value_release(pulled);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(map);
    mesh_value_release(poly);
}

static int64_t relation_path_product(MeshDomain domain, int64_t left, int64_t right)
{
    if (domain == MESH_DOMAIN_BOOL) return left && right;
    if (domain == MESH_DOMAIN_MINPLUS)
        return left == INT64_MAX || right == INT64_MAX ? INT64_MAX : left + right;
    return left * right;
}

static int64_t relation_path_sum(MeshDomain domain, int64_t left, int64_t right)
{
    if (domain == MESH_DOMAIN_BOOL) return left || right;
    if (domain == MESH_DOMAIN_MINPLUS) return left < right ? left : right;
    return left + right;
}

static void relation_entries(MeshDomain domain, const int64_t *units, size_t count,
                             const uint32_t *denominator, uint32_t *magnitudes, MeshNumberInput *entries)
{
    for (size_t i = 0; i < count; ++i) {
        entries[i] = (MeshNumberInput){0};
        const int64_t number = units[i];
        if (domain == MESH_DOMAIN_MINPLUS && number == INT64_MAX) {
            entries[i].positive_infinity = true;
        } else if (number) {
            magnitudes[i] = (uint32_t)(number < 0 ? -number : number);
            entries[i].numerator = (MeshIntegerInput){number < 0 ? -1 : 1, 1, &magnitudes[i]};
            if (domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_MINPLUS)
                entries[i].denominator = (MeshIntegerInput){1, 1, denominator};
        }
    }
}

static void assert_relation_scalar(MeshContext *ctx, const MeshValue *cell, MeshDomain domain,
                                    int64_t expected, int64_t denominator)
{
    if (domain == MESH_DOMAIN_BOOL || domain == MESH_DOMAIN_NAT) {
        int64_t actual;
        assert(mesh_value_get_i64(ctx, cell, &actual) == MESH_OK && actual == expected);
    } else if (domain == MESH_DOMAIN_MINPLUS && expected == INT64_MAX) {
        assert_result(ctx, cell, "+inf");
    } else {
        assert(denominator > 0);
        uint64_t a = expected < 0 ? UINT64_C(0) - (uint64_t)expected : (uint64_t)expected;
        uint64_t b = (uint64_t)denominator;
        while (b) {
            const uint64_t remainder = a % b;
            a = b;
            b = remainder;
        }
        const int64_t numerator = expected / (int64_t)a, divisor = denominator / (int64_t)a;
        char value[64];
        if (divisor == 1)
            snprintf(value, sizeof value, "%" PRId64, numerator);
        else
            snprintf(value, sizeof value, "%" PRId64 "/%" PRId64, numerator, divisor);
        assert_result(ctx, cell, value);
    }
}

static MeshValue *check_relation_cells(MeshContext *ctx, MeshValue *matrix, MeshDomain domain,
                                       const int64_t expected[4], int64_t denominator)
{
    const MeshRequest full = {.operation_id = "relation.endpoint"};
    const MeshValue *args[] = {matrix};
    MeshValue *alias = NULL;
    assert(mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &full, args, 1, NULL, &alias) == MESH_OK);
    assert(alias == matrix);
    mesh_value_release(matrix);
    const MeshValue *retained[] = {alias};
    for (size_t i = 0; i < 4; ++i) {
        const MeshAttr coordinate[] = {{"row", MESH_ATTR_U64, {.u64 = i / 2}},
                                        {"col", MESH_ATTR_U64, {.u64 = i % 2}}};
        const MeshRequest endpoint = {"relation.endpoint", coordinate, 2};
        MeshValue *cell = NULL;
        assert(mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &endpoint, retained, 1, NULL, &cell) ==
               MESH_OK);
        assert_relation_scalar(ctx, cell, domain, expected[i], denominator);
        mesh_value_release(cell);
    }
    return alias;
}

static void check_relation_oracles(MeshDomain domain)
{
    const uint64_t from[] = {70, 2}, shared[] = {11, 25, 3}, to[] = {77, 42}, permuted[] = {25, 11, 3};
    const uint64_t repeated[] = {11, 11, 3};
    const uint32_t one = 1, two = 2;
    const int64_t ordinary_a[] = {1, 3, 0, 2, 1, 2}, ordinary_b[] = {2, 1, 0, 1, 3, 0};
    const int64_t bool_a[] = {1, 0, 0, 1, 1, 1}, bool_b[] = {1, 1, 0, 1, 1, 0};
    const int64_t tropical_a[] = {-3, 3, 0, INT64_MAX, -1, 2};
    const int64_t tropical_b[] = {2, INT64_MAX, -2, INT64_MAX, 3, INT64_MAX};
    const int64_t square_ordinary[] = {1, 3, 2, 0}, square_bool[] = {0, 1, 1, 0},
                  square_tropical[] = {INT64_MAX, -1, 3, INT64_MAX};
    const int64_t *a = domain == MESH_DOMAIN_BOOL ? bool_a : domain == MESH_DOMAIN_MINPLUS ? tropical_a : ordinary_a;
    const int64_t *b = domain == MESH_DOMAIN_BOOL ? bool_b : domain == MESH_DOMAIN_MINPLUS ? tropical_b : ordinary_b;
    const int64_t *sq = domain == MESH_DOMAIN_BOOL ? square_bool :
        domain == MESH_DOMAIN_MINPLUS ? square_tropical : square_ordinary;
    const int64_t zero = domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0;
    uint32_t magnitudes[16];
    MeshNumberInput le[6], re[6], se[4];
    relation_entries(domain, a, 6, &two, magnitudes, le);
    relation_entries(domain, b, 6, &two, magnitudes + 6, re);
    relation_entries(domain, sq, 4, &two, magnitudes + 12, se);
    const MeshRelationInput left = {domain, 2, 3, from, shared, le};
    const MeshRelationInput right = {domain, 3, 2, shared, to, re};
    const MeshRelationInput square = {domain, 2, 2, from, from, se};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshValue *x = NULL, *y = NULL, *s = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", &left, sizeof left, &x) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", &right, sizeof right, &y) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", &square, sizeof square, &s) == MESH_OK);
    const MeshRequest compose = {.operation_id = "relation.compose"};
    const MeshValue *args[] = {x, y};
    int64_t expected[4];
    for (size_t i = 0; i < 4; ++i) {
        expected[i] = zero;
        for (size_t k = 0; k < 3; ++k) {
            const int64_t path = relation_path_product(domain, a[3 * (i / 2) + k], b[2 * k + i % 2]);
            expected[i] = relation_path_sum(domain, expected[i], path);
        }
    }
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        MeshValue *product = NULL;
        const MeshApiStatus status = pinned ?
            mesh_call_specialist(ctx, "S14.relation.compose.v1", &compose, args, 2, NULL, &product) :
            mesh_call(ctx, &compose, args, 2, NULL, &product);
        assert(status == MESH_OK);
        for (size_t i = 0; i < 2; ++i) {
            MeshAxisGroup group;
            assert(mesh_value_axis_group(product, "input", i, &group) == MESH_OK && group.id_base == from[i]);
            assert(mesh_value_axis_group(product, "output", i, &group) == MESH_OK && group.id_base == to[i]);
        }
        product = check_relation_cells(ctx, product, domain, expected,
                                       domain == MESH_DOMAIN_Q ? 4 : domain == MESH_DOMAIN_MINPLUS ? 2 : 1);
        mesh_value_release(product);
    }
    MeshRelationInput malformed = right;
    malformed.row_ids = repeated;
    MeshValue *unchanged = x;
    assert(mesh_value_import(ctx, "relation.chain@1", &malformed, sizeof malformed, &unchanged) == MESH_INVALID);
    assert(unchanged == x);
    malformed.row_ids = permuted;
    MeshValue *misaligned = NULL;
    assert(mesh_value_import(ctx, "relation.chain@1", &malformed, sizeof malformed, &misaligned) == MESH_OK);
    const MeshValue *bad[] = {x, misaligned};
    assert(mesh_call_specialist(ctx, "S14.relation.compose.v1", &compose, bad, 2, NULL, &unchanged) == MESH_INVALID);
    assert(unchanged == x);
    mesh_value_release(misaligned);
    malformed = left;
    malformed.rows = SIZE_MAX;
    assert(mesh_value_import(ctx, "relation.chain@1", &malformed, sizeof malformed, &unchanged) == MESH_RANGE);
    assert(unchanged == x);
    if (domain == MESH_DOMAIN_Q) {
        le[0].numerator.sign = -1;
        assert(mesh_value_import(ctx, "relation.chain@1", &left, sizeof left, &unchanged) == MESH_INVALID);
    }

    MeshAttr exponent = {"power", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest power = {"relation.power", &exponent, 1};
    const MeshValue *base[] = {s};
    assert(mesh_call_specialist(ctx, "S14.relation.power.v1", &power, args, 1, NULL, &unchanged) == MESH_INVALID);
    const MeshAttr wrong_cell[] = {{"row", MESH_ATTR_U64, {.u64 = 2}}, {"col", MESH_ATTR_U64, {.u64 = 0}}};
    const MeshRequest malformed_cell = {"relation.endpoint", wrong_cell, 2},
                      missing_coordinate = {"relation.endpoint", wrong_cell, 1};
    assert(mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &malformed_cell, base, 1, NULL, &unchanged) ==
           MESH_INVALID);
    assert(mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &missing_coordinate, base, 1, NULL, &unchanged) ==
           MESH_INVALID);
    assert(unchanged == x);
    for (size_t steps = 0; steps <= 3; ++steps) {
        for (size_t i = 0; i < 4; ++i) {
            const int64_t identity = domain == MESH_DOMAIN_MINPLUS ? 0 : 1;
            expected[i] = steps == 0 && i / 2 == i % 2 ? identity : zero;
            if (!steps) continue;
            const size_t paths = (size_t)1 << (steps - 1);
            for (size_t bits = 0; bits < paths; ++bits) {
                size_t previous = i / 2;
                int64_t cost = identity;
                for (size_t hop = 0; hop < steps; ++hop) {
                    const size_t next = hop + 1 == steps ? i % 2 : (bits >> hop) & 1;
                    cost = relation_path_product(domain, cost, sq[2 * previous + next]);
                    previous = next;
                }
                expected[i] = relation_path_sum(domain, expected[i], cost);
            }
        }
        exponent.as.u64 = steps;
        MeshValue *powered = NULL;
        const MeshApiStatus status = steps % 2 ? mesh_call(ctx, &power, base, 1, NULL, &powered) :
            mesh_call_specialist(ctx, "S14.relation.power.v1", &power, base, 1, NULL, &powered);
        assert(status == MESH_OK);
        powered = check_relation_cells(ctx, powered, domain, expected,
                                       domain == MESH_DOMAIN_Q ? (int64_t)1 << steps :
                                       domain == MESH_DOMAIN_MINPLUS ? 2 : 1);
        mesh_value_release(powered);
    }
    if (domain == MESH_DOMAIN_BOOL) {
        exponent.as.u64 = UINT64_MAX;
        MeshValue *powered = NULL;
        assert(mesh_call_specialist(ctx, "S14.relation.power.v1", &power, base, 1, NULL, &powered) == MESH_OK);
        powered = check_relation_cells(ctx, powered, domain, square_bool, one);
        mesh_value_release(powered);
    }
    const int id = (int)domain;
    printf("registration_oracle S14.relation.compose.v1 inputs=%d,%d domain=%d case=rectangular-semiring-product checks=4\n",
           id, id, id);
    printf("registration_oracle S14.relation.power.v1 inputs=%d domain=%d case=enumerated-semiring-paths checks=%d\n",
           id, id, domain == MESH_DOMAIN_BOOL ? 12 : 8);
    printf("registration_oracle S14.relation.endpoint.v1 inputs=%d domain=%d case=enumerated-semiring-endpoints checks=%d\n",
           id, id, domain == MESH_DOMAIN_BOOL ? 28 : 24);
    mesh_value_release(s);
    mesh_value_release(y);
    mesh_value_release(x);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshValue *relation_cell(MeshContext *ctx, const MeshValue *relation, size_t row, size_t col)
{
    const MeshAttr at[] = {{"row", MESH_ATTR_U64, {.u64 = row}}, {"col", MESH_ATTR_U64, {.u64 = col}}};
    const MeshRequest endpoint = {"relation.endpoint", at, 2};
    const MeshValue *args[] = {relation};
    MeshValue *value = NULL;
    assert(mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &endpoint, args, 1, NULL, &value) == MESH_OK);
    return value;
}

enum { CHAIN_LINKS = 4, CHAIN_CELLS = 6, CHAIN_COMMON = 210 };
static const size_t relation_chain_width[] = {2, 3, 2, 3, 2};
static const uint64_t relation_chain_ids[][3] = {{73, 19}, {4, 99, 22}, {81, 32}, {17, 7, 54}, {18, 109}};
static const uint32_t relation_chain_denominators[] = {6, 10, 14, 15};

typedef struct { int64_t entries[CHAIN_LINKS][CHAIN_CELLS]; } RelationChainFixture;

static RelationChainFixture relation_chain_fixture(MeshDomain domain)
{
    RelationChainFixture result = {{{2, 0, 0, 0, 5, 7}, {4, 0, 1, 2, 0, 3},
                                    {3, 0, 4, 0, 2, 5}, {1, 0, 0, 2, 3, 0}}};
    if (domain == MESH_DOMAIN_MINPLUS) {
        const int64_t inf = INT64_MAX;
        result = (RelationChainFixture){{{-3, inf, inf, 2, -5, 7}, {6, inf, -4, 1, inf, -2},
                                         {-7, inf, 3, inf, -5, 2}, {2, inf, inf, -6, 3, inf}}};
    } else if (domain == MESH_DOMAIN_BOOL) {
        for (size_t link = 0; link < CHAIN_LINKS; ++link)
            for (size_t i = 0; i < CHAIN_CELLS; ++i)
                result.entries[link][i] = result.entries[link][i] != 0;
    }
    return result;
}

/* Enumerate complete state sequences without contracting intermediate tables.
 * Products in Q use the product of the source denominators. In min-plus,
 * 210 is a common unit for every finite edge cost before taking the minimum. */
static int64_t relation_chain_oracle(const RelationChainFixture *fixture, MeshDomain domain, size_t links,
                                     int64_t *expected)
{
    size_t paths = 1;
    int64_t denominator = domain == MESH_DOMAIN_MINPLUS ? CHAIN_COMMON : 1;
    for (size_t k = 0; k < links; ++k) {
        if (k) paths *= relation_chain_width[k];
        if (domain == MESH_DOMAIN_Q) denominator *= relation_chain_denominators[k];
    }
    const size_t rows = relation_chain_width[0], cols = relation_chain_width[links];
    for (size_t row = 0; row < rows; ++row)
        for (size_t col = 0; col < cols; ++col) {
            int64_t aggregate = domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0;
            for (size_t path = 0; path < paths; ++path) {
                int64_t term = domain == MESH_DOMAIN_MINPLUS ? 0 : 1;
                size_t digits = path, from = row;
                for (size_t k = 0; k < links; ++k) {
                    const size_t width = relation_chain_width[k + 1];
                    const size_t to = k + 1 == links ? col : digits % width;
                    digits /= width;
                    int64_t weight = fixture->entries[k][from * width + to];
                    if (domain == MESH_DOMAIN_MINPLUS && weight != INT64_MAX)
                        weight *= CHAIN_COMMON / relation_chain_denominators[k];
                    term = relation_path_product(domain, term, weight);
                    from = to;
                }
                aggregate = relation_path_sum(domain, aggregate, term);
            }
            expected[row * cols + col] = aggregate;
        }
    return denominator;
}

static MeshValue *import_relation_chain_link(MeshContext *ctx, MeshDomain domain, const int64_t *units,
                                             uint32_t denominator, size_t from, size_t to, const uint64_t *row_ids)
{
    const size_t rows = relation_chain_width[from], cols = relation_chain_width[to];
    uint32_t magnitudes[CHAIN_CELLS];
    MeshNumberInput entries[CHAIN_CELLS];
    assert(rows * cols <= CHAIN_CELLS);
    relation_entries(domain, units, rows * cols, &denominator, magnitudes, entries);
    const MeshRelationInput input = {domain, rows, cols, row_ids, relation_chain_ids[to], entries};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &value) == MESH_OK);
    return value;
}

static void check_chain_relation(MeshContext *ctx, const MeshValue *relation, MeshDomain domain,
                                 size_t from, size_t to, const int64_t *expected, int64_t denominator)
{
    const size_t rows = relation_chain_width[from], cols = relation_chain_width[to];
    MeshValueInfo info;
    assert(mesh_value_describe(relation, &info) == MESH_OK && info.domain == domain &&
           info.guarantee == MESH_PRECISION_EXACT && !strcmp(info.format_id, "relation.chain@1"));
    for (size_t i = 0; i < rows; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(relation, "input", i, &axis) == MESH_OK && axis.id_base == relation_chain_ids[from][i]);
    }
    for (size_t i = 0; i < cols; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(relation, "output", i, &axis) == MESH_OK && axis.id_base == relation_chain_ids[to][i]);
    }
    MeshAxisGroup extra;
    assert(mesh_value_axis_group(relation, "input", rows, &extra) == MESH_RANGE);
    assert(mesh_value_axis_group(relation, "output", cols, &extra) == MESH_RANGE);
    for (size_t i = 0; i < rows; ++i)
        for (size_t j = 0; j < cols; ++j) {
            MeshValue *cell = relation_cell(ctx, relation, i, j);
            assert_relation_scalar(ctx, cell, domain, expected[i * cols + j], denominator);
            mesh_value_release(cell);
        }
}

static MeshApiStatus compose_chain_pair(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                        bool pinned, MeshValue **out)
{
    const MeshValue *args[] = {left, right};
    const MeshRequest compose = {.operation_id = "relation.compose"};
    return pinned ? mesh_call_specialist(ctx, "S14.relation.compose.v1", &compose, args, 2, NULL, out) :
                    mesh_call(ctx, &compose, args, 2, NULL, out);
}

static size_t check_relation_chain_plan(MeshContext *ctx, MeshDomain domain, const RelationChainFixture *fixture,
                                        MeshValue *const *links, const int64_t *expected, int64_t denominator)
{
    MeshGraph *graph = NULL;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId slots[CHAIN_LINKS], parts[2], outputs[2];
    const MeshRequest compose = {.operation_id = "relation.compose"};
    for (size_t i = 0; i < CHAIN_LINKS; ++i)
        assert(mesh_graph_input(graph, i, &slots[i]) == MESH_OK);
    assert(mesh_graph_add(graph, &compose, slots, 2, &parts[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &compose, slots + 2, 2, &parts[1]) == MESH_OK);
    assert(mesh_graph_add(graph, &compose, parts, 2, &outputs[1]) == MESH_OK);
    outputs[0] = parts[0];
    assert(mesh_graph_set_outputs(graph, outputs, 2) == MESH_OK);
    const MeshValue *args[] = {links[0], links[1], links[2], links[3]};
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, args, CHAIN_LINKS, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);
    int64_t prefix[4];
    const int64_t prefix_denominator = relation_chain_oracle(fixture, domain, 2, prefix);
    size_t width = 0;
    for (size_t replay = 0; replay < 2; ++replay) {
        MeshValue *values[2] = {NULL, NULL};
        assert(mesh_plan_run(ctx, plan, args, CHAIN_LINKS, values, 2) == MESH_OK);
        check_chain_relation(ctx, values[0], domain, 0, 2, prefix, prefix_denominator);
        check_chain_relation(ctx, values[1], domain, 0, 4, expected, denominator);
        MeshValueInfo info;
        assert(mesh_value_describe(values[1], &info) == MESH_OK);
        width = info.coefficient_bits_upper;
        if (!replay) {
            const uint64_t reversed[] = {relation_chain_ids[2][1], relation_chain_ids[2][0]};
            MeshValue *changed = import_relation_chain_link(ctx, domain, fixture->entries[2],
                                                           relation_chain_denominators[2], 2, 3, reversed);
            const MeshValue *replacement[] = {links[0], links[1], changed, links[3]};
            MeshValue *untouched[] = {values[0], values[1]};
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(mesh_plan_run(ctx, plan, replacement, CHAIN_LINKS, untouched, 2) == MESH_STALE_PLAN);
            assert(untouched[0] == values[0] && untouched[1] == values[1]);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            mesh_value_release(changed);
        }
        mesh_value_release(values[1]);
        mesh_value_release(values[0]);
    }
    mesh_plan_release(plan);
    return width;
}

static void import_chain_links(MeshContext *ctx, MeshDomain domain, const RelationChainFixture *fixture, MeshValue **links)
{
    for (size_t k = 0; k < CHAIN_LINKS; ++k)
        links[k] = import_relation_chain_link(ctx, domain, fixture->entries[k], relation_chain_denominators[k],
                                             k, k + 1, relation_chain_ids[k]);
}

static void check_chain_relation_cap(MeshDomain domain, const RelationChainFixture *fixture,
                                     const int64_t *expected, int64_t denominator, size_t width, bool admit)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.max_coefficient_bits = width - !admit;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *links[CHAIN_LINKS], *left = NULL, *right = NULL;
    import_chain_links(ctx, domain, fixture, links);
    assert(compose_chain_pair(ctx, links[0], links[1], true, &left) == MESH_OK);
    assert(compose_chain_pair(ctx, links[2], links[3], true, &right) == MESH_OK);
    MeshValue *out = left;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = compose_chain_pair(ctx, left, right, true, &out);
    if (admit) {
        assert(status == MESH_OK);
        check_chain_relation(ctx, out, domain, 0, 4, expected, denominator);
        mesh_value_release(out);
    } else {
        assert(status == MESH_BUDGET && out == left);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    }
    mesh_value_release(right);
    mesh_value_release(left);
    for (size_t i = 0; i < CHAIN_LINKS; ++i) mesh_value_release(links[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_rectangular_relation_chain(MeshDomain domain)
{
    const RelationChainFixture fixture = relation_chain_fixture(domain);
    int64_t expected[4];
    const int64_t denominator = relation_chain_oracle(&fixture, domain, CHAIN_LINKS, expected);
    assert(expected[1] == (domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0));
    assert(expected[0] != (domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0));
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    if (domain == MESH_DOMAIN_BOOL) config.budget.max_coefficient_bits = 1;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *links[CHAIN_LINKS], *left = NULL, *right = NULL;
    import_chain_links(ctx, domain, &fixture, links);
    for (size_t association = 0; association < 2; ++association) {
        const bool reverse = association != 0;
        const size_t head = reverse ? CHAIN_LINKS - 1 : 0;
        MeshValue *chain = links[head];
        assert(mesh_value_retain(chain) == MESH_OK);
        for (size_t k = 1; k < CHAIN_LINKS; ++k) {
            const size_t next = reverse ? head - k : k;
            const MeshValue *a = reverse ? links[next] : chain;
            const MeshValue *b = reverse ? chain : links[next];
            MeshValue *product = NULL;
            assert(compose_chain_pair(ctx, a, b, !reverse, &product) == MESH_OK);
            mesh_value_release(chain);
            chain = product;
        }
        check_chain_relation(ctx, chain, domain, 0, 4, expected, denominator);
        mesh_value_release(chain);
    }
    const size_t width = check_relation_chain_plan(ctx, domain, &fixture, links, expected, denominator);
    const int64_t zero = domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0;
    const int64_t one = domain == MESH_DOMAIN_MINPLUS ? 0 : 1;
    const int64_t identity[] = {one, zero, zero, one};
    MeshValue *first = import_relation_chain_link(ctx, domain, identity, 1, 0, 0, relation_chain_ids[0]);
    MeshValue *last = import_relation_chain_link(ctx, domain, identity, 1, 4, 4, relation_chain_ids[4]);
    assert(compose_chain_pair(ctx, first, links[0], true, &left) == MESH_OK);
    assert(compose_chain_pair(ctx, links[3], last, false, &right) == MESH_OK);
    const bool rational = domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_MINPLUS;
    check_chain_relation(ctx, left, domain, 0, 1, fixture.entries[0], rational ? relation_chain_denominators[0] : 1);
    check_chain_relation(ctx, right, domain, 3, 4, fixture.entries[3], rational ? relation_chain_denominators[3] : 1);
    mesh_value_release(right);
    mesh_value_release(left);
    mesh_value_release(last);
    mesh_value_release(first);
    for (size_t i = 0; i < CHAIN_LINKS; ++i) mesh_value_release(links[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    if (domain == MESH_DOMAIN_BOOL) {
        assert(width == 1);
    } else {
        assert(width > 1);
        check_chain_relation_cap(domain, &fixture, expected, denominator, width, false);
        check_chain_relation_cap(domain, &fixture, expected, denominator, width, true);
    }
}

static void check_default_relation_power(void)
{
    enum { states = 16, hops = 4 };
    const uint32_t one = 1;
    uint64_t labels[states];
    MeshNumberInput entries[states * states] = {0};
    for (size_t i = 0; i < states; ++i) {
        labels[i] = 20 + 2 * i;
        entries[states * i + (i + 1) % states].numerator = (MeshIntegerInput){1, 1, &one};
        entries[states * i + (i + 2) % states].numerator = (MeshIntegerInput){1, 1, &one};
    }
    const MeshRelationInput input = {MESH_DOMAIN_NAT, states, states, labels, labels, entries};
    const MeshAttr exponent = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = hops};
    const MeshRequest power = {"relation.power", &exponent, 1};
    MeshContext *ctx = NULL;
    MeshValue *matrix = NULL, *powered = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &matrix) == MESH_OK);
    const MeshValue *args[] = {matrix};
    const MeshApiStatus status = mesh_call_specialist(ctx, "S14.relation.power.v1", &power, args, 1, NULL, &powered);
    if (status != MESH_OK)
        fprintf(stderr, "16-state natural relation power: %s\n", mesh_status_string(status));
    assert(status == MESH_OK);
    const int64_t counts[] = {1, 4, 6, 4, 1};
    for (size_t col = 0; col < states; ++col) {
        MeshValue *value = relation_cell(ctx, powered, 0, col);
        int64_t actual = -1;
        const int64_t expected = col >= hops && col <= 2 * hops ? counts[col - hops] : 0;
        assert(mesh_value_get_i64(ctx, value, &actual) == MESH_OK && actual == expected);
        mesh_value_release(value);
    }
    mesh_value_release(powered);
    mesh_value_release(matrix);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

enum { MIXED_RELATION_STATES = 3, MIXED_RELATION_HOPS = 6, MIXED_RELATION_CELLS = 9 };

static void check_mixed_relation_endpoints(MeshContext *ctx, const MeshValue *matrix,
                                           const uint32_t *numerators, const uint32_t *denominators)
{
    const int64_t scale = 60;
    int64_t denominator = 1;
    size_t paths = 1;
    for (size_t i = 1; i < MIXED_RELATION_HOPS; ++i) {
        paths *= MIXED_RELATION_STATES;
        denominator *= scale;
    }
    denominator *= scale;
    for (size_t row = 0; row < MIXED_RELATION_STATES; ++row) {
        for (size_t col = 0; col < MIXED_RELATION_STATES; ++col) {
            int64_t expected = 0;
            for (size_t path = 0; path < paths; ++path) {
                size_t previous = row, choices = path;
                int64_t product = 1;
                for (size_t hop = 0; hop < MIXED_RELATION_HOPS; ++hop) {
                    const size_t next = hop + 1 == MIXED_RELATION_HOPS ? col : choices % MIXED_RELATION_STATES;
                    const size_t cell = previous * MIXED_RELATION_STATES + next;
                    assert(scale % denominators[cell] == 0);
                    product *= numerators[cell] * (scale / denominators[cell]);
                    previous = next;
                    choices /= MIXED_RELATION_STATES;
                }
                expected += product;
            }
            MeshValue *value = relation_cell(ctx, matrix, row, col);
            assert_relation_scalar(ctx, value, MESH_DOMAIN_Q, expected, denominator);
            mesh_value_release(value);
        }
    }
}

static void check_mixed_relation_replay(const MeshRelationInput *input, const MeshRequest *power,
                                        const uint32_t *numerators, const uint32_t *denominators)
{
    MeshContext *ctx = NULL;
    MeshValue *matrix = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", input, sizeof *input, &matrix) == MESH_OK);
    const MeshValue *args[] = {matrix};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, output;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, power, &slot, 1, &output) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
    MeshValue *result = NULL;
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
    check_mixed_relation_endpoints(ctx, result, numerators, denominators);
    mesh_value_release(result);

    uint32_t replacement[] = {2, 4, 6, 3, 6, 12, 12, 12, 3};
    MeshNumberInput entries[MIXED_RELATION_CELLS];
    memcpy(entries, input->entries, sizeof entries);
    for (size_t i = 0; i < MIXED_RELATION_CELLS; ++i)
        entries[i].denominator.limbs = &replacement[i];
    MeshRelationInput changed = *input;
    changed.entries = entries;
    MeshValue *other = NULL;
    assert(mesh_value_import(ctx, "relation.chain@1", &changed, sizeof changed, &other) == MESH_OK);
    args[0] = other;
    result = NULL;
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
    check_mixed_relation_endpoints(ctx, result, numerators, replacement);
    mesh_value_release(result);
    mesh_value_release(other);

    replacement[2] = 7;
    assert(mesh_value_import(ctx, "relation.chain@1", &changed, sizeof changed, &other) == MESH_OK);
    args[0] = other;
    result = matrix;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_STALE_PLAN && result == matrix);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    mesh_value_release(other);
    mesh_value_release(matrix);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_mixed_relation_power(void)
{
    const uint64_t ids[] = {41, 7, 19};
    const uint32_t numerator[] = {1, 3, 1, 2, 2, 1, 3, 1, 2};
    const uint32_t denominator[] = {2, 4, 5, 3, 5, 10, 10, 12, 3};
    MeshNumberInput entries[MIXED_RELATION_CELLS] = {0};
    for (size_t i = 0; i < MIXED_RELATION_CELLS; ++i) {
        entries[i].numerator = (MeshIntegerInput){1, 1, &numerator[i]};
        entries[i].denominator = (MeshIntegerInput){1, 1, &denominator[i]};
    }
    const MeshRelationInput input = {MESH_DOMAIN_Q, MIXED_RELATION_STATES, MIXED_RELATION_STATES, ids, ids, entries};
    const MeshAttr attr = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = MIXED_RELATION_HOPS};
    const MeshRequest power = {"relation.power", &attr, 1};
    size_t width = 0;
    for (size_t trial = 0; trial < 4; ++trial) {
        const bool refuse = trial == 2;
        MeshConfig config = mesh_config_default();
        if (trial >= 2)
            config.budget.max_coefficient_bits = width - refuse;
        MeshContext *ctx = NULL;
        MeshValue *matrix = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &matrix) == MESH_OK);
        MeshValue *result = matrix;
        const MeshValue *args[] = {matrix};
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = trial % 2 ? mesh_call(ctx, &power, args, 1, NULL, &result) :
            mesh_call_specialist(ctx, "S14.relation.power.v1", &power, args, 1, NULL, &result);
        const MeshAccounting after = mesh_context_usage(ctx);
        if (refuse) {
            assert(status == MESH_BUDGET && result == matrix);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        } else {
            if (status != MESH_OK)
                fprintf(stderr, "Mixed rational relation power: %s\n", mesh_status_string(status));
            assert(status == MESH_OK && result != matrix);
            MeshValueInfo info;
            assert(mesh_value_describe(result, &info) == MESH_OK);
            if (!trial) {
                width = info.coefficient_bits_upper;
                printf("Six-hop mixed rational relation power: %zu work units, %zu coefficient bits.\n",
                       after.charged_work - before.charged_work, width);
            }
            assert(info.coefficient_bits_upper == width);
            check_mixed_relation_endpoints(ctx, result, numerator, denominator);
            mesh_value_release(result);
        }
        mesh_value_release(matrix);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    check_mixed_relation_replay(&input, &power, numerator, denominator);
}

static void check_wide_relation_denominator(void)
{
    const uint64_t ids[] = {5, 2};
    const uint32_t one = 1, two = 2, three = 3, five = 5, wide[] = {13, 0, 1};
    const MeshNumberInput entries[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 3, wide}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &two}, .denominator = {1, 1, &three}},
        {.numerator = {1, 1, &three}, .denominator = {1, 1, &five}},
    };
    /* Independently summed the four paths per cell using Python Fraction. */
    const char *expected[] = {
        "18831305206160042334723228868582184141009292672503377829992/"
        "94156526030800211656602025996863997507896965695106061467835",
        "8847341539944400062932790528712095306356/25521177519070384795724246501116241523075",
        "35389366159777600251731162114848381225424/76563532557211154387172739503348724569225",
        "4261197881026906426424/6917529027641081860875",
    };
    const MeshRelationInput input = {MESH_DOMAIN_Q, 2, 2, ids, ids, entries};
    const MeshAttr attr = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = 3};
    const MeshRequest power = {"relation.power", &attr, 1};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000;
    MeshContext *ctx = NULL;
    MeshValue *matrix = NULL, *result = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &matrix) == MESH_OK);
    const MeshValue *args[] = {matrix};
    assert(mesh_call(ctx, &power, args, 1, NULL, &result) == MESH_OK);
    for (size_t cell = 0; cell < 4; ++cell) {
        MeshValue *value = relation_cell(ctx, result, cell / 2, cell % 2);
        assert_result(ctx, value, expected[cell]);
        mesh_value_release(value);
    }
    mesh_value_release(result);
    mesh_value_release(matrix);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_minplus_power_width(void)
{
    enum { states = 8, hops = 4, paths = 1 << hops };
    const uint32_t three = 3, five = 5;
    uint64_t labels[states];
    uint32_t magnitudes[states];
    MeshNumberInput entries[states * states] = {0};
    for (size_t i = 0; i < states * states; ++i)
        entries[i].positive_infinity = true;
    for (size_t row = 0; row < states; ++row) {
        labels[row] = 91 - row;
        magnitudes[row] = (uint32_t)(row % 5 + 1);
        entries[row * states + (row + 1) % states] = (MeshNumberInput){.numerator = {-1, 1, &magnitudes[row]},
                                                                       .denominator = {1, 1, &three}};
        entries[row * states + (row + 2) % states] = (MeshNumberInput){.numerator = {1, 1, &magnitudes[row]},
                                                                       .denominator = {1, 1, &five}};
    }
    const MeshRelationInput input = {MESH_DOMAIN_MINPLUS, states, states, labels, labels, entries};
    const MeshAttr exponent = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = hops};
    const MeshRequest power = {"relation.power", &exponent, 1};
    int64_t expected[states];
    for (size_t i = 0; i < states; ++i)
        expected[i] = INT64_MAX;
    for (unsigned route = 0; route < paths; ++route) {
        size_t point = 0;
        int64_t cost = 0;
        for (size_t hop = 0; hop < hops; ++hop) {
            const bool longer = (route >> hop) & 1u;
            cost += (int64_t)(point % 5 + 1) * (longer ? 3 : -5);
            point = (point + 1 + longer) % states;
        }
        if (cost < expected[point])
            expected[point] = cost;
    }
    for (size_t cap = 16; cap <= 17; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = cap;
        MeshContext *ctx = NULL;
        MeshValue *matrix = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &matrix) == MESH_OK);
        const MeshValue *args[] = {matrix};
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *powered = matrix;
        const MeshApiStatus status = mesh_call_specialist(ctx, "S14.relation.power.v1", &power, args, 1, NULL, &powered);
        if (cap == 16) {
            assert(status == MESH_BUDGET && powered == matrix);
            assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        } else {
            assert(status == MESH_OK);
            for (size_t col = 0; col < states; ++col) {
                MeshValue *value = relation_cell(ctx, powered, 0, col);
                char text[32] = "+inf";
                if (expected[col] != INT64_MAX) {
                    int64_t numerator = expected[col], denominator = 15;
                    if (numerator % 3 == 0) {
                        numerator /= 3;
                        denominator /= 3;
                    }
                    if (numerator % 5 == 0) {
                        numerator /= 5;
                        denominator /= 5;
                    }
                    if (denominator == 1)
                        snprintf(text, sizeof text, "%" PRId64, numerator);
                    else
                        snprintf(text, sizeof text, "%" PRId64 "/%" PRId64, numerator, denominator);
                }
                assert_result(ctx, value, text);
                mesh_value_release(value);
            }
            mesh_value_release(powered);
        }
        mesh_value_release(matrix);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_infinity_sentinel_import(void)
{
    const uint32_t unused[] = {7, 0, 1};
    const uint64_t label = 21;
    const MeshNumberInput infinity = {.numerator = {1, 3, unused}, .denominator = {1, 3, unused}, .positive_infinity = true};
    const MeshRelationInput input = {MESH_DOMAIN_MINPLUS, 1, 1, &label, &label, &infinity};
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 1;
    MeshContext *ctx = NULL;
    MeshValue *scalar = NULL, *matrix = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "scalar.minplus@1", &infinity, sizeof infinity, &scalar) == MESH_OK);
    assert_result(ctx, scalar, "+inf");
    const MeshApiStatus status = mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &matrix);
    if (status != MESH_OK)
        fprintf(stderr, "min-plus relation infinity import: %s\n", mesh_status_string(status));
    assert(status == MESH_OK);
    MeshValue *cell = relation_cell(ctx, matrix, 0, 0);
    assert_result(ctx, cell, "+inf");
    mesh_value_release(cell);
    mesh_value_release(matrix);
    mesh_value_release(scalar);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshApiStatus relation_live_trial(const MeshRelationInput *model, const char *pin, const MeshRequest *request,
                                         size_t operands, size_t cap)
{
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = cap;
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(&config, &ctx);
    if (status != MESH_OK)
        return status;
    MeshValue *matrix = NULL;
    status = mesh_value_import(ctx, "relation.chain@1", model, sizeof *model, &matrix);
    if (status == MESH_OK) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshValue *args[] = {matrix, matrix};
        MeshValue *out = matrix;
        status = mesh_call_specialist(ctx, pin, request, args, operands, NULL, &out);
        if (status == MESH_OK)
            mesh_value_release(out);
        else
            assert(out == matrix);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    }
    mesh_value_release(matrix);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void check_relation_live_caps(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_MINPLUS};
    const uint64_t labels[] = {13, 5};
    const uint32_t one = 1, zero = 0, three = 3, wide[] = {7, 1};
    const MeshAttr exponent = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = 2};
    const MeshAttr at[] = {{"row", MESH_ATTR_U64, {.u64 = 0}}, {"col", MESH_ATTR_U64, {.u64 = 1}}};
    const struct { const char *pin; MeshRequest request; size_t operands; } cases[] = {
        {"S14.relation.compose.v1", {"relation.compose", NULL, 0}, 2},
        {"S14.relation.power.v1", {"relation.power", &exponent, 1}, 1},
        {"S14.relation.endpoint.v1", {"relation.endpoint", at, 2}, 1},
        {"S14.relation.endpoint.v1", {"relation.endpoint", NULL, 0}, 1},
    };
    for (size_t d = 0; d < sizeof domains / sizeof domains[0]; ++d) {
        const MeshDomain domain = domains[d];
        const MeshNumberInput unit = {.numerator = {1, 1, &one}};
        MeshNumberInput entries[] = {unit, unit, unit, unit};
        if (domain != MESH_DOMAIN_BOOL)
            entries[0].numerator = (MeshIntegerInput){domain == MESH_DOMAIN_MINPLUS ? -1 : 1, 2, wide};
        if (domain == MESH_DOMAIN_MINPLUS || domain == MESH_DOMAIN_Q)
            entries[0].denominator = (MeshIntegerInput){1, 1, &three};
        if (domain == MESH_DOMAIN_MINPLUS)
            entries[3] = (MeshNumberInput){.positive_infinity = true};
        const MeshRelationInput model = {domain, 2, 2, labels, labels, entries};
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            const char *pin = cases[i].pin;
            const MeshRequest *request = &cases[i].request;
            const size_t operands = cases[i].operands;
            size_t refused = 0, admitted = mesh_config_default().budget.live_bytes;
            assert(relation_live_trial(&model, pin, request, operands, admitted) == MESH_OK);
            while (admitted - refused > 1) {
                const size_t cap = refused + (admitted - refused) / 2;
                const MeshApiStatus status = relation_live_trial(&model, pin, request, operands, cap);
                if (status == MESH_OK)
                    admitted = cap;
                else {
                    assert(status == MESH_BUDGET);
                    refused = cap;
                }
            }
            assert(refused && relation_live_trial(&model, pin, request, operands, refused) == MESH_BUDGET);
            assert(relation_live_trial(&model, pin, request, operands, admitted) == MESH_OK);
        }
        if (domain == MESH_DOMAIN_Q) {
            MeshContext *ctx = NULL;
            MeshValue *matrix = NULL;
            assert(mesh_context_create(NULL, &ctx) == MESH_OK);
            assert(mesh_value_import(ctx, "relation.chain@1", &model, sizeof model, &matrix) == MESH_OK);
            entries[3].denominator = (MeshIntegerInput){1, 1, &zero};
            const MeshAccounting before = mesh_context_usage(ctx);
            MeshValue *unchanged = matrix;
            assert(mesh_value_import(ctx, "relation.chain@1", &model, sizeof model, &unchanged) == MESH_INVALID);
            assert(unchanged == matrix && mesh_context_usage(ctx).live_bytes == before.live_bytes);
            mesh_value_release(matrix);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

int main(void)
{
    test_interval_cp_f03();
    check_cp_f05_bounds();
    check_default_relation_power();
    check_mixed_relation_power();
    check_wide_relation_denominator();
    check_minplus_power_width();
    check_infinity_sentinel_import();
    check_relation_live_caps();
    check_relation_oracles(MESH_DOMAIN_BOOL);
    check_relation_oracles(MESH_DOMAIN_NAT);
    check_relation_oracles(MESH_DOMAIN_Q);
    check_relation_oracles(MESH_DOMAIN_MINPLUS);
    check_rectangular_relation_chain(MESH_DOMAIN_BOOL);
    check_rectangular_relation_chain(MESH_DOMAIN_NAT);
    check_rectangular_relation_chain(MESH_DOMAIN_Q);
    check_rectangular_relation_chain(MESH_DOMAIN_MINPLUS);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 4;
    MeshConfig direct = config;
    direct.budget.max_conversion_depth = 0;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&direct, &ctx) == MESH_OK);
    const uint64_t axes[] = {0, 1}, arities[] = {2, 2}, first_axis[] = {0};
    const int64_t factors[] = {1, 2, 3, 4, 2, 0, 1, 1};
    const MeshCpI64Input input = {axes, arities, 2, 2, factors, 8};
    MeshValue *f = NULL;
    assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &f) == MESH_OK);
    test_fusion(ctx, f, "function.multiply", NULL, 0, "function.sum", "fusion=F01", "161", true, false, true);
    const MeshAttr condition[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {first_axis, 1}},
        {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {first_axis, 1}},
    };
    test_fusion(ctx, f, "function.condition", condition, 2, "function.sum", "fusion=F03", "11", false,
                false, false);
    test_fusion_retry(&input, condition);
    const MeshAttr empty_condition[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST},
        {.key = "indices", .kind = MESH_ATTR_U64_LIST},
    };
    test_fusion(ctx, f, "function.condition", empty_condition, 2, "function.sum", "fusion=F03", "25", false,
                false, true);
    test_fusion(ctx, f, "distribution.normalize", NULL, 0, "distribution.expectation", "fusion=F05",
                "161/25", false, true, true);
    test_shared_f05("function.cp@1", "S15");
    test_shared_f05("function.tt@1", "S18");
    test_shared_f05("factor.graph@1", "S33");
    test_interval_f05("function.cp@1", "S15");
    test_interval_f05("function.tt@1", "S18");
    test_interval_f05("factor.graph@1", "S33");
    test_mixed_fusions(ctx, f, condition);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    test_routed_conversion(ctx);
    test_control_fusion(ctx);
    for (size_t n = 0; n <= 8; ++n)
        for (size_t k = 0; k <= 3 && k <= n; ++k)
            test_control_pullback(n, k, false);
    test_control_pullback(8, 3, true);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("g2 planner: ok");
}
