#include <mesh/mesh_extension.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <stdint.h>
#include <stdio.h>
#include "../harness/plan_work.h"
#include <stdlib.h>
#include <string.h>

/* A tiny exact, fixed-width scalar extension. Inputs are deliberately bounded
 * so the independently checked doubling operation cannot overflow. */
static MeshProbe scalar_meta(MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    MeshValueInfo info = {.format_id = "example.scalar@1",
                          .semantic_kind = "scalar",
                          .domain = MESH_DOMAIN_Z,
                          .guarantee = MESH_PRECISION_EXACT,
                          .stored_bytes = sizeof(int64_t),
                          .coefficient_bits_upper = 64,
                          .bounds_known = true,
                          .logical_axis_count_known = true};
    if (mesh_meta_set_info(writer, &info) != MESH_OK)
        return MESH_PROBE_ERROR;
    *envelope = (MeshEnvelope){
        .bounded = true, .work_upper = 100, .scratch_upper = 1024, .payload_upper = sizeof(int64_t)};
    return MESH_PROBE_MATCH;
}

static MeshProbe import_probe(const void *user, const void *typed, size_t size, MeshMetaWriter *writer,
                              MeshEnvelope *envelope)
{
    (void)user;
    if (!typed || size != sizeof(int64_t))
        return MESH_PROBE_INCOMPATIBLE;
    int64_t n;
    memcpy(&n, typed, sizeof n);
    if (n < -1000000 || n > 1000000)
        return MESH_PROBE_INCOMPATIBLE;
    return scalar_meta(writer, envelope);
}

static MeshApiStatus import_run(const void *user, MeshKernelScope *scope, const void *typed, size_t size,
                                void *payload, size_t capacity, size_t *written)
{
    (void)user;
    if (size != sizeof(int64_t) || capacity < size)
        return MESH_INVALID;
    MeshApiStatus s = mesh_scope_charge(scope, 1);
    if (s != MESH_OK)
        return s;
    memcpy(payload, typed, size);
    *written = size;
    return MESH_OK;
}

static MeshApiStatus validate(const void *user, MeshKernelScope *scope, MeshNativeView value)
{
    (void)user;
    if (!value.data || value.bytes != sizeof(int64_t))
        return MESH_INVALID;
    MeshApiStatus s = mesh_scope_charge(scope, 1);
    if (s != MESH_OK)
        return s;
    int64_t n;
    memcpy(&n, value.data, sizeof n);
    return n >= -2000000 && n <= 2000000 ? MESH_OK : MESH_RANGE;
}

static MeshProbe double_probe(const void *user, const MeshMeta *const *inputs, size_t count,
                              const MeshAttr *attrs, size_t attr_count, const MeshPolicy *policy,
                              MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    (void)user;
    (void)attrs;
    (void)policy;
    MeshValueInfo info;
    if (count != 1 || attr_count || mesh_meta_describe(inputs[0], &info) != MESH_OK ||
        strcmp(info.format_id, "example.scalar@1"))
        return MESH_PROBE_INCOMPATIBLE;
    return scalar_meta(writer, envelope);
}

/* A tolerance must reject the enclosed route before any user probe is entered. */
static MeshProbe unexpected_probe(const void *user, const MeshMeta *const *inputs, size_t count,
                                  const MeshAttr *attrs, size_t attr_count, const MeshPolicy *policy,
                                  MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    assert(0 && "enclosed extension probe called despite tolerance");
    return double_probe(user, inputs, count, attrs, attr_count, policy, writer, envelope);
}

static MeshApiStatus double_run(const void *user, MeshKernelScope *scope, const MeshNativeView *inputs,
                                size_t count, const MeshAttr *attrs, size_t attr_count, void *payload,
                                size_t capacity, size_t *written)
{
    (void)attrs;
    (void)attr_count;
    if (count != 1 || inputs[0].bytes != sizeof(int64_t) || capacity < sizeof(int64_t))
        return MESH_INVALID;
    void *scratch = NULL;
    MeshApiStatus s = mesh_scope_alloc(scope, 32, &scratch);
    if (s != MESH_OK)
        return s;
    s = mesh_scope_charge(scope, 2);
    if (s != MESH_OK)
        return s; /* scope cleans up scratch on failure */
    if (user && *(const int *)user == 6) {
        /* A broken callback ignores the overrun and attempts another failure.
         * Its first failure must survive both cleanup and a success return. */
        (void)mesh_scope_charge(scope, SIZE_MAX);
        (void)mesh_scope_alloc(scope, SIZE_MAX, &scratch);
        *written = sizeof(int64_t);
        return MESH_OK;
    }
    if (user && *(const int *)user)
        return MESH_RANGE; /* exercise failure cleanup */
    int64_t n;
    memcpy(&n, inputs[0].data, sizeof n);
    if (n < -1000000 || n > 1000000)
        return MESH_RANGE;
    n *= 2;
    memcpy(scratch, &n, sizeof n);
    memcpy(payload, scratch, sizeof n);
    mesh_scope_free(scope, scratch);
    *written = sizeof n;
    return MESH_OK;
}

static MeshApiStatus copy_run(const void *user, MeshKernelScope *scope, const MeshNativeView *inputs,
                              size_t count, const MeshAttr *attrs, size_t attr_count, void *payload,
                              size_t capacity, size_t *written)
{
    (void)attrs;
    if (count != 1 || attr_count)
        return MESH_INVALID;
    return import_run(user, scope, inputs[0].data, inputs[0].bytes, payload, capacity, written);
}

static MeshProbe ieee_meta(MeshMetaWriter *writer, MeshEnvelope *envelope, size_t entries)
{
    const MeshValueInfo info = {.domain = MESH_DOMAIN_IEEE64,
                                .guarantee = MESH_PRECISION_IEEE64,
                                .coefficient_bits_upper = 64,
                                .bounds_known = true,
                                .logical_axis_count_known = true,
                                .logical_axis_count = entries == 2};
    if (mesh_meta_set_info(writer, &info) != MESH_OK ||
        (entries == 2 && mesh_meta_add_axis_group(writer, "domain", (MeshAxisGroup){0, 1, 2}) != MESH_OK))
        return MESH_PROBE_ERROR;
    *envelope = (MeshEnvelope){.bounded = true, .work_upper = 16, .payload_upper = entries * sizeof(double)};
    return MESH_PROBE_MATCH;
}

static MeshProbe ieee_import(const void *user, const void *typed, size_t bytes,
                             MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    const size_t entries = *(const size_t *)user;
    if (!typed || bytes != entries * sizeof(double))
        return MESH_PROBE_INCOMPATIBLE;
    return ieee_meta(writer, envelope, entries);
}

static MeshApiStatus ieee_encode(const void *user, MeshKernelScope *scope, const void *typed,
                                size_t bytes, void *payload, size_t capacity, size_t *written)
{
    (void)user;
    if (bytes != capacity)
        return MESH_INVALID;
    MeshApiStatus status = mesh_scope_charge(scope, 1);
    if (status != MESH_OK)
        return status;
    memcpy(payload, typed, bytes);
    *written = bytes;
    return MESH_OK;
}

static MeshApiStatus ieee_validate(const void *user, MeshKernelScope *scope, MeshNativeView value)
{
    const size_t entries = *(const size_t *)user;
    if (!value.data || value.bytes != entries * sizeof(double))
        return MESH_INVALID;
    return mesh_scope_charge(scope, entries);
}

static MeshProbe ieee_probe(const void *user, const MeshMeta *const *inputs, size_t count,
                            const MeshAttr *attrs, size_t attr_count, const MeshPolicy *policy,
                            MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    (void)user;
    (void)inputs;
    (void)attrs;
    (void)policy;
    if ((count != 1 && count != 2) || attr_count)
        return MESH_PROBE_INCOMPATIBLE;
    return ieee_meta(writer, envelope, count);
}

static MeshApiStatus ieee_run(const void *user, MeshKernelScope *scope, const MeshNativeView *inputs,
                              size_t count, const MeshAttr *attrs, size_t attr_count, void *payload,
                              size_t capacity, size_t *written)
{
    (void)user;
    (void)attrs;
    if ((count != 1 && count != 2) || attr_count || capacity != count * sizeof(double))
        return MESH_INVALID;
    MeshApiStatus status = mesh_scope_charge(scope, 4);
    if (status != MESH_OK)
        return status;
    double left[2], right[2];
    memcpy(left, inputs[0].data, sizeof left);
    if (count == 2) {
        memcpy(right, inputs[1].data, sizeof right);
        left[0] *= right[0];
        left[1] *= right[1];
    } else {
        left[0] += left[1];
    }
    memcpy(payload, left, capacity);
    *written = capacity;
    return MESH_OK;
}

static void check_ieee_operation_order(void)
{
    const size_t sizes[] = {2, 1};
    const char *formats[] = {"example.ieee_table@1", "example.ieee_table@1"};
    MeshFormatRegistration table = {
        .api_version = MESH_API_VERSION, .format_id = formats[0], .semantic_kind = "function",
        .native_input_size = 2 * sizeof(double), .probe_work_upper = 16,
        .user = &sizes[0], .import_probe = ieee_import, .import_run = ieee_encode, .validate = ieee_validate,
    };
    MeshFormatRegistration scalar = table;
    scalar.format_id = "example.ieee_scalar@1";
    scalar.semantic_kind = "scalar";
    scalar.native_input_size = sizeof(double);
    scalar.user = &sizes[1];
    MeshOperationRegistration multiply = {
        .api_version = MESH_API_VERSION, .registration_kind = MESH_REG_PRIMITIVE,
        .specialist_id = "example.ieee", .implementation_id = "example.ieee.multiply.v1",
        .operation_id = "function.multiply", .input_format_ids = formats, .input_count = 2,
        .output_format_id = formats[0], .probe_work_upper = 16, .guarantee = MESH_PRECISION_IEEE64,
        .probe = ieee_probe, .run = ieee_run,
    };
    MeshOperationRegistration sum = multiply;
    sum.implementation_id = "example.ieee.sum.v1";
    sum.operation_id = "function.sum";
    sum.input_count = 1;
    sum.output_format_id = scalar.format_id;

    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_register_format(ctx, &table) == MESH_OK);
    assert(mesh_register_format(ctx, &scalar) == MESH_OK);
    assert(mesh_register_operation(ctx, &multiply) == MESH_OK);
    assert(mesh_register_operation(ctx, &sum) == MESH_OK);
    /* The exact sum is -2^-54; the first product rounds to 1 in binary64. */
    const double left[] = {1.0 + 0x1p-27, -1.0}, right[] = {1.0 - 0x1p-27, 1.0};
    MeshValue *a = NULL, *b = NULL;
    const MeshApiStatus import_status = mesh_value_import(ctx, table.format_id, left, sizeof left, &a);
    if (import_status != MESH_OK)
        fprintf(stderr, "IEEE table import returned %s (%s)\n", mesh_status_string(import_status),
                mesh_context_diagnostic(ctx).message);
    assert(import_status == MESH_OK);
    assert(mesh_value_import(ctx, table.format_id, right, sizeof right, &b) == MESH_OK);
    const MeshValue *in[] = {a, b};
    MeshGraph *graph = NULL;
    MeshNodeId inputs[2], product, root;
    const MeshRequest product_request = {.operation_id = multiply.operation_id};
    const MeshRequest sum_request = {.operation_id = sum.operation_id};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &inputs[0]) == MESH_OK);
    assert(mesh_graph_input(graph, 1, &inputs[1]) == MESH_OK);
    assert(mesh_graph_add(graph, &product_request, inputs, 2, &product) == MESH_OK);
    assert(mesh_graph_add(graph, &sum_request, &product, 1, &root) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, in, 2, &policy, &plan) == MESH_GUARANTEE && plan == NULL);
    policy.precision = MESH_PRECISION_IEEE64;
    assert(mesh_plan_compile(ctx, graph, in, 2, &policy, &plan) == MESH_OK);
    MeshBlob explain = {0}, bytes = {0};
    assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
    assert(strstr(explain.data, "fusion_candidate=F01 ") &&
           strstr(explain.data, "reason=ieee_operation_order\n") && !strstr(explain.data, "fusion=F01"));
    MeshValue *out = NULL;
    assert(mesh_plan_run(ctx, plan, in, 2, &out, 1) == MESH_OK);
    assert(mesh_value_export(ctx, out, "application/octet-stream", NULL, 0, &bytes) == MESH_OK);
    double answer;
    assert(bytes.size == sizeof answer);
    memcpy(&answer, bytes.data, sizeof answer);
    assert(answer == 0.0);
    mesh_blob_release(ctx, &bytes);
    mesh_blob_release(ctx, &explain);
    mesh_value_release(out);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

typedef struct {
    size_t calls, fail_at, live;
} Fault;

static void *fault_alloc(void *user, size_t size)
{
    Fault *fault = user;
    if (++fault->calls == fault->fail_at)
        return NULL;
    void *result = malloc(size);
    if (result)
        ++fault->live;
    return result;
}

static void fault_free(void *user, void *data)
{
    Fault *fault = user;
    if (data) {
        assert(fault->live);
        --fault->live;
        free(data);
    }
}

static void *fault_realloc(void *user, void *data, size_t size)
{
    Fault *fault = user;
    if (!data)
        return fault_alloc(user, size);
    if (++fault->calls == fault->fail_at)
        return NULL;
    if (!size) {
        fault_free(user, data);
        return NULL;
    }
    return realloc(data, size);
}

static size_t allocation_case(size_t fail_at, const MeshFormatRegistration *format,
                              const MeshOperationRegistration *operation)
{
    Fault fault = {.fail_at = fail_at};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&fault, fault_alloc, fault_realloc, fault_free};
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *result = NULL;
    MeshBlob bytes = {0};
    const int64_t n = 17, expected = 34;
    const MeshRequest query = {.operation_id = operation->operation_id};
    MeshApiStatus status = mesh_context_create(&config, &ctx);
    if (status == MESH_OK)
        status = mesh_register_format(ctx, format);
    if (status == MESH_OK)
        status = mesh_register_operation(ctx, operation);
    if (status == MESH_OK)
        status = mesh_value_import(ctx, format->format_id, &n, sizeof n, &input);
    if (status == MESH_OK) {
        const MeshValue *args[] = {input};
        status = mesh_call(ctx, &query, args, 1, NULL, &result);
        assert(status == MESH_OK || result == NULL);
    }
    if (status == MESH_OK)
        status = mesh_value_export(ctx, result, "application/octet-stream", NULL, 0, &bytes);
    if (fail_at == SIZE_MAX) {
        assert(status == MESH_OK && bytes.size == sizeof expected);
        assert(!memcmp(bytes.data, &expected, sizeof expected));
    } else {
        assert(status == MESH_NOMEM && bytes.data == NULL && bytes._owned == NULL);
    }
    if (ctx)
        mesh_blob_release(ctx, &bytes);
    mesh_value_release(result);
    mesh_value_release(input);
    if (ctx)
        assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(fault.live == 0);
    return fault.calls;
}

static MeshProbe copy_probe(const void *user, const MeshMeta *const *inputs, size_t count,
                            const MeshAttr *attrs, size_t attr_count, const MeshPolicy *policy,
                            MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    (void)user;
    (void)inputs;
    (void)attrs;
    (void)policy;
    return count == 1 && !attr_count ? scalar_meta(writer, envelope) : MESH_PROBE_INCOMPATIBLE;
}

static size_t frontier_case(size_t width, size_t fail_at, const MeshFormatRegistration *format,
                            const MeshOperationRegistration *operation)
{
    Fault fault = {0};
    MeshConfig config = mesh_config_default();
    config.budget.max_plan_states = width;
    config.allocator = (MeshAllocator){&fault, fault_alloc, fault_realloc, fault_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshFormatRegistration alternate_format = *format;
    alternate_format.format_id = "example.alternative@1";
    assert(mesh_register_format(ctx, format) == MESH_OK);
    assert(mesh_register_format(ctx, &alternate_format) == MESH_OK);
    assert(mesh_register_operation(ctx, operation) == MESH_OK);
    MeshOperationRegistration alternate = *operation;
    alternate.implementation_id = "example.double.wide.v1";
    alternate.output_format_id = alternate_format.format_id;
    assert(mesh_register_operation(ctx, &alternate) == MESH_OK);

    const char *accepted[] = {alternate_format.format_id};
    MeshOperationRegistration consumer = *operation;
    consumer.operation_id = "example.observe";
    consumer.implementation_id = "example.observe.v1";
    consumer.input_format_ids = accepted;
    consumer.probe = copy_probe;
    consumer.run = copy_run;
    assert(mesh_register_operation(ctx, &consumer) == MESH_OK);

    const int64_t value = 17, expected = 34;
    MeshValue *input = NULL;
    assert(mesh_value_import(ctx, format->format_id, &value, sizeof value, &input) == MESH_OK);
    MeshGraph *graph = NULL;
    MeshNodeId slot, middle, root;
    const MeshRequest producer = {.operation_id = operation->operation_id};
    const MeshRequest observer = {.operation_id = consumer.operation_id};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, &producer, &slot, 1, &middle) == MESH_OK);
    assert(mesh_graph_add(graph, &observer, &middle, 1, &root) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);

    const size_t initial_calls = fault.calls, initial_live = fault.live;
    if (fail_at) fault.fail_at = initial_calls + fail_at;
    MeshPlan *plan = NULL;
    const MeshValue *args[] = {input};
    const MeshApiStatus status = mesh_plan_compile(ctx, graph, args, 1, NULL, &plan);
    const size_t planning_allocations = fault.calls - initial_calls;
    fault.fail_at = 0;
    if (width == 1) {
        assert(status == MESH_NO_ROUTE && !plan);
    } else if (fail_at) {
        assert(status == MESH_NOMEM && !plan);
    } else {
        assert(status == MESH_OK && plan);
        MeshBlob explain = {0}, blob = {0};
        MeshValue *result = NULL;
        assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
        assert(strstr(explain.data, alternate.implementation_id));
        /* Failing to allocate a new registry entry must preserve the
         * generation and the address of the selected route. */
        MeshOperationRegistration extra = alternate;
        extra.implementation_id = "example.double.extra.v1";
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = fault.live;
        fault.fail_at = fault.calls + 1;
        assert(mesh_register_operation(ctx, &extra) == MESH_NOMEM);
        fault.fail_at = 0;
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(fault.live == live && after.live_bytes == before.live_bytes &&
               after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
        assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
        assert(mesh_value_export(ctx, result, "application/octet-stream", NULL, 0, &blob) == MESH_OK);
        assert(blob.size == sizeof expected && !memcmp(blob.data, &expected, sizeof expected));
        mesh_blob_release(ctx, &blob);
        mesh_blob_release(ctx, &explain);
        mesh_value_release(result);
        mesh_plan_release(plan);
    }
    assert(fault.live == initial_live);
    mesh_graph_release(graph);
    mesh_value_release(input);
    assert(mesh_context_destroy(ctx) == MESH_OK && !fault.live);
    return planning_allocations;
}

static MeshProbe tagged_copy_probe(const void *user, const MeshMeta *const *inputs, size_t count,
                                  const MeshAttr *attrs, size_t attr_count, const MeshPolicy *policy,
                                  MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    if (copy_probe(user, inputs, count, attrs, attr_count, policy, writer, envelope) != MESH_PROBE_MATCH)
        return MESH_PROBE_INCOMPATIBLE;
    return mesh_meta_set_u64(writer, "tag0", *(const uint64_t *)user) == MESH_OK ?
        MESH_PROBE_MATCH : MESH_PROBE_ERROR;
}

static MeshProbe pair_probe(const void *user, const MeshMeta *const *inputs, size_t count,
                            const MeshAttr *attrs, size_t attr_count, const MeshPolicy *policy,
                            MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    (void)user;
    (void)attrs;
    (void)policy;
    uint64_t left, right;
    if (count != 2 || attr_count || mesh_meta_get_u64(inputs[0], "tag0", &left) != MESH_OK ||
        mesh_meta_get_u64(inputs[1], "tag0", &right) != MESH_OK || left != 1 || right != 0)
        return MESH_PROBE_INCOMPATIBLE;
    return scalar_meta(writer, envelope);
}

static MeshApiStatus pair_run(const void *user, MeshKernelScope *scope, const MeshNativeView *inputs,
                              size_t count, const MeshAttr *attrs, size_t attr_count, void *payload,
                              size_t capacity, size_t *written)
{
    (void)user;
    (void)attrs;
    int64_t left, right;
    if (count != 2 || attr_count || inputs[0].bytes != sizeof left || inputs[1].bytes != sizeof right ||
        capacity < sizeof left) return MESH_INVALID;
    MeshApiStatus status = mesh_scope_charge(scope, 4);
    if (status != MESH_OK) return status;
    memcpy(&left, inputs[0].data, sizeof left);
    memcpy(&right, inputs[1].data, sizeof right);
    /* The input formats validate both magnitudes against 2,000,000. */
    left += right;
    memcpy(payload, &left, sizeof left);
    *written = sizeof left;
    return MESH_OK;
}

static void conversion_combinations(const MeshFormatRegistration *format, const MeshOperationRegistration *op,
                                    size_t depth, size_t candidates, const char *expected_failure)
{
    MeshConfig config = mesh_config_default();
    config.budget.max_conversion_depth = depth;
    config.budget.max_plan_candidates = candidates;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_register_format(ctx, format) == MESH_OK);
    MeshFormatRegistration middle = *format, end = *format;
    middle.format_id = "example.middle@1";
    end.format_id = "example.ready@1";
    assert(mesh_register_format(ctx, &middle) == MESH_OK);
    assert(mesh_register_format(ctx, &end) == MESH_OK);

    /* Both paths preserve the integer. The two-step path gives the final
     * representation a different metadata tag, which the left guard needs. */
    const uint64_t zero = 0, one = 1;
    const char *source[] = {format->format_id}, *via[] = {middle.format_id};
    MeshOperationRegistration edge = *op;
    edge.registration_kind = MESH_REG_CONVERSION;
    edge.probe = tagged_copy_probe;
    edge.run = copy_run;
    edge.operation_id = "convert.example_ready";
    edge.implementation_id = "example.finish.v1";
    edge.input_format_ids = via;
    edge.output_format_id = end.format_id;
    edge.user = &one;
    assert(mesh_register_operation(ctx, &edge) == MESH_OK);
    edge.implementation_id = "example.direct.v1";
    edge.input_format_ids = source;
    edge.user = &zero;
    assert(mesh_register_operation(ctx, &edge) == MESH_OK);
    edge.operation_id = "convert.example_middle";
    edge.implementation_id = "example.start.v1";
    edge.output_format_id = middle.format_id;
    assert(mesh_register_operation(ctx, &edge) == MESH_OK);
    edge.operation_id = "convert.example_source";
    edge.implementation_id = "example.cycle.v1";
    edge.input_format_ids = via;
    edge.output_format_id = format->format_id;
    assert(mesh_register_operation(ctx, &edge) == MESH_OK);

    const char *pair_formats[] = {end.format_id, end.format_id};
    MeshOperationRegistration pair = *op;
    pair.operation_id = "example.pair";
    pair.implementation_id = "example.pair.v1";
    pair.input_format_ids = pair_formats;
    pair.input_count = 2;
    pair.probe = pair_probe;
    pair.run = pair_run;
    assert(mesh_register_operation(ctx, &pair) == MESH_OK);
    const int64_t numbers[] = {17, 23};
    MeshValue *inputs[2] = {NULL};
    MeshGraph *graph = NULL;
    MeshNodeId args[2], root;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) {
        assert(mesh_value_import(ctx, format->format_id, &numbers[i], sizeof numbers[i], &inputs[i]) == MESH_OK);
        assert(mesh_graph_input(graph, i, &args[i]) == MESH_OK);
    }
    const MeshRequest request = {.operation_id = pair.operation_id};
    assert(mesh_graph_add(graph, &request, args, 2, &root) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
    const MeshValue *operands[] = {inputs[0], inputs[1]};
    MeshPlan *plan = NULL;
    const MeshApiStatus status = mesh_plan_compile(ctx, graph, operands, 2, NULL, &plan);
    if (expected_failure) {
        assert(status == MESH_NO_ROUTE && !plan);
        assert(strcmp(mesh_context_diagnostic(ctx).message, expected_failure) == 0);
    } else {
        assert(status == MESH_OK && plan);
        MeshBlob explain = {0}, blob = {0};
        assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
        if (candidates == 10) assert(strstr(explain.data, "candidates=10 search_limit=10"));
        assert(strstr(explain.data, "operand=0 step=0 conversion=example.start.v1"));
        assert(strstr(explain.data, "operand=0 step=1 conversion=example.finish.v1"));
        assert(strstr(explain.data, "operand=1 step=0 conversion=example.direct.v1"));
        assert(!strstr(explain.data, "example.cycle.v1"));
        MeshValue *result = NULL;
        const int64_t expected = 40;
        assert(mesh_plan_run(ctx, plan, operands, 2, &result, 1) == MESH_OK);
        assert(mesh_value_export(ctx, result, "application/octet-stream", NULL, 0, &blob) == MESH_OK);
        assert(blob.size == sizeof expected && !memcmp(blob.data, &expected, sizeof expected));
        mesh_blob_release(ctx, &blob);
        mesh_blob_release(ctx, &explain);
        mesh_value_release(result);
        mesh_plan_release(plan);
    }
    mesh_graph_release(graph);
    mesh_value_release(inputs[1]);
    mesh_value_release(inputs[0]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

/* Replay every allocation in a successful run. This includes the staging
 * arrays, conversion outputs and any previous node still live on failure. */
static void check_run_allocation_failures(MeshContext *ctx, const MeshPlan *plan, MeshValue *input,
                                          Fault *fault)
{
    const MeshValue *inputs[] = {input};
    MeshValue *outputs[3] = {0};
    const size_t start = fault->calls;
    assert(mesh_plan_run(ctx, plan, inputs, 1, outputs, 3) == MESH_OK);
    const size_t allocations = fault->calls - start;
    assert(allocations > 3);
    assert(outputs[0] == input && outputs[1] == outputs[2] && outputs[1] != input);
    for (size_t i = 0; i < 3; ++i)
        mesh_value_release(outputs[i]);
    for (size_t i = 1; i <= allocations; ++i) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = fault->live;
        fault->fail_at = fault->calls + i;
        MeshValue *sentinels[] = {input, NULL, input};
        assert(mesh_plan_run(ctx, plan, inputs, 1, sentinels, 3) == MESH_NOMEM);
        assert(fault->calls >= fault->fail_at);
        fault->fail_at = 0;
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(sentinels[0] == input && !sentinels[1] && sentinels[2] == input);
        assert(fault->live == live && after.live_bytes == before.live_bytes &&
               after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
    }
}

/* Two equivalent fourth edges force a search branch after the common
 * prefix has been retained. A second consumer exercises frontier sharing. */
static size_t deep_conversion_case(const MeshFormatRegistration *format, const MeshOperationRegistration *op,
                                   size_t operations, size_t fail_at)
{
    Fault fault = {0};
    MeshConfig config = mesh_config_default();
    config.budget.max_conversion_depth = 4;
    config.allocator = (MeshAllocator){&fault, fault_alloc, fault_realloc, fault_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const char *ids[] = {format->format_id, "chain.one", "chain.two", "chain.three", "chain.four"};
    const char *steps[] = {"chain.a", "chain.b", "chain.c", "chain.d"};
    assert(mesh_register_format(ctx, format) == MESH_OK);
    MeshOperationRegistration edge = *op;
    edge.registration_kind = MESH_REG_CONVERSION;
    edge.operation_id = "convert.chain";
    edge.probe = copy_probe;
    edge.run = copy_run;
    for (size_t i = 0; i < 4; ++i) {
        MeshFormatRegistration next = *format;
        next.format_id = ids[i + 1];
        assert(mesh_register_format(ctx, &next) == MESH_OK);
        edge.input_format_ids = &ids[i];
        edge.output_format_id = next.format_id;
        edge.implementation_id = steps[i];
        assert(mesh_register_operation(ctx, &edge) == MESH_OK);
    }
    edge.implementation_id = "chain.z";
    assert(mesh_register_operation(ctx, &edge) == MESH_OK);
    edge.registration_kind = MESH_REG_PRIMITIVE;
    edge.operation_id = "chain.consume";
    edge.implementation_id = "chain.consume.v1";
    edge.input_format_ids = &ids[4];
    edge.output_format_id = ids[0];
    assert(mesh_register_operation(ctx, &edge) == MESH_OK);

    const int64_t n = 37;
    MeshValue *input = NULL;
    assert(mesh_value_import(ctx, ids[0], &n, sizeof n, &input) == MESH_OK);
    MeshGraph *graph = NULL;
    MeshNodeId slot, node;
    const MeshRequest request = {.operation_id = edge.operation_id};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    node = slot;
    for (size_t i = 0; i < operations; ++i)
        assert(mesh_graph_add(graph, &request, &node, 1, &node) == MESH_OK);
    const MeshNodeId roots[] = {slot, node, node};
    assert(mesh_graph_set_outputs(graph, roots, 3) == MESH_OK);
    const size_t calls = fault.calls, live = fault.live, bytes = mesh_context_usage(ctx).live_bytes;
    if (fail_at)
        fault.fail_at = calls + fail_at;
    const MeshValue *inputs[] = {input};
    MeshPlan *plan = NULL;
    const MeshApiStatus status = mesh_plan_compile(ctx, graph, inputs, 1, NULL, &plan);
    const size_t allocations = fault.calls - calls;
    fault.fail_at = 0;
    if (fail_at) {
        assert(status == MESH_NOMEM && !plan);
    } else {
        assert(status == MESH_OK && plan);
        MeshBlob description = {0};
        assert(mesh_plan_explain(ctx, plan, &description) == MESH_OK);
        assert(strstr(description.data, "step=3 conversion=chain.d"));
        assert(!strstr(description.data, "chain.z"));
        mesh_blob_release(ctx, &description);
        check_run_allocation_failures(ctx, plan, input, &fault);
        MeshPlan *other = NULL;
        const size_t retained = mesh_context_usage(ctx).live_bytes;
        assert(mesh_plan_compile(ctx, graph, inputs, 1, NULL, &other) == MESH_OK && other != plan);
        /* Exercise both release orders. The survivor must still own its suffix. */
        if (operations == 2) {
            MeshPlan *swap = plan;
            plan = other;
            other = swap;
        }
        for (int run = 0; run < 3; ++run) {
            if (run == 1) {
                mesh_plan_release(plan);
                plan = other;
                assert(mesh_context_usage(ctx).live_bytes == retained);
            }
            MeshValue *results[3] = {0};
            MeshBlob output = {0};
            assert(mesh_plan_run(ctx, plan, inputs, 1, results, 3) == MESH_OK);
            assert(results[0] == input && results[1] == results[2]);
            assert(mesh_value_export(ctx, results[1], "application/octet-stream", NULL, 0, &output) == MESH_OK);
            assert(output.size == sizeof n && !memcmp(output.data, &n, sizeof n));
            mesh_blob_release(ctx, &output);
            for (size_t i = 0; i < 3; ++i)
                mesh_value_release(results[i]);
        }
        mesh_plan_release(plan);
    }
    assert(fault.live == live && mesh_context_usage(ctx).live_bytes == bytes);
    mesh_graph_release(graph);
    mesh_value_release(input);
    assert(mesh_context_destroy(ctx) == MESH_OK && !fault.live);
    return allocations;
}

/* Establish the complete direct cost with conversions disabled. The same
 * work cap must permit execution even when optional search is enabled. */
typedef struct {
    size_t assembly, work, retained, execution, cap;
} DirectCost;

static DirectCost direct_cost(const MeshFormatRegistration *format, const MeshOperationRegistration *op,
                              size_t depth, size_t inactive, size_t cap, MeshApiStatus expected)
{
    MeshConfig config = mesh_config_default();
    config.budget.max_conversion_depth = depth;
    config.budget.work_units = cap;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshFormatRegistration extra = *format;
    for (size_t i = 0; i < inactive; ++i) {
        char id[40];
        snprintf(id, sizeof id, "inactive.%zu", i);
        extra.format_id = id;
        assert(mesh_register_format(ctx, &extra) == MESH_OK);
    }
    extra.format_id = "example.indirect@1";
    assert(mesh_register_format(ctx, format) == MESH_OK);
    assert(mesh_register_format(ctx, &extra) == MESH_OK);
    assert(mesh_register_operation(ctx, op) == MESH_OK);
    MeshOperationRegistration alt = *op;
    alt.implementation_id = "example.indirect.v1";
    alt.input_format_ids = &extra.format_id;
    alt.probe = copy_probe;
    assert(mesh_register_operation(ctx, &alt) == MESH_OK);
    alt.registration_kind = MESH_REG_CONVERSION;
    alt.implementation_id = "example.bridge.v1";
    alt.operation_id = "convert.example";
    alt.input_format_ids = op->input_format_ids;
    alt.output_format_id = extra.format_id;
    alt.run = copy_run;
    assert(mesh_register_operation(ctx, &alt) == MESH_OK);

    const int64_t n = 17;
    MeshValue *input = NULL;
    assert(mesh_value_import(ctx, format->format_id, &n, sizeof n, &input) == MESH_OK);
    const MeshValue *inputs[] = {input};
    const MeshRequest request = {.operation_id = op->operation_id};
    const MeshAccounting imported = mesh_context_usage(ctx);
    MeshGraph *graph = NULL;
    MeshNodeId node;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &node) == MESH_OK);
    assert(mesh_graph_add(graph, &request, &node, 1, &node) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &node, 1) == MESH_OK);
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, inputs, 1, NULL, &plan) == expected);
    const MeshAccounting after = mesh_context_usage(ctx);
    DirectCost cost = {.assembly = before.charged_work - imported.charged_work,
                       .work = after.charged_work - before.charged_work,
                       .retained = after.live_bytes - before.live_bytes};
    if (expected == MESH_OK) {
        if (cap == SIZE_MAX) {
            MeshBlob explain = {0};
            size_t upper = 0;
            assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
            assert(strstr(explain.data, op->implementation_id));
            const char *work = strstr(explain.data, "work_upper=");
            assert(mesh_test_read_work_upper(work, &upper));
            cost.cap = after.charged_work + upper;
            mesh_blob_release(ctx, &explain);
        }
        MeshValue *result = NULL;
        const size_t prepared = mesh_context_usage(ctx).charged_work;
        assert(mesh_plan_run(ctx, plan, inputs, 1, &result, 1) == MESH_OK);
        cost.execution = mesh_context_usage(ctx).charged_work - prepared;
        mesh_value_release(result);
        mesh_plan_release(plan);
    } else {
        assert(!plan);
    }
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    assert(mesh_context_usage(ctx).charged_work <= cap);
    mesh_graph_release(graph);
    mesh_value_release(input);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return cost;
}

static void check_direct_budget(const MeshFormatRegistration *format, const MeshOperationRegistration *op)
{
    const DirectCost direct = direct_cost(format, op, 0, 0, SIZE_MAX, MESH_OK);
    const DirectCost search = direct_cost(format, op, 2, 0, SIZE_MAX, MESH_OK);
    const DirectCost extra = direct_cost(format, op, 2, 32, SIZE_MAX, MESH_OK);
    assert(search.work > direct.work && search.retained == direct.retained);
    assert(direct.assembly && direct.work && direct.execution);
    assert(extra.assembly == search.assembly && extra.execution == search.execution);
    assert(extra.work == search.work && extra.retained == search.retained);
    direct_cost(format, op, 2, 0, direct.cap - 1, MESH_BUDGET);
    direct_cost(format, op, 2, 0, direct.cap, MESH_OK);
    direct_cost(format, op, 2, 0, direct.cap + (search.work - direct.work) / 2, MESH_OK);
}

static MeshApiStatus tie_run(const void *user, MeshKernelScope *scope, const MeshNativeView *in,
                             size_t count, const MeshAttr *attrs, size_t attr_count, void *payload,
                             size_t capacity, size_t *written)
{
    MeshApiStatus status = double_run(NULL, scope, in, count, attrs, attr_count, payload, capacity, written);
    if (status == MESH_OK)
        ++*(size_t *)user;
    return status;
}

static void check_tied_routes(const MeshFormatRegistration *format, const MeshOperationRegistration *op,
                              bool reverse)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_register_format(ctx, format) == MESH_OK);
    MeshFormatRegistration alternatives[] = {*format, *format};
    alternatives[0].format_id = "example.tie.alpha@1";
    alternatives[1].format_id = "example.tie.omega@1";
    const char *source[] = {format->format_id};
    const char *targets[][1] = {{alternatives[0].format_id}, {alternatives[1].format_id}};
    const char *const conversions[] = {"example.tie.convert.a.v1", "example.tie.convert.z.v1"};
    const char *const consumers[] = {"example.tie.consume.z.v1", "example.tie.consume.a.v1"};
    const char *const direct[] = {"example.tie.direct.a.v1", "example.tie.direct.z.v1"};
    size_t calls[2][2] = {{0}};
    for (size_t index = 0; index < 2; ++index) {
        const size_t route = reverse ? 1 - index : index;
        assert(mesh_register_format(ctx, &alternatives[route]) == MESH_OK);
        MeshOperationRegistration registration = *op;
        registration.operation_id = "example.tie.direct";
        registration.implementation_id = direct[route];
        registration.user = &calls[0][route];
        registration.run = tie_run;
        assert(mesh_register_operation(ctx, &registration) == MESH_OK);

        registration.operation_id = "convert.example_tie";
        registration.implementation_id = conversions[route];
        registration.registration_kind = MESH_REG_CONVERSION;
        registration.input_format_ids = source;
        registration.output_format_id = alternatives[route].format_id;
        registration.user = NULL;
        registration.probe = copy_probe;
        registration.run = copy_run;
        assert(mesh_register_operation(ctx, &registration) == MESH_OK);

        registration.operation_id = "example.tie.converted";
        registration.implementation_id = consumers[route];
        registration.registration_kind = MESH_REG_PRIMITIVE;
        registration.input_format_ids = targets[route];
        registration.output_format_id = format->format_id;
        registration.user = &calls[1][route];
        registration.run = tie_run;
        assert(mesh_register_operation(ctx, &registration) == MESH_OK);
    }

    const int64_t value = -17, expected = -34;
    MeshValue *input = NULL;
    assert(mesh_value_import(ctx, format->format_id, &value, sizeof value, &input) == MESH_OK);
    const MeshValue *args[] = {input};
    const MeshRequest requests[] = {{.operation_id = "example.tie.direct"}, {.operation_id = "example.tie.converted"}};
    for (size_t converted = 0; converted < 2; ++converted) {
        MeshGraph *graph = NULL;
        MeshNodeId slot, root;
        assert(mesh_graph_create(ctx, &graph) == MESH_OK);
        assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
        assert(mesh_graph_add(graph, &requests[converted], &slot, 1, &root) == MESH_OK);
        assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
        for (size_t memory = 0; memory < 2; ++memory) {
            MeshPolicy policy = mesh_policy_default();
            policy.prefer_memory = memory != 0;
            MeshValue *result = NULL;
            MeshPlan *plan = NULL;
            MeshBlob explain = {0}, bytes = {0};
            assert(mesh_call(ctx, &requests[converted], args, 1, &policy, &result) == MESH_OK);
            assert(calls[converted][0] == 2 * memory + 1 && calls[converted][1] == 0);
            assert(mesh_value_export(ctx, result, "application/octet-stream", NULL, 0, &bytes) == MESH_OK);
            assert(bytes.size == sizeof expected && !memcmp(bytes.data, &expected, sizeof expected));
            mesh_blob_release(ctx, &bytes);
            mesh_value_release(result);
            assert(mesh_plan_compile(ctx, graph, args, 1, &policy, &plan) == MESH_OK);
            assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
            assert(strstr(explain.data, converted ? consumers[0] : direct[0]));
            assert(!strstr(explain.data, converted ? consumers[1] : direct[1]));
            if (converted) {
                assert(strstr(explain.data, conversions[0]));
                assert(!strstr(explain.data, conversions[1]));
            }
            assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
            assert(calls[converted][0] == 2 * memory + 2 && calls[converted][1] == 0);
            assert(mesh_value_export(ctx, result, "application/octet-stream", NULL, 0, &bytes) == MESH_OK);
            assert(bytes.size == sizeof expected && !memcmp(bytes.data, &expected, sizeof expected));
            mesh_blob_release(ctx, &bytes);
            mesh_blob_release(ctx, &explain);
            mesh_value_release(result);
            mesh_plan_release(plan);
        }
        mesh_graph_release(graph);
    }
    mesh_value_release(input);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_registry_descriptions(MeshContext *ctx, MeshContext *other,
                                        const MeshOperationRegistration *operation)
{
    MeshBlob description = {0};
    assert(mesh_registry_describe(ctx, operation->implementation_id, &description) == MESH_OK);
    assert(strstr(description.data, "example.double.v1 example.double example.scalar@1 -> example.scalar@1 exact"));
    assert(strstr(description.data, "status=extension-probe"));
    assert(strstr(description.data, "signature=\"scalar -> scalar\""));
    assert(strstr(description.data, "contract=\"Twice the input, checked against 2*x.\""));
    const MeshBlob saved = description;
    assert(mesh_registry_describe(other, operation->specialist_id, &description) == MESH_UNSUPPORTED);
    assert(description.data == saved.data && description.size == saved.size && description._owned == saved._owned);
    mesh_blob_release(ctx, &description);

    static char large_documentation[1024];
    memset(large_documentation, 'x', sizeof large_documentation - 1);
    large_documentation[0] = '"';
    large_documentation[1] = '\n';
    large_documentation[2] = '\\';
    large_documentation[sizeof large_documentation - 1] = '\0';
    MeshOperationRegistration long_description = *operation;
    long_description.implementation_id = "example.double.documented.v1";
    long_description.documentation = large_documentation;
    assert(mesh_register_operation(ctx, &long_description) == MESH_OK);
    assert(mesh_registry_describe(ctx, long_description.implementation_id, &description) == MESH_OK);
    assert(description.size > sizeof large_documentation);
    assert(strstr(description.data, "contract=\"\\\"\\u000a\\\\x"));
    assert(strchr(description.data, '\n') == (const char *)description.data + description.size - 1);
    mesh_blob_release(ctx, &description);

    assert(mesh_registry_describe(ctx, "S01.affine.compose.v1", &description) == MESH_OK);
    assert(strstr(description.data, "status=available contract=\"outer(c,d), inner(a,b)"));
    mesh_blob_release(ctx, &description);

    const int rounding = fegetround();
    if (rounding != -1 && fesetround(FE_UPWARD) == 0) {
        assert(mesh_registry_describe(ctx, "S02", &description) == MESH_OK);
        assert(strstr(description.data, "status=unavailable reason=fp-environment"));
        mesh_blob_release(ctx, &description);
        assert(mesh_registry_describe(ctx, "S01.affine.compose.v1", &description) == MESH_OK);
        assert(strstr(description.data, "status=available"));
        mesh_blob_release(ctx, &description);
        assert(fesetround(rounding) == 0);
    }
}

static size_t registry_allocation_case(size_t fail_on, size_t output_cap)
{
    Fault fault = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&fault, fault_alloc, fault_realloc, fault_free};
    config.budget.output_bytes = output_cap;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const MeshAccounting before = mesh_context_usage(ctx);
    const size_t calls_before = fault.calls;
    fault.fail_at = fail_on ? fault.calls + fail_on : SIZE_MAX;
    MeshBlob description = {0};
    const MeshApiStatus status = mesh_registry_describe(ctx, "S01", &description);
    const size_t calls = fault.calls - calls_before;
    if (fail_on || !output_cap) {
        assert(status == (fail_on ? MESH_NOMEM : MESH_BUDGET));
        assert(!description.data && !description._owned);
        assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    } else {
        assert(status == MESH_OK && description.size);
        mesh_blob_release(ctx, &description);
    }
    assert(mesh_context_usage(ctx).charged_work > before.charged_work);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    assert(mesh_context_destroy(ctx) == MESH_OK && fault.live == 0);
    return calls;
}

/* Return a match even on failure to exercise the host's sticky guard. */
static MeshProbe metered_double(const void *user, const MeshMeta *const *inputs, size_t count,
                                const MeshAttr *attrs, size_t attr_count, const MeshPolicy *policy,
                                MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    const int mode = *(const int *)user;
    (void)mesh_meta_charge_v2(writer, mode == 2 ? SIZE_MAX : 3);
    if (mode == 3)
        return MESH_PROBE_INCOMPATIBLE;
    MeshProbe result = double_probe(user, inputs, count, attrs, attr_count, policy, writer, envelope);
    if (mode == 4 && result == MESH_PROBE_MATCH)
        ++envelope->work_upper;
    if (mode == 5 && result == MESH_PROBE_MATCH)
        envelope->work_upper = SIZE_MAX / 2 + 1;
    return result;
}

/* A limit of one buys only the framework's entry. Deliberately ignore a
 * rejected body debit so a later successful probe cannot conceal it. */
static MeshProbe minimal_probe(const void *user, const void *typed, size_t size,
                               MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    const size_t *limits = user;
    if (limits[0])
        (void)mesh_meta_charge_v2(writer, limits[0]);
    MeshProbe probe = import_probe(NULL, typed, size, writer, envelope);
    if (probe == MESH_PROBE_MATCH)
        envelope->work_upper = limits[1];
    return probe;
}

/* A callback that ignores a scope failure must not accidentally publish
 * a result. The outstanding scratch allocation belongs to scope cleanup. */
static MeshApiStatus scratch_run(const void *user, MeshKernelScope *scope, const void *typed,
                                 size_t size, void *payload, size_t capacity, size_t *written)
{
    const unsigned mode = *(const unsigned *)user;
    void *scratch = NULL;
    assert(mesh_scope_alloc(scope, sizeof(uint64_t), &scratch) == MESH_OK);
    assert(scratch && (uintptr_t)scratch % _Alignof(uint64_t) == 0);
    if (!mode)
        return import_run(NULL, scope, typed, size, payload, capacity, written);

    void *marker = scratch;
    if (mode == 1)
        assert(mesh_scope_alloc(scope, 0, &marker) == MESH_INVALID);
    else if (mode == 2)
        mesh_scope_free(scope, payload);
    else if (mode == 3)
        assert(mesh_scope_alloc(scope, 1, NULL) == MESH_INVALID);
    else
        assert(mesh_scope_alloc(scope, SIZE_MAX, &marker) == MESH_BUDGET);
    const MeshApiStatus first = mode == 4 ? MESH_BUDGET : MESH_INVALID;
    mesh_scope_free(scope, scratch);
    assert(mesh_scope_alloc(scope, SIZE_MAX, &marker) == first && marker == scratch);
    assert(mesh_scope_charge(scope, 1) == first);
    *written = capacity;
    return MESH_OK;
}

static void test_scratch_cleanup(MeshFormatRegistration format, const MeshContextConfigV2 *config)
{
    MeshContext *ctx = NULL;
    unsigned mode = 0;
    format.user = &mode;
    format.import_run = scratch_run;
    if (config) {
        const MeshCallbackContractV2 contract = {2, MESH_PROBE_FIXED_V2, 5};
        format.probe_work_upper = 0;
        assert(mesh_context_create_v2(config, &ctx) == MESH_OK);
        assert(mesh_register_format_v2(ctx, &format, &contract) == MESH_OK);
    } else {
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        assert(mesh_register_format(ctx, &format) == MESH_OK);
    }
    const int64_t n = 17;
    MeshValue *original = NULL;
    assert(mesh_value_import(ctx, format.format_id, &n, sizeof n, &original) == MESH_OK);
    const size_t baseline = mesh_context_usage(ctx).live_bytes;
    MeshValue *slot = original;
    for (mode = 1; mode <= 4; ++mode) {
        const MeshApiStatus status = mesh_value_import(ctx, format.format_id, &n, sizeof n, &slot);
        assert(status == (mode == 4 ? MESH_BUDGET : MESH_INVALID));
        assert(slot == original && mesh_context_usage(ctx).live_bytes == baseline);
        if (config)
            assert(!mesh_context_work_diagnostic_v2(ctx).reserved_work);
    }
    mode = 0;
    assert(mesh_value_import(ctx, format.format_id, &n, sizeof n, &slot) == MESH_OK);
    mesh_value_release(slot);
    mesh_value_release(original);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void test_minimal_callback(MeshFormatRegistration format, const MeshContextConfigV2 *config)
{
    const MeshCallbackContractV2 contract = {2, MESH_PROBE_METERED_V2, 1};
    size_t limits[] = {0, 4};
    format.user = limits;
    format.import_probe = minimal_probe;
    format.probe_work_upper = 0;
    MeshContext *ctx = NULL;
    assert(mesh_context_create_v2(config, &ctx) == MESH_OK);
    assert(mesh_register_format_v2(ctx, &format, &contract) == MESH_OK);
    const int64_t n = 17;
    const size_t live = mesh_context_usage(ctx).live_bytes;
    for (size_t i = 0; i < 4; ++i) {
        /* Import and validation each consume an entry and one body unit. */
        limits[0] = i == 1;
        limits[1] = i == 2 ? 3 : 4;
        MeshValue *value = NULL;
        MeshApiStatus status = mesh_value_import(ctx, format.format_id, &n, sizeof n, &value);
        MeshWorkDiagnosticV2 d = mesh_context_work_diagnostic_v2(ctx);
        if (i == 1 || i == 2) {
            assert(status == MESH_INTERNAL && d.broken_proof && !value);
            assert(d.requested == 1 && !d.remaining);
        } else {
            assert(status == MESH_OK && value && !d.broken_proof);
            mesh_value_release(value);
        }
        assert(!d.reserved_work && mesh_context_usage(ctx).live_bytes == live);
    }
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

/* A built-in selector can have a different name from its stored result. */
static void check_reserved_selectors(MeshContext *ctx, MeshFormatRegistration format,
                                     const MeshCallbackContractV2 *contract)
{
    static const char *const reserved[] = {
        "function.cp@1", "function.dense_constant_certified@1", "function.dense_product_certified@1",
        "linear.csc@1", "linear.dense_diagonal_certified@1"
    };
    const size_t live = mesh_context_usage(ctx).live_bytes;
    for (size_t i = 0; i < sizeof reserved / sizeof reserved[0]; ++i) {
        format.format_id = reserved[i];
        MeshApiStatus status = contract ? mesh_register_format_v2(ctx, &format, contract)
                                        : mesh_register_format(ctx, &format);
        assert(status == MESH_INVALID);
        assert(mesh_context_usage(ctx).live_bytes == live);
    }
}

static void test_v2_callbacks(MeshFormatRegistration format, MeshOperationRegistration op)
{
    const MeshCallbackContractV2 fixed = {2, MESH_PROBE_FIXED_V2, 17};
    const MeshCallbackContractV2 metered = {2, MESH_PROBE_METERED_V2, 4};
    format.probe_work_upper = op.probe_work_upper = 0;
    int mode = 0;
    op.user = &mode;
    op.probe = metered_double;
    for (size_t i = 0; i < 2; ++i) {
        MeshContext *ctx = NULL;
        const MeshContextConfigV2 config = {
            MESH_CONTEXT_CONFIG_V2_VERSION, mesh_config_default(), MESH_WORK_MODEL_V2,
            i ? MESH_WORK_INCREMENTAL : MESH_WORK_GUARANTEED, 1000000
        };
        test_scratch_cleanup(format, &config);
        test_minimal_callback(format, &config);
        assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
        assert(mesh_register_format(ctx, &format) == MESH_UNSUPPORTED);
        assert(mesh_register_format_v2(ctx, &format, NULL) == MESH_INVALID);
        assert(mesh_register_format_v2(ctx, &format, &fixed) == MESH_OK);
        assert(mesh_register_operation(ctx, &op) == MESH_UNSUPPORTED);
        assert(mesh_register_operation_v2(ctx, &op, &metered) == MESH_OK);
        MeshValue *value = NULL;
        const int64_t n = 17;
        assert(mesh_value_import(ctx, format.format_id, &n, sizeof n, &value) == MESH_OK);
        assert(mesh_context_work_diagnostic_v2(ctx).opaque_work == fixed.probe_limit);
        const MeshValue *args[] = {value};
        const MeshRequest request = {.operation_id = op.operation_id};
        const size_t live = mesh_context_usage(ctx).live_bytes;
        for (mode = 0; mode <= 2; ++mode) {
            MeshValue *result = value;
            const MeshApiStatus status =
                mesh_call_specialist(ctx, op.implementation_id, &request, args, 1, NULL, &result);
            if (!mode) {
                assert(status == MESH_OK && result != value);
                mesh_value_release(result);
            } else {
                assert(status == (mode == 1 ? MESH_RANGE : MESH_INTERNAL) && result == value);
            }
            const MeshWorkDiagnosticV2 d = mesh_context_work_diagnostic_v2(ctx);
            assert(!d.reserved_work && d.issued_work == d.released_work + d.scoped_work);
            assert(mesh_context_usage(ctx).live_bytes == live);
        }
        mode = 6;
        MeshValue *marker = value;
        assert(mesh_call_specialist(ctx, op.implementation_id, &request, args, 1, NULL, &marker)
               == MESH_INTERNAL);
        const MeshWorkDiagnosticV2 overrun = mesh_context_work_diagnostic_v2(ctx);
        assert(overrun.broken_proof && !overrun.reserved_work && marker == value);
        assert(overrun.requested == SIZE_MAX && overrun.remaining < overrun.requested);
        assert(mesh_register_operation_v2(ctx, &op, NULL) == MESH_INVALID);
        const MeshWorkDiagnosticV2 invalid = mesh_context_work_diagnostic_v2(ctx);
        assert(!invalid.broken_proof && invalid.code == MESH_INVALID && !invalid.charged_delta);
        assert(mesh_register_format(ctx, &format) == MESH_UNSUPPORTED);
        assert(mesh_context_work_diagnostic_v2(ctx).code == MESH_UNSUPPORTED);
        assert(mesh_context_usage(ctx).live_bytes == live);
        mode = 0;
        MeshGraph *graph = NULL;
        MeshPlan *plan = NULL;
        MeshNodeId slot, root;
        assert(mesh_graph_create(ctx, &graph) == MESH_OK);
        assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
        assert(mesh_graph_add(graph, &request, &slot, 1, &root) == MESH_OK);
        const MeshNodeId roots[] = {slot, root, root};
        assert(mesh_graph_set_outputs(graph, roots, 3) == MESH_OK);
        assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
        check_reserved_selectors(ctx, format, &fixed);
        const MeshAccounting prepared = mesh_context_usage(ctx);
        MeshValue *outputs[] = {NULL, value, NULL};
        for (mode = 2; mode <= 4; ++mode) {
            const MeshApiStatus expected = mode == 2 ? MESH_INTERNAL : MESH_STALE_PLAN;
            assert(mesh_plan_run(ctx, plan, args, 1, outputs, 3) == expected);
            assert(!outputs[0] && outputs[1] == value && !outputs[2]);
            const MeshWorkDiagnosticV2 d = mesh_context_work_diagnostic_v2(ctx);
            assert(d.charged_delta && !d.reserved_work && d.node == root);
            assert(mesh_context_usage(ctx).live_bytes == prepared.live_bytes);
            assert(mesh_context_usage(ctx).emitted_bytes == prepared.emitted_bytes);
        }
        mode = 0;
        assert(mesh_plan_run(ctx, plan, args, 1, outputs, 3) == MESH_OK);
        assert(outputs[0] == value && outputs[1] != value && outputs[1] == outputs[2]);
        for (size_t j = 0; j < 3; ++j)
            mesh_value_release(outputs[j]);
        mesh_plan_release(plan);
        /* Both callback phases are finite. Their sum cannot be represented.
         * Incremental planning may admit the first step without promising
         * capacity for either indivisible callback. */
        MeshNodeId next;
        assert(mesh_graph_add(graph, &request, &root, 1, &next) == MESH_OK);
        assert(mesh_graph_set_outputs(graph, &next, 1) == MESH_OK);
        mode = 5;
        plan = NULL;
        MeshApiStatus compiled = mesh_plan_compile(ctx, graph, args, 1, NULL, &plan);
        if (i) {
            assert(compiled == MESH_OK);
            MeshBlob explain = {0};
            assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
            assert(strstr(explain.data, "D=overflow U=overflow"));
            mesh_blob_release(ctx, &explain);
            assert(mesh_plan_run(ctx, plan, args, 1, &marker, 1) == MESH_BUDGET);
            assert(marker == value && !mesh_context_work_diagnostic_v2(ctx).reserved_work);
            mesh_plan_release(plan);
        } else {
            assert(compiled == MESH_BUDGET && !plan);
        }
        mesh_graph_release(graph);
        assert(mesh_context_usage(ctx).live_bytes == live);
        mesh_value_release(value);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static MeshProbe large_step(const void *user, const MeshMeta *const *inputs, size_t count,
                            const MeshAttr *attrs, size_t attr_count, const MeshPolicy *policy,
                            MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    MeshProbe result = copy_probe(user, inputs, count, attrs, attr_count, policy, writer, envelope);
    if (result == MESH_PROBE_MATCH)
        envelope->work_upper = SIZE_MAX / 2 + 1;
    return result;
}

/* Both conversions can reserve their own finite allowance in turn. Their
 * combined upper bound is unrepresentable even in a fresh context. */
static void conversion_overflow(MeshFormatRegistration format, MeshOperationRegistration op)
{
    const MeshCallbackContractV2 fixed = {2, MESH_PROBE_FIXED_V2, 16};
    const char *ids[] = {format.format_id, "example.middle@1", "example.ready@1"};
    format.probe_work_upper = op.probe_work_upper = 0;
    op.probe = large_step;
    op.run = copy_run;
    for (size_t i = 0; i < 2; ++i) {
        MeshContextConfigV2 config = {MESH_CONTEXT_CONFIG_V2_VERSION, mesh_config_default(),
            MESH_WORK_MODEL_V2, i ? MESH_WORK_INCREMENTAL : MESH_WORK_GUARANTEED, SIZE_MAX};
        config.config.budget.max_conversion_depth = 2;
        MeshContext *ctx = NULL;
        assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
        for (size_t j = 0; j < 3; ++j) {
            format.format_id = ids[j];
            assert(mesh_register_format_v2(ctx, &format, &fixed) == MESH_OK);
        }
        op.registration_kind = MESH_REG_CONVERSION;
        for (size_t j = 0; j < 2; ++j) {
            op.input_format_ids = &ids[j];
            op.output_format_id = ids[j + 1];
            op.operation_id = j ? "convert.last" : "convert.first";
            op.implementation_id = j ? "example.last.v1" : "example.first.v1";
            assert(mesh_register_operation_v2(ctx, &op, &fixed) == MESH_OK);
        }
        op.registration_kind = MESH_REG_PRIMITIVE;
        op.operation_id = "example.finish";
        op.implementation_id = "example.finish.v1";
        op.input_format_ids = &ids[2];
        op.output_format_id = ids[0];
        assert(mesh_register_operation_v2(ctx, &op, &fixed) == MESH_OK);
        MeshValue *input = NULL;
        const int64_t n = 23;
        assert(mesh_value_import(ctx, ids[0], &n, sizeof n, &input) == MESH_OK);
        const MeshValue *args[] = {input};
        const MeshRequest request = {.operation_id = op.operation_id};
        MeshValue *output = input;
        MeshApiStatus status = mesh_call(ctx, &request, args, 1, NULL, &output);
        if (i) {
            assert(status == MESH_OK && output != input);
            MeshBlob result = {0};
            assert(mesh_value_export(ctx, output, "application/octet-stream", NULL, 0, &result) == MESH_OK);
            assert(result.size == sizeof n && !memcmp(result.data, &n, sizeof n));
            mesh_blob_release(ctx, &result);
            mesh_value_release(output);
        } else {
            assert(status == MESH_BUDGET && output == input);
        }
        mesh_value_release(input);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

int main(void)
{
    MeshContext *ctx = NULL, *other = NULL;
    MeshValue *input = NULL, *result = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, node;
    int fail = 0;
    MeshFormatRegistration format = {.api_version = MESH_API_VERSION,
                                     .format_id = "example.scalar@1",
                                     .semantic_kind = "scalar",
                                     .native_input_size = sizeof(int64_t),
                                     .probe_work_upper = 100,
                                     .import_probe = import_probe,
                                     .import_run = import_run,
                                     .validate = validate,
                                     .documentation = "Bounded signed scalar."};
    const char *formats[] = {"example.scalar@1"};
    MeshOperationRegistration op = {.api_version = MESH_API_VERSION,
                                    .registration_kind = MESH_REG_PRIMITIVE,
                                    .specialist_id = "example.double",
                                    .implementation_id = "example.double.v1",
                                    .operation_id = "example.double",
                                    .input_format_ids = formats,
                                    .input_count = 1,
                                    .output_format_id = "example.scalar@1",
                                    .probe_work_upper = 100,
                                    .guarantee = MESH_PRECISION_EXACT,
                                    .user = &fail,
                                    .probe = double_probe,
                                    .run = double_run,
                                    .signature = "scalar -> scalar",
                                    .documentation = "Twice the input, checked against 2*x."};
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_context_create(NULL, &other) == MESH_OK);
    test_scratch_cleanup(format, NULL);
    test_v2_callbacks(format, op);
    conversion_overflow(format, op);
    assert(mesh_register_format(ctx, &format) == MESH_OK);
    assert(mesh_register_format(ctx, &format) != MESH_OK);
    assert(mesh_register_operation(ctx, &op) == MESH_OK);
    assert(mesh_register_operation(ctx, &op) != MESH_OK);
    const size_t builtins = mesh_registry_specialist_count(other);
    assert(mesh_registry_specialist_count(ctx) == builtins + 1);
    assert(!strcmp(mesh_registry_specialist_id(ctx, builtins), "example.double"));
    MeshOperationRegistration clash = op;
    clash.implementation_id = "S15";
    assert(mesh_register_operation(ctx, &clash) == MESH_INVALID);
    clash.implementation_id = "example.different.v1";
    clash.specialist_id = "example.double.v1";
    assert(mesh_register_operation(ctx, &clash) == MESH_INVALID);
    int64_t n = 17;
    assert(mesh_value_import(other, format.format_id, &n, sizeof n, &input) == MESH_UNSUPPORTED);
    assert(input == NULL);
    int64_t too_large = 1000001;
    assert(mesh_value_import(ctx, format.format_id, &too_large, sizeof too_large, &input) != MESH_OK);
    assert(input == NULL);
    assert(mesh_value_import(ctx, format.format_id, &n, sizeof n, &input) == MESH_OK);
    MeshRequest request = {.operation_id = "example.double"};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, &request, &slot, 1, &node) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &node, 1) == MESH_OK);
    const MeshValue *args[] = {input};
    assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
    check_reserved_selectors(ctx, format, NULL);
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, result, "application/octet-stream", NULL, 0, &blob) == MESH_OK);
    int64_t actual = 0;
    assert(blob.size == sizeof actual);
    memcpy(&actual, blob.data, sizeof actual);
    assert(actual == n * 2);
    mesh_blob_release(ctx, &blob);
    mesh_value_release(result);
    result = NULL;
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
    mesh_value_release(result);
    result = NULL;
    MeshAccounting before = mesh_context_usage(ctx);
    fail = 1;
    result = input; /* a failed call must leave an existing output untouched */
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_RANGE);
    assert(result == input);
    result = NULL;
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    fail = 0;
    MeshFormatRegistration second = format;
    second.format_id = "example.second@1";
    assert(mesh_register_format(ctx, &second) == MESH_OK);
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_STALE_PLAN);
    assert(result == NULL);

    MeshOperationRegistration convert = op;
    convert.registration_kind = MESH_REG_CONVERSION;
    convert.implementation_id = "example.copy.v1";
    convert.operation_id = "convert.example_copy";
    convert.output_format_id = second.format_id;
    convert.run = copy_run;
    assert(mesh_register_operation(ctx, &convert) == MESH_OK);
    assert(mesh_registry_specialist_count(ctx) == builtins + 1);
    const MeshRequest conversion = {.operation_id = "convert.example_copy"};
    MeshPolicy policy = mesh_policy_default();
    policy.result_format = second.format_id;
    assert(mesh_call_specialist(ctx, convert.implementation_id, &conversion, args, 1, &policy, &result) ==
           MESH_OK);
    MeshValueInfo converted;
    assert(mesh_value_describe(result, &converted) == MESH_OK &&
           !strcmp(converted.format_id, second.format_id));
    assert(mesh_value_export(ctx, result, "application/octet-stream", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == sizeof n && !memcmp(blob.data, &n, sizeof n));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(result);
    result = NULL;

    const char *converted_formats[] = {second.format_id};
    MeshOperationRegistration observe = op;
    observe.operation_id = "example.observe";
    observe.implementation_id = "example.observe.v1";
    observe.input_format_ids = converted_formats;
    observe.probe = copy_probe;
    observe.run = copy_run;
    assert(mesh_register_operation(ctx, &observe) == MESH_OK);
    const MeshRequest query = {.operation_id = observe.operation_id};
    assert(mesh_call_specialist(ctx, observe.implementation_id, &query, args, 1, NULL, &result) == MESH_NO_ROUTE);
    assert(!result);
    assert(mesh_call(ctx, &query, args, 1, NULL, &result) == MESH_OK);
    assert(mesh_value_export(ctx, result, "application/octet-stream", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == sizeof n && !memcmp(blob.data, &n, sizeof n));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(result);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    MeshOperationRegistration enclosed = op;
    enclosed.operation_id = "example.enclosed";
    enclosed.implementation_id = "example.enclosed.v1";
    enclosed.guarantee = MESH_PRECISION_ENCLOSED;
    enclosed.probe = unexpected_probe;
    assert(mesh_register_operation(ctx, &enclosed) == MESH_OK);
    const MeshRequest first = {.operation_id = enclosed.operation_id};
    MeshNodeId intermediate;
    graph = NULL;
    plan = NULL;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, &first, &slot, 1, &intermediate) == MESH_OK);
    assert(mesh_graph_add(graph, &request, &intermediate, 1, &node) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &node, 1) == MESH_OK);
    for (int relative = 0; relative < 2; ++relative) {
        MeshPolicy tolerance = mesh_policy_default();
        tolerance.precision = MESH_PRECISION_ENCLOSED;
        tolerance.use_abs_tolerance = !relative;
        tolerance.use_rel_tolerance = relative != 0;
        assert(mesh_plan_compile(ctx, graph, args, 1, &tolerance, &plan) == MESH_GUARANTEE);
        assert(!plan);
    }
    mesh_graph_release(graph);
    mesh_value_release(input);
    check_registry_descriptions(ctx, other, &op);
    assert(mesh_context_destroy(other) == MESH_OK);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    const size_t registry_allocations = registry_allocation_case(0, SIZE_MAX);
    assert(registry_allocations > 0);
    for (size_t i = 1; i <= registry_allocations; ++i)
        registry_allocation_case(i, SIZE_MAX);
    assert(registry_allocation_case(0, 0) == 0);
    const size_t allocations = allocation_case(SIZE_MAX, &format, &op);
    for (size_t i = 1; i <= allocations; ++i)
        allocation_case(i, &format, &op);
    frontier_case(1, 0, &format, &op);
    const size_t planning_allocations = frontier_case(2, 0, &format, &op);
    for (size_t i = 1; i <= planning_allocations; ++i)
        frontier_case(2, i, &format, &op);
    conversion_combinations(&format, &op, 1, 256, "incompatible_input");
    conversion_combinations(&format, &op, 2, 9, "search_limit");
    conversion_combinations(&format, &op, 2, 10, NULL);
    conversion_combinations(&format, &op, 4, 256, NULL);
    size_t deep_allocations = 0;
    for (size_t operations = 1; operations <= 2; ++operations) {
        const size_t count = deep_conversion_case(&format, &op, operations, 0);
        for (size_t i = 1; i <= count; ++i)
            deep_conversion_case(&format, &op, operations, i);
        deep_allocations += count;
    }
    check_direct_budget(&format, &op);
    check_tied_routes(&format, &op, false);
    check_tied_routes(&format, &op, true);
    check_ieee_operation_order();
    printf("Extension tests passed (%zu injected allocation failures).\n",
            allocations + planning_allocations + registry_allocations + deep_allocations);
    return 0;
}
