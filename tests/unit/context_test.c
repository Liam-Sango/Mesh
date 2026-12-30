#include "../harness/check.h"
#include <mesh/formats/vector.h>
#include <mesh/formats/tensor.h>
#include <mesh/formats/separated.h>
#include <assert.h>
#include <stdint.h>
#include <string.h>

#ifndef MESH_SHARED
#include "api/context.h"
#include "core/numeric.h"
#include "api/blob.h"
#include "registry/modules.h"
#include "registry/work_v2.h"
#include "specialists/discrete/discrete_module.h"
#endif

static void failed_creation(void)
{
    MeshContext *original = NULL;
    TEST_STATUS("valid context", mesh_context_create(NULL, &original), MESH_OK);
    MeshConfig config = mesh_config_default();
    assert(config.api_version == MESH_API_VERSION);
    config.api_version++;
    MeshContext *marker = original;
    TEST_STATUS("version mismatch", mesh_context_create(&config, &marker), MESH_INVALID);
    assert(marker == original);
    TEST_STATUS("original survives", mesh_context_destroy(original), MESH_OK);
}

/* A refused destruction must preserve the owner and its outstanding graph. */
static void live_graph(void)
{
    MeshContext *ctx = NULL;
    TEST_STATUS("create", mesh_context_create(NULL, &ctx), MESH_OK);
    const size_t baseline = mesh_context_usage(ctx).live_bytes;
    MeshGraph *graph = NULL;
    TEST_STATUS("graph", mesh_graph_create(ctx, &graph), MESH_OK);
    const size_t retained = mesh_context_usage(ctx).live_bytes;
    TEST_STATUS("outstanding graph", mesh_context_destroy(ctx), MESH_INVALID);
    const MeshDiagnostic diagnostic = mesh_context_diagnostic(ctx);
    assert(diagnostic.code == MESH_INVALID && diagnostic.node == UINT32_MAX);
    assert(mesh_context_usage(ctx).live_bytes == retained);
    MeshNodeId input;
    TEST_STATUS("reuse graph", mesh_graph_input(graph, 0, &input), MESH_OK);
    TEST_STATUS("publish input", mesh_graph_set_outputs(graph, &input, 1), MESH_OK);
    mesh_graph_release(graph);
    assert(mesh_context_usage(ctx).live_bytes == baseline);
    TEST_STATUS("released graph", mesh_context_destroy(ctx), MESH_OK);
}

static MeshContextConfigV2 work_config(size_t limit, MeshWorkPolicy policy)
{
    return (MeshContextConfigV2){
        .version = MESH_CONTEXT_CONFIG_V2_VERSION, .config = mesh_config_default(),
        .work_model = MESH_WORK_MODEL_V2, .work_policy = policy, .work_limit = limit,
    };
}

typedef struct {
    size_t calls, fail_call, live;
} AllocatorFault;

static void *fault_alloc(void *user, size_t bytes)
{
    AllocatorFault *fault = user;
    if (++fault->calls == fault->fail_call) {
        return NULL;
    }
    void *data = malloc(bytes);
    if (data != NULL) {
        ++fault->live;
    }
    return data;
}

static void *fault_realloc(void *user, void *data, size_t bytes)
{
    (void)user;
    return realloc(data, bytes);
}

static void fault_free(void *user, void *data)
{
    AllocatorFault *fault = user;
    if (data != NULL) {
        --fault->live;
        free(data);
    }
}

static size_t versioned_creation(void)
{
    MeshContext *original = NULL;
    TEST_STATUS("v1 context", mesh_context_create(NULL, &original), MESH_OK);
    assert(strcmp(mesh_context_usage(original).work_model, "mesh.work.v1") == 0);
    assert(mesh_context_work_diagnostic_v2(original).code == MESH_INVALID);

    MeshContext *marker = original;
    MeshContextConfigV2 config = work_config(SIZE_MAX, MESH_WORK_GUARANTEED);
    config.version++;
    TEST_STATUS("unknown config version", mesh_context_create_v2(&config, &marker), MESH_INVALID);
    config.version--;
    config.work_model = "mesh.work.v1";
    TEST_STATUS("unknown model", mesh_context_create_v2(&config, &marker), MESH_INVALID);
    config.work_model = MESH_WORK_MODEL_V2;
    config.work_policy = 0;
    TEST_STATUS("unknown policy", mesh_context_create_v2(&config, &marker), MESH_INVALID);
    assert(marker == original);

    MeshContext *ctx = NULL;
    config.work_policy = MESH_WORK_GUARANTEED;
    config.config.budget.work_units = 0;
    TEST_STATUS("explicit work limit", mesh_context_create_v2(&config, &ctx), MESH_OK);
    assert(strcmp(mesh_context_usage(ctx).work_model, MESH_WORK_MODEL_V2) == 0);
    const size_t initial_work = mesh_context_usage(ctx).charged_work;
    assert(initial_work > 0);
    const MeshWorkDiagnosticV2 diagnostic = mesh_context_work_diagnostic_v2(ctx);
    assert(diagnostic.version == MESH_WORK_DIAGNOSTIC_V2_VERSION);
    assert(diagnostic.code == MESH_OK && diagnostic.policy == MESH_WORK_GUARANTEED);
    assert(diagnostic.charged_delta == initial_work && diagnostic.direct_work == initial_work);
    assert(diagnostic.available_work == SIZE_MAX - initial_work && !diagnostic.reserved_work);
    TEST_STATUS("destroy context", mesh_context_destroy(ctx), MESH_OK);

    config.work_limit = 0;
    TEST_STATUS("zero creation work", mesh_context_create_v2(&config, &marker), MESH_BUDGET);
    config.work_limit = initial_work - 1;
    TEST_STATUS("one less creation work", mesh_context_create_v2(&config, &marker), MESH_BUDGET);
    assert(marker == original);

    AllocatorFault fault = {0};
    config.config.allocator = (MeshAllocator){ &fault, fault_alloc, fault_realloc, fault_free };
    config.work_limit = initial_work;
    config.work_policy = MESH_WORK_INCREMENTAL;
    for (size_t fail_call = 1; fail_call <= 2; ++fail_call) {
        fault = (AllocatorFault){ .fail_call = fail_call };
        TEST_STATUS("provisional allocation faults", mesh_context_create_v2(&config, &marker),
                    MESH_NOMEM);
        assert(marker == original && fault.live == 0 && fault.calls == fail_call);
    }
    fault = (AllocatorFault){0};
    TEST_STATUS("exact creation work", mesh_context_create_v2(&config, &ctx), MESH_OK);
    assert(mesh_context_usage(ctx).charged_work == initial_work && fault.live == 2);
    assert(mesh_context_work_diagnostic_v2(ctx).available_work == 0);
    TEST_STATUS("free at zero work", mesh_context_destroy(ctx), MESH_OK);
    assert(fault.live == 0);
    TEST_STATUS("original survives", mesh_context_destroy(original), MESH_OK);
    return initial_work;
}

static size_t encoded_moments(MeshWorkPolicy work_policy)
{
    MeshContextConfigV2 config = work_config(100000, work_policy);
    MeshContext *ctx = NULL;
    TEST_STATUS("create encoded route context", mesh_context_create_v2(&config, &ctx), MESH_OK);
    MeshGroupedBernoulli group = { .count = 2, .weight = 2, .probability = 0.5 };
    MeshGroupedBernoulliInput model = { .bias = 1, .groups = &group, .group_count = 1 };
    MeshValue *input = NULL, *result = NULL, *mean = NULL, *variance = NULL;
    TEST_STATUS("encode Bernoulli model", mesh_value_import(ctx, "legacy.fp_groups@1",
                                                           &model, sizeof model, &input), MESH_OK);
    const MeshValue *arguments[] = { input };
    MeshRequest request = { .operation_id = "distribution.moments12" };
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    const size_t before_call = mesh_context_usage(ctx).charged_work;
    TEST_STATUS("run encoded moments", mesh_call_specialist(ctx, "S02.moments.v1", &request,
                                                            arguments, 1, &policy, &result), MESH_OK);
    const MeshWorkDiagnosticV2 work = mesh_context_work_diagnostic_v2(ctx);
    const size_t used = mesh_context_usage(ctx).charged_work - before_call;
    assert(work.reserved_work == 0 && !work.broken_proof);
    assert(work.charged_delta == used && used != 0);
    TEST_STATUS("get mean", mesh_tuple_get(ctx, result, 0, &mean), MESH_OK);
    TEST_STATUS("get variance", mesh_tuple_get(ctx, result, 1, &variance), MESH_OK);
    MeshInterval enclosure;
    TEST_STATUS("mean enclosure", mesh_value_get_interval(ctx, mean, &enclosure), MESH_OK);
    assert(enclosure.lower <= 3.0 && enclosure.upper >= 3.0);
    TEST_STATUS("variance enclosure", mesh_value_get_interval(ctx, variance, &enclosure), MESH_OK);
    assert(enclosure.lower <= 2.0 && enclosure.upper >= 2.0);
#ifndef MESH_SHARED
    /* Leave one unit too little for publication after the child is retained. */
    MeshValue *marker = variance;
    const size_t before = mesh_context_usage(ctx).charged_work;
    TEST_STATUS("calibrate tuple access", mesh_tuple_get(ctx, result, 0, &marker), MESH_OK);
    mesh_value_release(marker);
    marker = variance;
    const size_t delta = mesh_context_usage(ctx).charged_work - before;
    TEST_STATUS("limit tuple access", mesh_api_charge(ctx, mesh_api_work_available(ctx) - delta + 1), MESH_OK);
    TEST_STATUS("refuse tuple publication", mesh_tuple_get(ctx, result, 0, &marker), MESH_BUDGET);
    assert(marker == variance);
    assert(mesh_context_work_diagnostic_v2(ctx).requested == mesh_api_byte_work(sizeof marker));
#endif
    mesh_value_release(variance);
    mesh_value_release(mean);
    mesh_value_release(result);
    mesh_value_release(input);
    TEST_STATUS("destroy encoded route context", mesh_context_destroy(ctx), MESH_OK);
    return used;
}

enum { TRANSFER_CASES = 7 };

static void tensor_transfer_work(MeshWorkPolicy policy, size_t used[TRANSFER_CASES])
{
    MeshContextConfigV2 config = work_config(SIZE_MAX, policy);
    MeshContext *ctx = NULL;
    TEST_STATUS("create tensor transfer context", mesh_context_create_v2(&config, &ctx), MESH_OK);
    const uint64_t ids[] = {11}, dimensions[] = {2}, ranks[] = {1, 1};
    const int64_t coefficients[] = {2, 3}, identity[] = {1, 0, 0, 1};
    const MeshTtI64Input tt = {ids, dimensions, ranks, 1, coefficients, 2};
    const MeshMpoI64Input mpo = {ids, ids, dimensions, dimensions, ranks, 1, identity, 4};
    MeshValue *train = NULL, *op = NULL;
    TEST_STATUS("import train", mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &train), MESH_OK);
    TEST_STATUS("import MPO", mesh_value_import(ctx, "linear.mpo@1", &mpo, sizeof mpo, &op), MESH_OK);

    const MeshKroneckerI64Input matrix = {ids, ids, dimensions, dimensions, 1, 1, identity, 4};
    const MeshCpI64Input vector = {ids, dimensions, 1, 1, coefficients, 2};
    const MeshCpI64Input empty = {ids, dimensions, 1, 0, NULL, 0};
    MeshValue *kron = NULL, *cp = NULL, *zero = NULL;
    TEST_STATUS("import Kronecker matrix", mesh_value_import(ctx, "linear.kronecker_sum@1", &matrix,
                                                             sizeof matrix, &kron), MESH_OK);
    TEST_STATUS("import CP", mesh_value_import(ctx, "function.cp@1", &vector, sizeof vector, &cp), MESH_OK);
    TEST_STATUS("import zero CP", mesh_value_import(ctx, "function.cp@1", &empty, sizeof empty, &zero), MESH_OK);

    const uint64_t coordinate = 1;
    const MeshAttr index = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {&coordinate, 1}}};
    const MeshAttr selection[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {ids, 1}}}, index};
    const struct {
        const char *pin;
        MeshRequest request;
        const MeshValue *args[3];
        size_t count;
        int64_t expected;
    } cases[] = {
        {"S17.kronecker.contract_applied.v1", {"linear.contract_applied", NULL, 0}, {cp, kron, cp}, 3, 13},
        /* The outer CP and operator still have work when the right rank is zero. */
        {"S17.kronecker.contract_applied.v1", {"linear.contract_applied", NULL, 0}, {cp, kron, zero}, 3, 0},
        {"S18.tt.sum_conditioned.v1", {"function.sum_conditioned", selection, 2}, {train}, 1, 3},
        {"S18.tt.evaluate.v1", {"function.evaluate", &index, 1}, {train}, 1, 3},
        {"S18.tt.sum.v1", {.operation_id = "function.sum"}, {train}, 1, 5},
        {"S18.tt.contract.v1", {.operation_id = "function.contract"}, {train, train}, 2, 13},
        {"S19.mpo.contract_applied.v1", {.operation_id = "linear.contract_applied"}, {train, op, train}, 3, 13},
    };
    _Static_assert(sizeof cases / sizeof *cases == TRANSFER_CASES, "transfer count");
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        MeshValue *out = NULL;
        TEST_STATUS("run pinned transfer", mesh_call_specialist(ctx, cases[i].pin, &cases[i].request,
                                                                cases[i].args, cases[i].count, NULL, &out),
                    MESH_OK);
        const MeshWorkDiagnosticV2 work = mesh_context_work_diagnostic_v2(ctx);
        assert(work.charged_delta && !work.reserved_work && !work.broken_proof);
        used[i] = work.charged_delta;
        int64_t actual = 0;
        TEST_STATUS("read transfer result", mesh_value_get_i64(ctx, out, &actual), MESH_OK);
        assert(actual == cases[i].expected);
        mesh_value_release(out);
    }
    mesh_value_release(kron);
    mesh_value_release(cp);
    mesh_value_release(zero);
    mesh_value_release(op);
    mesh_value_release(train);
    TEST_STATUS("destroy transfer context", mesh_context_destroy(ctx), MESH_OK);
}

static void series_work(MeshWorkPolicy policy, bool width_failure)
{
    MeshContextConfigV2 config = work_config(SIZE_MAX, policy);
    MeshContext *ctx = NULL;
    TEST_STATUS("create series context", mesh_context_create_v2(&config, &ctx), MESH_OK);

    /* At length 256 and 64 bits the whole multiplication bound exceeds
     * SIZE_MAX on ILP32. The short coefficients keep each operation small. */
    const uint32_t limb = width_failure ? 2 : 1;
    const MeshNumberInput coefficients[256] = {
        {.numerator = {1, 1, &limb}}, {.numerator = {1, 1, &limb}},
    };
    const MeshNumericVectorInput input = {
        MESH_DOMAIN_Q, width_failure ? 1 : 256, NULL, coefficients,
    };
    MeshValue *value = NULL;
    TEST_STATUS("import series", mesh_value_import(ctx, "vector.number@1", &input,
                                                    sizeof input, &value), MESH_OK);
    const MeshAttr bits = {"bits", MESH_ATTR_U64, {.u64 = width_failure ? 2 : 64}};
    const MeshRequest request = {"series.multiply", &bits, 1};
    const MeshValue *args[] = {value, value};
    MeshValue *result = value;
    const bool overflow = SIZE_MAX == UINT32_MAX && policy == MESH_WORK_GUARANTEED;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus expected = width_failure || overflow ? MESH_BUDGET : MESH_OK;
    TEST_STATUS("multiply series", mesh_call_specialist(ctx, "S77.series.multiply.v1", &request,
                                                         args, 2, NULL, &result), expected);
    const MeshWorkDiagnosticV2 work = mesh_context_work_diagnostic_v2(ctx);
    assert(work.code == expected && !work.reserved_work && !work.broken_proof);
    if (expected == MESH_BUDGET) {
        assert(result == value && mesh_context_usage(ctx).live_bytes == before.live_bytes);
        if (width_failure) {
            assert(work.resource == MESH_RESOURCE_COEFFICIENT_WIDTH);
            assert(work.requested == 3 && work.remaining == 2);
        }
    } else {
        assert(result != value && work.charged_delta > 0);
        test_vector_length("truncated product", result, input.length);
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 1}};
        const MeshRequest entry = {"vector.entry", &index, 1};
        const MeshValue *entries[] = {result};
        MeshValue *linear_term = NULL;
        TEST_STATUS("read product coefficient", mesh_call(ctx, &entry, entries, 1, NULL,
                                                           &linear_term), MESH_OK);
        int64_t coefficient;
        TEST_STATUS("read exact coefficient", mesh_value_get_i64(ctx, linear_term, &coefficient),
                    MESH_OK);
        assert(coefficient == 2);
        mesh_value_release(linear_term);
        mesh_value_release(result);
    }
    mesh_value_release(value);
    TEST_STATUS("destroy series context", mesh_context_destroy(ctx), MESH_OK);
}

#ifndef MESH_SHARED
static void intersection_bound(void)
{
    const MeshBuiltinRoute route = {.operation_id = "set.intersect", .input_count = 2,
                                    .output = MESH_KIND_PRODUCT_SET};
    const MeshRequest request = {.operation_id = "set.intersect"};
    MeshMetadata left = {0}, right = {0}, out;
    left.layout[MESH_SET_AXES] = right.layout[MESH_SET_AXES] = 1;
    left.layout[MESH_SET_CAPACITY] = right.layout[MESH_SET_CAPACITY] = 1;
    const MeshMetadata *inputs[] = {&left, &right};
    MeshApiBound equal, unequal;
    assert(mesh_discrete_probe_product(&route, inputs, &request, &out, &equal) == MESH_OK);
    right.layout[MESH_SET_CAPACITY] = 1000001;
    assert(mesh_discrete_probe_product(&route, inputs, &request, &out, &unequal) == MESH_OK);
    assert(unequal.work == equal.work + 1000000 && unequal.live_bytes == equal.live_bytes);
    assert(out.layout[MESH_SET_CAPACITY] == 1);
    right.layout[MESH_SET_CAPACITY] = SIZE_MAX;
    assert(mesh_discrete_probe_product(&route, inputs, &request, &out, &unequal) == MESH_RANGE);
}

static void allocation_boundaries(void)
{
    size_t result = 42;
    assert(!mesh_api_add_size(SIZE_MAX, 1, &result) && result == 42);
    assert(!mesh_api_mul_size(SIZE_MAX, 2, &result) && result == 42);
    assert(!mesh_execution_code_bytes(SIZE_MAX, &result) && result == 42);
    assert(mesh_api_mul_size(SIZE_MAX, 0, &result) && result == 0);
    assert(mesh_api_add_size(SIZE_MAX - 1, 1, &result) && result == SIZE_MAX);

    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const size_t baseline = mesh_context_usage(ctx).live_bytes;
    MeshApiStatus status;
    assert(!mesh_api_alloc_storage(ctx, 0, &status) && status == MESH_OK);
    assert(!mesh_api_alloc_storage(ctx, SIZE_MAX, &status) && status == MESH_BUDGET);
    assert(mesh_context_usage(ctx).live_bytes == baseline);
    MeshMaxAlign *slot = mesh_api_alloc_storage(ctx, sizeof *slot, &status);
    assert(status == MESH_OK && slot && (uintptr_t)slot % _Alignof(MeshMaxAlign) == 0);
    assert(mesh_context_usage(ctx).live_bytes == baseline + sizeof *slot);
    mesh_api_free(ctx, slot, sizeof *slot);
    assert(mesh_context_usage(ctx).live_bytes == baseline);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void work_state(const MeshContext *ctx, size_t consumed, size_t reserved, size_t available)
{
    const MeshWorkDiagnosticV2 diagnostic = mesh_context_work_diagnostic_v2(ctx);
    assert(diagnostic.direct_work + diagnostic.scoped_work == consumed);
    assert(diagnostic.reserved_work == reserved && diagnostic.available_work == available);
    assert(consumed + reserved + available == diagnostic.work_limit);
}

/* Traverse the whole balanced search tree once. Every edge contributes a
 * six-unit child visit and only a right edge advances the lower index. */
static void enrollment_tree(size_t begin, size_t end, size_t cost, size_t initial)
{
    if (begin == end)
        return;
    const size_t root = begin + (end - begin) / 2;
    for (size_t shortfall = 0; shortfall <= 1; ++shortfall) {
        MeshContextConfigV2 config = work_config(initial + cost - shortfall, MESH_WORK_INCREMENTAL);
        MeshContext *ctx = NULL;
        TEST_STATUS("enrollment context", mesh_context_create_v2(&config, &ctx), MESH_OK);
        bool enrolled = false;
        TEST_STATUS("registry work", mesh_work_registered(ctx, work_pins[root], &enrolled),
                    shortfall ? MESH_BUDGET : MESH_OK);
        assert(enrolled == !shortfall);
        work_state(ctx, initial + cost - (shortfall ? 6 : 0), 0, shortfall ? 5 : 0);
        TEST_STATUS("release enrollment context", mesh_context_destroy(ctx), MESH_OK);
    }
    enrollment_tree(begin, root, cost + 6, initial);
    enrollment_tree(root + 1, end, cost + 7, initial);
}

static void nested_work(size_t initial_work)
{
    MeshContextConfigV2 config = work_config(initial_work + 11, MESH_WORK_GUARANTEED);
    MeshContext *ctx = NULL;
    TEST_STATUS("creation", mesh_context_create_v2(&config, &ctx), MESH_OK);
    mesh_api_work_enter(ctx);
    MeshWorkScope root = {0}, child = {0};
    TEST_STATUS("guaranteed prefix capacity", mesh_api_reserve_work(ctx, &root, 11), MESH_OK);
    TEST_STATUS("parent debit", mesh_api_charge(ctx, 3), MESH_OK);
    TEST_STATUS("child delegate", mesh_api_reserve_work(ctx, &child, 8), MESH_OK);
    assert(root.balance == 0 && child.balance == 8 && mesh_api_work_available(ctx) == 8);
    work_state(ctx, initial_work + 3, 8, 0);
    TEST_STATUS("child debit", mesh_api_charge_opaque(ctx, 2), MESH_OK);
    mesh_api_release_work(ctx, &child);
    assert(root.balance == 6 && mesh_context_work_diagnostic_v2(ctx).released_work == 0);
    mesh_api_release_work(ctx, &root);
    TEST_STATUS("finish", mesh_api_work_leave(ctx, MESH_OK), MESH_OK);
    work_state(ctx, initial_work + 5, 0, 6);
    MeshWorkDiagnosticV2 diagnostic = mesh_context_work_diagnostic_v2(ctx);
    assert(diagnostic.peak_reserved_work == 11 && diagnostic.released_work == 6);
    assert(diagnostic.charged_delta == 5 && diagnostic.opaque_work == 2);
    TEST_STATUS("destruction", mesh_context_destroy(ctx), MESH_OK);

    config.work_limit--;
    TEST_STATUS("create short context", mesh_context_create_v2(&config, &ctx), MESH_OK);
    mesh_api_work_enter(ctx);
    TEST_STATUS("insufficient root capacity", mesh_api_reserve_work(ctx, &root, 11), MESH_BUDGET);
    TEST_STATUS("finish budget refusal", mesh_api_work_leave(ctx, MESH_BUDGET), MESH_BUDGET);
    work_state(ctx, initial_work, 0, 10);
    assert(!root.active && !mesh_context_work_diagnostic_v2(ctx).broken_proof);

    mesh_api_work_enter(ctx);
    TEST_STATUS("reserve partial amount", mesh_api_reserve_work(ctx, &root, 10), MESH_OK);
    TEST_STATUS("retain earlier charge", mesh_api_charge(ctx, 3), MESH_OK);
    mesh_api_work_phase(ctx, 4, "delegation");
    TEST_STATUS("rejected delegation", mesh_api_reserve_work(ctx, &child, 8), MESH_INTERNAL);
    assert(root.balance == 7 && !child.active);
    work_state(ctx, initial_work + 3, 7, 0);
    mesh_api_release_work(ctx, &root);
    TEST_STATUS("sticky overrun", mesh_api_charge(ctx, 1), MESH_INTERNAL);
    TEST_STATUS("finish contract failure", mesh_api_work_leave(ctx, MESH_OK), MESH_INTERNAL);
    work_state(ctx, initial_work + 3, 0, 7);
    diagnostic = mesh_context_work_diagnostic_v2(ctx);
    assert(diagnostic.broken_proof && diagnostic.code == MESH_INTERNAL);
    assert(diagnostic.resource == MESH_RESOURCE_WORK && diagnostic.requested == 8);
    assert(diagnostic.remaining == 7 && diagnostic.node == 4);
    assert(strcmp(diagnostic.phase, "delegation") == 0);

    mesh_api_work_enter(ctx);
    TEST_STATUS("retry with bounded root", mesh_api_reserve_work(ctx, &root, 6), MESH_OK);
    TEST_STATUS("delegate exclusive capacity", mesh_api_reserve_work(ctx, &child, 1), MESH_OK);
    TEST_STATUS("child cannot borrow from ancestors or context", mesh_api_charge(ctx, 2), MESH_INTERNAL);
    assert(root.balance == 5 && child.balance == 1);
    mesh_api_release_work(ctx, &child);
    mesh_api_release_work(ctx, &root);
    TEST_STATUS("ignored debit failure", mesh_api_work_leave(ctx, MESH_OK), MESH_INTERNAL);
    work_state(ctx, initial_work + 3, 0, 7);
    TEST_STATUS("destruction after proof failure", mesh_context_destroy(ctx), MESH_OK);
}

/* Reuse a plan with duplicate output positions. Guaranteed execution must
 * refuse before its first event. Incremental execution may reach the last
 * copy, but a short budget must leave both caller slots intact. */
static void blob_boundary(MeshWorkPolicy policy)
{
    MeshContextConfigV2 config = work_config(100000, policy);
    MeshContext *ctx = NULL;
    TEST_STATUS("blob context", mesh_context_create_v2(&config, &ctx), MESH_OK);
    MeshBlob blob = {0};
    const size_t initial = mesh_api_work_available(ctx);
    TEST_STATUS("calibrate blob", mesh_api_blob(ctx, "mesh", 4, &blob), MESH_OK);
    mesh_blob_release(ctx, &blob);
    const size_t delta = initial - mesh_api_work_available(ctx);
    const MeshAccounting before = mesh_context_usage(ctx);
    TEST_STATUS("limit blob", mesh_api_charge(ctx, mesh_api_work_available(ctx) - delta + 1), MESH_OK);
    blob.size = 17;
    TEST_STATUS("refuse blob publication", mesh_api_blob(ctx, "mesh", 4, &blob), MESH_BUDGET);
    assert(!blob.data && !blob._owned && blob.size == 17);
    assert(mesh_api_work_available(ctx) == mesh_api_byte_work(sizeof blob) - 1);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    TEST_STATUS("destroy blob context", mesh_context_destroy(ctx), MESH_OK);
}

static void publication_boundary(MeshWorkPolicy policy, bool short_budget)
{
    MeshContextConfigV2 config = work_config(1000000, policy);
    MeshContext *ctx = NULL;
    TEST_STATUS("publication context", mesh_context_create_v2(&config, &ctx), MESH_OK);
    const int64_t n = 7;
    MeshValue *value = NULL;
    TEST_STATUS("input", mesh_value_import(ctx, "scalar.i64@1", &n, sizeof n, &value), MESH_OK);
    MeshGraph *graph = NULL;
    MeshNodeId slot;
    TEST_STATUS("graph", mesh_graph_create(ctx, &graph), MESH_OK);
    TEST_STATUS("slot", mesh_graph_input(graph, 0, &slot), MESH_OK);
    const MeshNodeId roots[] = {slot, slot};
    TEST_STATUS("duplicate roots", mesh_graph_set_outputs(graph, roots, 2), MESH_OK);
    MeshPlan *plan = NULL;
    const MeshValue *args[] = {value};
    TEST_STATUS("compile", mesh_plan_compile(ctx, graph, args, 1, NULL, &plan), MESH_OK);
    const MeshAccounting prepared = mesh_context_usage(ctx);
    MeshValue *outputs[] = {NULL, value};
    const size_t issued = mesh_context_work_diagnostic_v2(ctx).issued_work;
    TEST_STATUS("calibration", mesh_plan_run(ctx, plan, args, 1, outputs, 2), MESH_OK);
    const MeshWorkDiagnosticV2 first = mesh_context_work_diagnostic_v2(ctx);
    mesh_value_release(outputs[0]);
    mesh_value_release(outputs[1]);
    outputs[0] = NULL;
    const bool guaranteed = policy == MESH_WORK_GUARANTEED;
    const size_t required = guaranteed ? first.issued_work - issued : first.charged_delta;
    TEST_STATUS("leave replay capacity", mesh_api_charge(ctx, first.available_work - required + short_budget),
                MESH_OK);
    TEST_STATUS("replay", mesh_plan_run(ctx, plan, args, 1, outputs, 2),
                short_budget ? MESH_BUDGET : MESH_OK);
    const MeshWorkDiagnosticV2 d = mesh_context_work_diagnostic_v2(ctx);
    assert(!d.reserved_work && !d.broken_proof);
    if (short_budget) {
        assert(!outputs[0] && outputs[1] == value);
        assert(d.resource == MESH_RESOURCE_WORK && d.requested == d.remaining + 1);
        assert(!strcmp(d.phase, guaranteed ? "execution_admission" : "publication"));
        assert(guaranteed ? !d.charged_delta : d.charged_delta > 0);
    } else {
        assert(outputs[0] == value && outputs[1] == value);
        mesh_value_release(outputs[0]);
        mesh_value_release(outputs[1]);
    }
    assert(mesh_context_usage(ctx).live_bytes == prepared.live_bytes);
    assert(mesh_context_usage(ctx).emitted_bytes == prepared.emitted_bytes);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(value);
    TEST_STATUS("publication teardown", mesh_context_destroy(ctx), MESH_OK);
}

static void destroy_after_overrun(void)
{
    MeshContextConfigV2 config = work_config(1000000, MESH_WORK_INCREMENTAL);
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    TEST_STATUS("create", mesh_context_create_v2(&config, &ctx), MESH_OK);
    TEST_STATUS("retain graph", mesh_graph_create(ctx, &graph), MESH_OK);
    mesh_api_work_enter(ctx);
    TEST_STATUS("one event phase", mesh_api_begin_kernel(ctx, 1), MESH_OK);
    TEST_STATUS("exact debit", mesh_api_charge(ctx, 1), MESH_OK);
    TEST_STATUS("overrun with free context capacity", mesh_api_charge(ctx, 1), MESH_INTERNAL);
    mesh_api_end_kernel(ctx);
    TEST_STATUS("report failure", mesh_api_work_leave(ctx, MESH_OK), MESH_INTERNAL);
    assert(mesh_context_work_diagnostic_v2(ctx).broken_proof);
    TEST_STATUS("independent destruction refusal", mesh_context_destroy(ctx), MESH_INVALID);
    const MeshWorkDiagnosticV2 d = mesh_context_work_diagnostic_v2(ctx);
    assert(!d.broken_proof && !d.charged_delta && d.code == MESH_INVALID);
    assert(d.resource == MESH_RESOURCE_NONE && !d.reserved_work);
    mesh_graph_release(graph);
    TEST_STATUS("retry teardown", mesh_context_destroy(ctx), MESH_OK);
}

/* Both fractions are reduced. Their cross-sum and denominator are
 * consecutive Fibonacci numbers, forcing 89 word remainders. */
static void short_rational_capacity(MeshWorkPolicy policy)
{
    const uint32_t an = 264425524, ad = 1835435011, bn = 743723919, bd = 1569146920;
    const MeshNumberInput x = {.numerator = {1, 1, &an}, .denominator = {1, 1, &ad}};
    const MeshNumberInput y = {.numerator = {1, 1, &bn}, .denominator = {1, 1, &bd}};
    MeshContextConfigV2 config = work_config(10000, policy);
    MeshContext *ctx = NULL;
    MeshNum a = {0}, b = {0}, sum = {0};
    size_t work, scratch;
    TEST_STATUS("create numeric context", mesh_context_create_v2(&config, &ctx), MESH_OK);
    TEST_STATUS("first fraction", mesh_num_import(ctx, MESH_DOMAIN_Q, &x, &a), MESH_OK);
    TEST_STATUS("second fraction", mesh_num_import(ctx, MESH_DOMAIN_Q, &y, &b), MESH_OK);
    assert(mesh_num_bound(MESH_DOMAIN_Q, 31, &work, &scratch));
    const size_t before = mesh_context_usage(ctx).charged_work;
    TEST_STATUS("reserve scalar bound", mesh_api_begin_kernel(ctx, work), MESH_OK);
    TEST_STATUS("near-word rational sum", mesh_num_add(ctx, MESH_DOMAIN_Q, &a, &b, &sum), MESH_OK);
    mesh_api_end_kernel(ctx);
    const size_t used = mesh_context_usage(ctx).charged_work - before;
    assert(used > 192 && used <= work);
    mesh_num_clear(ctx, &a);
    mesh_num_clear(ctx, &b);
    mesh_num_clear(ctx, &sum);
    TEST_STATUS("destroy numeric context", mesh_context_destroy(ctx), MESH_OK);
}

static void diagnostic_overflow(size_t initial_work)
{
    MeshContextConfigV2 config = work_config(SIZE_MAX, MESH_WORK_INCREMENTAL);
    MeshContext *ctx = NULL;
    TEST_STATUS("create maximum limit", mesh_context_create_v2(&config, &ctx), MESH_OK);
    const size_t available = SIZE_MAX - initial_work;
    for (size_t i = 0; i < 2; ++i) {
        TEST_STATUS("reserve all", mesh_api_begin_kernel(ctx, available), MESH_OK);
        mesh_api_end_kernel(ctx);
    }
    MeshWorkDiagnosticV2 diagnostic = mesh_context_work_diagnostic_v2(ctx);
    assert(diagnostic.issued_work == SIZE_MAX && diagnostic.issued_work_overflow);
    assert(diagnostic.released_work == SIZE_MAX && diagnostic.released_work_overflow);
    work_state(ctx, initial_work, 0, available);
    TEST_STATUS("consume full amount", mesh_api_charge(ctx, available), MESH_OK);
    TEST_STATUS("zero reservation", mesh_api_begin_kernel(ctx, 0), MESH_OK);
    TEST_STATUS("zero debit", mesh_api_charge(ctx, 0), MESH_OK);
    mesh_api_end_kernel(ctx);
    TEST_STATUS("one more at exhaustion", mesh_api_charge(ctx, 1), MESH_BUDGET);
    work_state(ctx, SIZE_MAX, 0, 0);
    TEST_STATUS("destruction at exhaustion", mesh_context_destroy(ctx), MESH_OK);
}
#endif

int main(void)
{
    failed_creation();
    live_graph();
    const size_t initial_work = versioned_creation();
    const size_t guaranteed = encoded_moments(MESH_WORK_GUARANTEED);
    const size_t incremental = encoded_moments(MESH_WORK_INCREMENTAL);
    assert(guaranteed == incremental);
    size_t tensor_guaranteed[TRANSFER_CASES], tensor_incremental[TRANSFER_CASES];
    tensor_transfer_work(MESH_WORK_GUARANTEED, tensor_guaranteed);
    tensor_transfer_work(MESH_WORK_INCREMENTAL, tensor_incremental);
    for (size_t i = 0; i < sizeof tensor_guaranteed / sizeof *tensor_guaranteed; ++i)
        assert(tensor_guaranteed[i] == tensor_incremental[i]);
    series_work(MESH_WORK_GUARANTEED, false);
    series_work(MESH_WORK_INCREMENTAL, false);
    series_work(MESH_WORK_GUARANTEED, true);
    series_work(MESH_WORK_INCREMENTAL, true);
    (void)guaranteed;
    (void)incremental;
#ifndef MESH_SHARED
    enrollment_tree(0, sizeof work_pins / sizeof *work_pins, 6, initial_work);
    allocation_boundaries();
    intersection_bound();
    nested_work(initial_work);
    destroy_after_overrun();
    diagnostic_overflow(initial_work);
    short_rational_capacity(MESH_WORK_GUARANTEED);
    short_rational_capacity(MESH_WORK_INCREMENTAL);
    blob_boundary(MESH_WORK_GUARANTEED);
    blob_boundary(MESH_WORK_INCREMENTAL);
    publication_boundary(MESH_WORK_GUARANTEED, true);
    publication_boundary(MESH_WORK_GUARANTEED, false);
    publication_boundary(MESH_WORK_INCREMENTAL, true);
    publication_boundary(MESH_WORK_INCREMENTAL, false);
#else
    (void)initial_work;
#endif
    return 0;
}
