#include <mesh/mesh.h>
#include <mesh/formats/legacy.h>
#include <mesh/formats/process.h>
#include <mesh/formats/separated.h>
#include <assert.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../harness/plan_work.h"

static MeshInterval vector_interval(MeshContext *ctx, const MeshValue *vector, uint64_t i)
{
    const MeshAttr at = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
    const MeshRequest request = {"vector.entry", &at, 1};
    const MeshValue *in[] = {vector};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *value = NULL;
    assert(mesh_call(ctx, &request, in, 1, &policy, &value) == MESH_OK);
    MeshInterval observed;
    assert(mesh_value_get_interval(ctx, value, &observed) == MESH_OK);
    mesh_value_release(value);
    return observed;
}

static void check_moments_tuple(MeshContext *ctx, const MeshValue *tuple)
{
    size_t size;
    assert(mesh_tuple_size(tuple, &size) == MESH_OK && size == 2);
    MeshValue *mean = NULL, *covariance = NULL;
    assert(mesh_tuple_get(ctx, tuple, 0, &mean) == MESH_OK);
    assert(mesh_tuple_get(ctx, tuple, 1, &covariance) == MESH_OK);
    const MeshInterval means[] = {{3, 4}, {5, 6}};
    /* With two equally weighted observations each covariance is the
     * product of their coordinate differences divided by four. */
    const MeshInterval covariances[] = {{2.25, 6.25}, {3.75, 8.75}, {3.75, 8.75}, {6.25, 12.25}};
    for (size_t i = 0; i < sizeof means / sizeof *means; ++i) {
        const MeshInterval actual = vector_interval(ctx, mean, i);
        assert(actual.lower <= means[i].lower && actual.upper >= means[i].upper);
        assert(actual.upper - actual.lower < 2.0);
    }
    for (size_t i = 0; i < sizeof covariances / sizeof *covariances; ++i) {
        const MeshInterval actual = vector_interval(ctx, covariance, i);
        assert(actual.lower <= covariances[i].lower && actual.upper >= covariances[i].upper);
        assert(actual.upper - actual.lower > 2.0 && actual.upper - actual.lower < 64.0);
    }
    mesh_value_release(covariance);
    mesh_value_release(mean);
}

static void check_compact_enclosure_tolerance(void)
{
    const uint64_t axis = 9, extent = 2, at = 0;
    const MeshNumberInput cells[] = {{.interval = {1, 2}}, {.interval = {0, 0}}};
    const MeshCpInput fixture = {MESH_DOMAIN_INTERVAL, &axis, &extent, 1, 1, cells, 2};
    const MeshRequest add = {.operation_id = "function.add"};
    const MeshAttr index = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&at, 1}};
    const MeshRequest evaluate = {"function.evaluate", &index, 1};
    MeshContext *ctx = NULL;
    MeshValue *source = NULL, *exact = NULL;
    const int64_t marker = 73;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", &fixture, sizeof fixture, &source) == MESH_OK);
    assert(mesh_value_import(ctx, "scalar.i64@1", &marker, sizeof marker, &exact) == MESH_OK);
    const MeshValue *args[] = {source, source};
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    MeshPolicy tight = enclosed;
    tight.use_abs_tolerance = true;
    tight.abs_tolerance = 0;
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        MeshValue *out = exact;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, "S15.cp.add.v1", &add, args, 2, &tight, &out)
                                            : mesh_call(ctx, &add, args, 2, &tight, &out);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(status == MESH_GUARANTEE && out == exact && mesh_context_diagnostic(ctx).code == status);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
               after.charged_work > before.charged_work);
    }
    MeshValue *sum = NULL;
    assert(mesh_call_specialist(ctx, "S15.cp.add.v1", &add, args, 2, &enclosed, &sum) == MESH_OK);
    const MeshValue *sum_args[] = {sum};
    MeshValue *unchanged = exact;
    assert(mesh_call_specialist(ctx, "S15.cp.evaluate.v1", &evaluate, sum_args, 1, &tight, &unchanged) == MESH_GUARANTEE);
    assert(unchanged == exact && mesh_context_diagnostic(ctx).code == MESH_GUARANTEE);

    MeshGraph *graph = NULL;
    MeshNodeId input, exact_slot, compact, point;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input) == MESH_OK);
    assert(mesh_graph_input(graph, 1, &exact_slot) == MESH_OK);
    const MeshNodeId operands[] = {input, input};
    assert(mesh_graph_add(graph, &add, operands, 2, &compact) == MESH_OK);
    assert(mesh_graph_add(graph, &evaluate, &compact, 1, &point) == MESH_OK);
    const MeshValue *in[] = {source, exact};
    const MeshNodeId roots[] = {exact_slot, point, compact};
    MeshPolicy broad = tight;
    broad.abs_tolerance = 3;
    MeshPlan *plan = NULL;
    assert(mesh_graph_set_outputs(graph, roots, 3) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, in, 2, &broad, &plan) == MESH_OK);
    MeshValue *old[] = {source, exact, sum};
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_plan_run(ctx, plan, in, 2, old, 3) == MESH_GUARANTEE);
    assert(mesh_context_diagnostic(ctx).node == compact && old[0] == source && old[1] == exact && old[2] == sum);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
           after.charged_work > before.charged_work);
    mesh_plan_release(plan);

    /* Publishing only the exact marker and scalar leaves the uncertain
     * addition internal. At point zero [1,2]+[1,2] has extrema 2 and 4. */
    assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, in, 2, &broad, &plan) == MESH_OK);
    MeshValue *result[2] = {0};
    assert(mesh_plan_run(ctx, plan, in, 2, result, 2) == MESH_OK && result[0] == exact);
    MeshInterval bounds;
    assert(mesh_value_get_interval(ctx, result[1], &bounds) == MESH_OK);
    assert(bounds.lower <= 2 && bounds.upper >= 4 && bounds.upper - bounds.lower <= 3);
    mesh_value_release(result[1]);
    mesh_value_release(result[0]);
    mesh_plan_release(plan);
    assert(mesh_plan_compile(ctx, graph, in, 2, &tight, &plan) == MESH_OK);
    assert(mesh_plan_run(ctx, plan, in, 2, old, 2) == MESH_GUARANTEE);
    assert(mesh_context_diagnostic(ctx).node == point && old[0] == source && old[1] == exact && old[2] == sum);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(sum);
    mesh_value_release(exact);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_tuple_tolerance(void)
{
    const MeshNumberInput rows[] = {
        {.interval = {1, 2}}, {.interval = {2, 3}}, {.interval = {5, 6}}, {.interval = {8, 9}},
    };
    const MeshNumberInput weights[] = {{.interval = {1, 1}}, {.interval = {1, 1}}};
    const uint64_t repeats[] = {1, 1};
    const MeshNumericStatsInput input = {MESH_DOMAIN_INTERVAL, 2, 2, rows, weights, repeats};
    MeshContext *ctx = NULL;
    MeshValue *source = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "stats.weighted_summary@1/numeric-input", &input, sizeof input, &source) == MESH_OK);
    const MeshValue *in[] = {source};
    const MeshRequest moments = {.operation_id = "distribution.moments12"};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.use_abs_tolerance = true;
    MeshValue *tuples[2] = {NULL, NULL};
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        policy.abs_tolerance = 2;
        MeshValue *unchanged = source;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus tight = pinned ? mesh_call_specialist(ctx, "S39", &moments, in, 1, &policy, &unchanged)
                                           : mesh_call(ctx, &moments, in, 1, &policy, &unchanged);
        assert(tight == MESH_GUARANTEE && unchanged == source);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        assert(after.charged_work > before.charged_work);
        policy.abs_tolerance = 64;
        const MeshApiStatus broad = pinned ? mesh_call_specialist(ctx, "S39", &moments, in, 1, &policy, &tuples[pinned])
                                           : mesh_call(ctx, &moments, in, 1, &policy, &tuples[pinned]);
        assert(broad == MESH_OK);
        check_moments_tuple(ctx, tuples[pinned]);
    }
    MeshPolicy relative = policy;
    relative.use_abs_tolerance = false;
    relative.use_rel_tolerance = true;
    relative.rel_tolerance = 1;
    MeshValue *unchanged = source;
    assert(mesh_call(ctx, &moments, in, 1, &relative, &unchanged) == MESH_GUARANTEE && unchanged == source);

    MeshValue *exact = NULL;
    const int64_t marker = 17;
    assert(mesh_value_import(ctx, "scalar.i64@1", &marker, sizeof marker, &exact) == MESH_OK);
    const MeshValue *graph_inputs[] = {source, exact};
    MeshGraph *graph = NULL;
    MeshNodeId model, roots[2];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &model) == MESH_OK);
    assert(mesh_graph_input(graph, 1, &roots[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &moments, &model, 1, &roots[1]) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
    size_t work_upper[2];
    for (size_t checked = 0; checked < 2; ++checked) {
        MeshPlan *plan = NULL;
        policy.use_abs_tolerance = checked != 0;
        policy.abs_tolerance = 2;
        assert(mesh_plan_compile(ctx, graph, graph_inputs, 2, &policy, &plan) == MESH_OK);
        MeshBlob explain = {0};
        assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
        const char *work = strstr(explain.data, "work_upper=");
        assert(mesh_test_read_work_upper(work, &work_upper[checked]));
        mesh_blob_release(ctx, &explain);
        MeshValue *results[] = {tuples[0], source};
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = mesh_plan_run(ctx, plan, graph_inputs, 2, results, 2);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.charged_work > before.charged_work && after.charged_work - before.charged_work <= work_upper[checked]);
        if (checked) {
            assert(status == MESH_GUARANTEE && mesh_context_diagnostic(ctx).node == roots[1]);
            assert(results[0] == tuples[0] && results[1] == source);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        } else {
            assert(status == MESH_OK && results[0] == exact);
            check_moments_tuple(ctx, results[1]);
            mesh_value_release(results[1]);
            mesh_value_release(results[0]);
        }
        mesh_plan_release(plan);
    }
    assert(work_upper[1] > work_upper[0]);
    mesh_graph_release(graph);
    mesh_value_release(exact);

    /* A graph can publish an input tuple. The tolerance bound constrains
     * that scan while ordinary passthrough keeps its existing signature. */
    const MeshNumberInput extra_rows[] = {
        {.interval = {1, 2}}, {.interval = {2, 3}}, {.interval = {3, 4}},
        {.interval = {5, 6}}, {.interval = {8, 9}}, {.interval = {9, 10}},
    };
    const MeshNumericStatsInput extra_input = {MESH_DOMAIN_INTERVAL, 3, 2, extra_rows, weights, repeats};
    MeshValue *extra_source = NULL, *larger = NULL;
    assert(mesh_value_import(ctx, "stats.weighted_summary@1/numeric-input", &extra_input, sizeof extra_input,
                            &extra_source) == MESH_OK);
    const MeshValue *extra_in[] = {extra_source};
    policy.use_abs_tolerance = false;
    assert(mesh_call(ctx, &moments, extra_in, 1, &policy, &larger) == MESH_OK);
    mesh_value_release(extra_source);
    graph = NULL;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &roots[0]) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, roots, 1) == MESH_OK);
    const MeshValue *first[] = {tuples[0]}, *replacement[] = {tuples[1]};
    const MeshValue *more_entries[] = {larger};
    for (size_t mode = 0; mode < 3; ++mode) {
        policy.use_abs_tolerance = mode != 0;
        policy.abs_tolerance = mode == 2 ? 2 : 64;
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, first, 1, &policy, &plan) == MESH_OK);
        MeshValue *out = source;
        const MeshApiStatus status = mesh_plan_run(ctx, plan, replacement, 1, &out, 1);
        if (mode == 2) assert(status == MESH_GUARANTEE && out == source);
        else {
            assert(status == MESH_OK && out == tuples[1]);
            mesh_value_release(out);
        }
        out = source;
        const MeshApiStatus bigger = mesh_plan_run(ctx, plan, more_entries, 1, &out, 1);
        if (mode == 0) {
            assert(bigger == MESH_OK && out == larger);
            mesh_value_release(out);
        } else assert(bigger == MESH_STALE_PLAN && out == source);
        mesh_plan_release(plan);
    }
    mesh_graph_release(graph);
    mesh_value_release(larger);
    mesh_value_release(tuples[1]);
    mesh_value_release(tuples[0]);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void test_partial_request_cleanup(void)
{
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshNodeId slot, result = UINT32_MAX;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);

    /* Fail after both a string and a list have been copied. No node or
     * allocation should survive, and caller-owned storage must stay intact. */
    const uint64_t axes[] = {1, 2};
    MeshAttr attrs[] = {
        {.key = "name", .kind = MESH_ATTR_STRING, .as.string = "sample"},
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axes, 2}},
        {.key = "axes", .kind = MESH_ATTR_U64},
    };
    const MeshRequest request = {"test.copy", attrs, 3};
    const size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_graph_add(graph, &request, &slot, 1, &result) == MESH_INVALID);
    assert(result == UINT32_MAX && mesh_context_usage(ctx).live_bytes == live);

    attrs[2].key = "index";
    attrs[1].as.u64_list.data = NULL;
    assert(mesh_graph_add(graph, &request, &slot, 1, &result) == MESH_INVALID);
    assert(result == UINT32_MAX && mesh_context_usage(ctx).live_bytes == live);

    attrs[1].as.u64_list.data = axes;
    assert(mesh_graph_add(graph, &request, &slot, 1, &result) == MESH_OK);
    assert(result == slot + 1);
    mesh_graph_release(graph);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

typedef struct {
    size_t calls, fail_at;
} PlannerAllocator;

static void *planner_alloc(void *user, size_t bytes)
{
    PlannerAllocator *allocator = user;
    return ++allocator->calls == allocator->fail_at ? NULL : malloc(bytes);
}

static void *planner_realloc(void *user, void *storage, size_t bytes)
{
    PlannerAllocator *allocator = user;
    return ++allocator->calls == allocator->fail_at ? NULL : realloc(storage, bytes);
}

static void planner_free(void *user, void *storage)
{
    (void)user;
    free(storage);
}

static void test_plan_allocation_failures(MeshWorkPolicy policy)
{
    const bool v2 = policy != 0;
    PlannerAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, planner_alloc, planner_realloc, planner_free};
    const MeshContextConfigV2 config_v2 = {MESH_CONTEXT_CONFIG_V2_VERSION, config, MESH_WORK_MODEL_V2,
                                          policy, config.budget.work_units};
    MeshContext *ctx = NULL;
    assert((v2 ? mesh_context_create_v2(&config_v2, &ctx) : mesh_context_create(&config, &ctx)) == MESH_OK);

    MeshValue *input = NULL;
    const MeshIntegerAffine data = {2, 1};
    const MeshRequest compose = {"map.compose", NULL, 0};
    MeshGraph *graph = NULL;
    MeshNodeId source, pair, root;
    assert(mesh_value_import(ctx, "legacy.integer_affine@1", &data, sizeof data, &input) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &source) == MESH_OK);
    const MeshNodeId duplicate_inputs[] = {source, source};
    assert(mesh_graph_add(graph, &compose, duplicate_inputs, 2, &pair) == MESH_OK);
    const MeshNodeId pair_inputs[] = {pair, pair};
    assert(mesh_graph_add(graph, &compose, pair_inputs, 2, &root) == MESH_OK);
    const MeshNodeId roots[] = {root, source, root};
    assert(mesh_graph_set_outputs(graph, roots, 3) == MESH_OK);

    /* Reject oversized and failed replacements before losing the live output list. */
    const size_t graph_bytes = mesh_context_usage(ctx).live_bytes;
    assert(mesh_graph_set_outputs(graph, &root, SIZE_MAX) == MESH_INVALID);
    allocator.fail_at = allocator.calls + 1;
    assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_NOMEM);
    allocator.fail_at = 0;
    assert(mesh_context_usage(ctx).live_bytes == graph_bytes);

    const MeshValue *inputs[] = {input};
    MeshPlan *plan = NULL;
    size_t start = allocator.calls;
    assert(mesh_plan_compile(ctx, graph, inputs, 1, NULL, &plan) == MESH_OK);
    const size_t compile_allocations = allocator.calls - start;
    const size_t compiled_bytes = mesh_context_usage(ctx).live_bytes;
    assert(compile_allocations && mesh_plan_output_count(plan) == 3);
    for (size_t failure = 1; failure <= compile_allocations; ++failure) {
        MeshPlan *unchanged = plan;
        allocator.fail_at = allocator.calls + failure;
        assert(mesh_plan_compile(ctx, graph, inputs, 1, NULL, &unchanged) == MESH_NOMEM);
        assert(unchanged == plan && mesh_context_usage(ctx).live_bytes == compiled_bytes);
    }
    allocator.fail_at = 0;
    mesh_graph_release(graph);

    const MeshAccounting resident = mesh_context_usage(ctx);
    MeshValue *outputs[3] = {NULL};
    start = allocator.calls;
    assert(mesh_plan_run(ctx, plan, inputs, 1, outputs, 3) == MESH_OK);
    const size_t run_allocations = allocator.calls - start;
    assert(run_allocations && outputs[0] == outputs[2] && outputs[1] == input);
    for (size_t i = 0; i < 3; ++i)
        mesh_value_release(outputs[i]);
    for (size_t failure = 1; failure <= run_allocations; ++failure) {
        MeshValue *unchanged[3] = {input, NULL, input};
        allocator.fail_at = allocator.calls + failure;
        assert(mesh_plan_run(ctx, plan, inputs, 1, unchanged, 3) == MESH_NOMEM);
        assert(unchanged[0] == input && !unchanged[1] && unchanged[2] == input);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == resident.live_bytes && after.emitted_bytes == resident.emitted_bytes);
        if (v2)
            assert(mesh_context_work_diagnostic_v2(ctx).reserved_work == 0);
    }
    allocator.fail_at = 0;
    mesh_plan_release(plan);
    mesh_value_release(input);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

/* The pin scan precedes argument validation. A null result pointer
 * isolates its charge, including the last byte at the length limit. */
static void check_pin_scan_budget(void)
{
    char pin[4098];
    const size_t lengths[] = {0, 1, 17, 4096, 4097};
    for (size_t i = 0; i < sizeof lengths / sizeof lengths[0]; ++i) {
        memset(pin, 'a', sizeof pin);
        pin[lengths[i]] = 0;
        const size_t inspected = lengths[i] > 4096 ? 4097 : lengths[i] + 1;
        for (size_t cap = inspected - 1; cap <= inspected + 1; ++cap) {
            MeshConfig cfg = mesh_config_default();
            cfg.budget.work_units = cap;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
            assert(mesh_call_specialist(ctx, pin, NULL, NULL, 0, NULL, NULL) ==
                   (cap < inspected ? MESH_BUDGET : MESH_INVALID));
            assert(mesh_context_usage(ctx).charged_work == (cap < inspected ? cap : inspected));
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

int main(void) {
    check_pin_scan_budget();
    test_partial_request_cleanup();
    test_plan_allocation_failures(0);
    test_plan_allocation_failures(MESH_WORK_GUARANTEED);
    test_plan_allocation_failures(MESH_WORK_INCREMENTAL);
    check_compact_enclosure_tolerance();
    check_tuple_tolerance();
    MeshContext *ctx = NULL; assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshIntegerAffine a = {2, 1}, b = {3, 4};
    MeshValue *av = NULL, *bv = NULL;
    assert(mesh_value_import(ctx,"legacy.integer_affine@1",&a,sizeof a,&av)==MESH_OK);
    assert(mesh_value_import(ctx,"legacy.integer_affine@1",&b,sizeof b,&bv)==MESH_OK);
    MeshRequest compose = {"map.compose", NULL, 0};
    const MeshValue *args[] = {av,bv};
    MeshValue *direct = NULL;
    assert(mesh_call_specialist(ctx,"S01",&compose,args,2,NULL,&direct)==MESH_OK);
    MeshGraph *g = NULL; MeshNodeId x,y,z,unused;
    assert(mesh_graph_create(ctx,&g)==MESH_OK);
    assert(mesh_graph_input(g,0,&x)==MESH_OK);
    assert(mesh_graph_input(g,1,&y)==MESH_OK);
    MeshNodeId ins[] = {x,y};
    assert(mesh_graph_add(g,&compose,ins,2,&z)==MESH_OK);
    MeshRequest bogus = {"no.such.operation",NULL,0};
    assert(mesh_graph_add(g,&bogus,ins,2,&unused)==MESH_OK);
    MeshNodeId roots[] = {z,x,z};
    assert(mesh_graph_set_outputs(g,roots,3)==MESH_OK);
    MeshPlan *p = NULL; assert(mesh_plan_compile(ctx,g,args,2,NULL,&p)==MESH_OK);
    mesh_graph_release(g);
    MeshBlob text = {0}; assert(mesh_plan_explain(ctx,p,&text)==MESH_OK);
    assert(strstr((const char *)text.data,"S01.affine.compose.v1") != NULL);
    size_t work_upper = 0;
    const char *work_text = strstr((const char *)text.data,"work_upper=");
    assert(mesh_test_read_work_upper(work_text, &work_upper));
    mesh_blob_release(ctx,&text);
    MeshValue *results[3] = {NULL,NULL,NULL};
    assert(mesh_plan_run(ctx,p,args,2,results,2)==MESH_BUFFER_SMALL);
    assert(mesh_context_diagnostic(ctx).code==MESH_BUFFER_SMALL);
    assert(results[0]==NULL && results[1]==NULL && results[2]==NULL);
    size_t work_before = mesh_context_usage(ctx).charged_work;
    assert(mesh_plan_run(ctx,p,args,2,results,3)==MESH_OK);
    assert(mesh_context_diagnostic(ctx).code==MESH_OK);
    assert(mesh_context_usage(ctx).charged_work - work_before <= work_upper);
    assert(results[0]==results[2] && results[1]==av);
    for(size_t i=0;i<3;i++)mesh_value_release(results[i]);
    /* A dynamic overflow must leave all caller output slots unchanged. */
    MeshIntegerAffine huge = {INT64_MAX, 1};
    MeshValue *hugev = NULL;
    assert(mesh_value_import(ctx,"legacy.integer_affine@1",&huge,sizeof huge,&hugev)==MESH_OK);
    const MeshValue *bad_args[] = {hugev,bv};
    MeshValue *sentinel[3] = {av, bv, direct};
    assert(mesh_plan_run(ctx,p,bad_args,2,sentinel,3)!=MESH_OK);
    assert(sentinel[0]==av && sentinel[1]==bv && sentinel[2]==direct);
    mesh_value_release(hugev);
    MeshValue *unchanged = av;
    assert(mesh_call_specialist(ctx,"S07",&compose,args,2,NULL,&unchanged)==MESH_NO_ROUTE);
    assert(unchanged==av);
    MeshContext *other = NULL;
    assert(mesh_context_create(NULL,&other)==MESH_OK);
    MeshValue *foreign = NULL;
    assert(mesh_value_import(other,"legacy.integer_affine@1",&a,sizeof a,&foreign)==MESH_OK);
    const MeshValue *foreign_args[] = {foreign,bv};
    assert(mesh_plan_run(ctx,p,foreign_args,2,sentinel,3)==MESH_STALE_PLAN);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(other)==MESH_OK);
    mesh_plan_release(p);
    /* Requests are copied into graphs and plans, including attribute names. */
    char key[] = "bits";
    MeshAttr bits = {.key=key, .kind=MESH_ATTR_U64, .as.u64=8};
    MeshRequest compare = {"map.compare", &bits, 1};
    assert(mesh_graph_create(ctx,&g)==MESH_OK);
    assert(mesh_graph_input(g,0,&x)==MESH_OK);
    assert(mesh_graph_input(g,1,&y)==MESH_OK);
    ins[0]=x; ins[1]=y;
    assert(mesh_graph_add(g,&compare,ins,2,&z)==MESH_OK);
    key[0]='X'; bits.as.u64=0;
    assert(mesh_graph_set_outputs(g,&z,1)==MESH_OK);
    assert(mesh_plan_compile(ctx,g,args,2,NULL,&p)==MESH_OK);
    mesh_graph_release(g);
    MeshValue *comparison = NULL;
    assert(mesh_plan_run(ctx,p,args,2,&comparison,1)==MESH_OK);
    mesh_value_release(comparison); mesh_plan_release(p);
    mesh_value_release(direct); mesh_value_release(av); mesh_value_release(bv);
    assert(mesh_context_destroy(ctx)==MESH_OK);

    MeshConfig config = mesh_config_default();
    config.budget.max_plan_candidates = 0;
    config.budget.max_plan_states = 0;
    assert(mesh_context_create(&config, &ctx)==MESH_OK);
    assert(mesh_value_import(ctx,"legacy.integer_affine@1",&a,sizeof a,&av)==MESH_OK);
    assert(mesh_value_import(ctx,"legacy.integer_affine@1",&b,sizeof b,&bv)==MESH_OK);
    const MeshValue *limited_args[] = {av, bv};
    MeshValue *limited = NULL;
    assert(mesh_call(ctx,&compose,limited_args,2,NULL,&limited)==MESH_NO_ROUTE);
    MeshDiagnostic diagnostic = mesh_context_diagnostic(ctx);
    assert(diagnostic.message && strcmp(diagnostic.message,"search_limit")==0);
    /* Pinned selection bypasses both automatic search caps. */
    assert(mesh_call_specialist(ctx,"S01",&compose,limited_args,2,NULL,&limited)==MESH_OK);
    assert(mesh_context_diagnostic(ctx).code==MESH_OK);
    mesh_value_release(limited);
    mesh_value_release(av); mesh_value_release(bv);
    assert(mesh_context_destroy(ctx)==MESH_OK);

    config = mesh_config_default();
    config.budget.max_plan_states = 0;
    assert(mesh_context_create(&config, &ctx)==MESH_OK);
    assert(mesh_value_import(ctx,"legacy.integer_affine@1",&a,sizeof a,&av)==MESH_OK);
    assert(mesh_value_import(ctx,"legacy.integer_affine@1",&b,sizeof b,&bv)==MESH_OK);
    const MeshValue *zero_args[] = {av,bv};
    assert(mesh_call(ctx,&compose,zero_args,2,NULL,&limited)==MESH_NO_ROUTE);
    assert(!strcmp(mesh_context_diagnostic(ctx).message, "search_limit"));
    assert(mesh_call_specialist(ctx,"S01",&compose,zero_args,2,NULL,&limited)==MESH_OK);
    mesh_value_release(limited); mesh_value_release(av); mesh_value_release(bv);
    assert(mesh_context_destroy(ctx)==MESH_OK);

    assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    MeshGroupedBernoulli group = {3,2,.25};
    MeshGroupedBernoulliInput model = {1,&group,1};
    assert(mesh_value_import(ctx,"legacy.fp_groups@1",&model,sizeof model,&av)==MESH_OK);
    assert(mesh_graph_create(ctx,&g)==MESH_OK);
    assert(mesh_graph_input(g,0,&x)==MESH_OK);
    MeshRequest moments = {"distribution.moments12",NULL,0};
    assert(mesh_graph_add(g,&moments,&x,1,&z)==MESH_OK);
    assert(mesh_graph_set_outputs(g,&z,1)==MESH_OK);
    MeshPolicy width = mesh_policy_default();
    width.precision=MESH_PRECISION_ENCLOSED;
    width.use_abs_tolerance=true; width.abs_tolerance=0;
    const MeshValue *model_args[] = {av};
    assert(mesh_plan_compile(ctx,g,model_args,1,&width,&p)==MESH_OK);
    mesh_graph_release(g);
    limited=av;
    assert(mesh_plan_run(ctx,p,model_args,1,&limited,1)==MESH_GUARANTEE);
    assert(limited==av && mesh_context_diagnostic(ctx).node==z);
    mesh_plan_release(p); mesh_value_release(av);
    assert(mesh_context_destroy(ctx)==MESH_OK);
    return 0;
}
