#include <mesh/adapters/vector.h>
#include <mesh/mesh_extension.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

#define STATUS(call, expected) do { \
    MeshApiStatus status = (call); \
    if (status != (expected)) { \
        fprintf(stderr, "%s:%d: %s returned %d, expected %d\n", \
                __FILE__, __LINE__, #call, (int)status, (int)(expected)); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static void check_numeric_and_budget(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    STATUS(mesh_context_create(&config, &ctx), MESH_OK);

    const uint64_t ids[] = {0, 1}, arities[] = {2, 2};
    const int64_t a[] = {1, 2, 3, 4}, b[] = {1, 1, 1, 1};
    const MeshCpI64Input x = {ids, arities, 2, 1, a, 4};
    const MeshCpI64Input y = {ids, arities, 2, 1, b, 4};
    MeshValue *left = NULL, *right = NULL, *dot = NULL;
    STATUS(mesh_vector_factors(ctx, &x, &left), MESH_OK);
    STATUS(mesh_vector_factors(ctx, &y, &right), MESH_OK);
    STATUS(mesh_vector_dot(ctx, left, right, NULL, &dot), MESH_OK);

    MeshValueInfo info;
    STATUS(mesh_value_describe(dot, &info), MESH_OK);
    CHECK(info.guarantee == MESH_PRECISION_EXACT);
    int64_t result = 0;
    STATUS(mesh_value_get_i64(ctx, dot, &result), MESH_OK);
    CHECK(result == (1 + 2) * (3 + 4));
    MeshAccounting usage = mesh_context_usage(ctx);
    CHECK(usage.emitted_bytes == sizeof result);
    result = -1;
    STATUS(mesh_value_get_i64(ctx, dot, &result), MESH_BUDGET);
    CHECK(result == -1);
    CHECK(mesh_context_diagnostic(ctx).code == MESH_BUDGET);
    CHECK(mesh_context_usage(ctx).emitted_bytes == usage.emitted_bytes);
    CHECK(mesh_context_usage(ctx).live_bytes == usage.live_bytes);

    STATUS(mesh_context_destroy(ctx), MESH_INVALID);
    STATUS(mesh_value_retain(dot), MESH_OK);
    mesh_value_release(dot);
    STATUS(mesh_value_describe(dot, &info), MESH_OK);
    mesh_value_release(dot);
    mesh_value_release(right);
    mesh_value_release(left);
    STATUS(mesh_context_destroy(ctx), MESH_OK);

    config.budget.work_units = 0;
    STATUS(mesh_context_create(&config, &ctx), MESH_OK);
    left = NULL;
    STATUS(mesh_vector_factors(ctx, &x, &left), MESH_BUDGET);
    CHECK(!left && mesh_context_usage(ctx).charged_work == 0);
    STATUS(mesh_context_destroy(ctx), MESH_OK);
}

static void check_enclosure(void)
{
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *output = NULL;
    const int64_t odd = INT64_C(9007199254740993);
    const MeshRequest request = {.operation_id = "convert.interval"};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    STATUS(mesh_context_create(NULL, &ctx), MESH_OK);
    STATUS(mesh_value_import(ctx, "scalar.i64@1", &odd, sizeof odd, &input), MESH_OK);
    const MeshValue *args[] = {input};
    STATUS(mesh_call_specialist(ctx, "S08.interval.i64.v1", &request, args, 1, &policy, &output), MESH_OK);
    MeshInterval interval;
    STATUS(mesh_value_get_interval(ctx, output, &interval), MESH_OK);
    CHECK(interval.lower == 0x1p53 && interval.upper == 0x1.0000000000001p53);
    mesh_value_release(output);
    mesh_value_release(input);
    STATUS(mesh_context_destroy(ctx), MESH_OK);
}

static const char format_id[] = "consumer.integer@1";
static const char specialist_id[] = "consumer.double";
static const char implementation_id[] = "consumer.double.v1";

static MeshProbe scalar_metadata(MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    const MeshValueInfo info = {
        .domain = MESH_DOMAIN_Z,
        .guarantee = MESH_PRECISION_EXACT,
        .coefficient_bits_upper = 64,
        .bounds_known = true,
        .logical_axis_count_known = true,
    };
    if (mesh_meta_set_info(writer, &info) != MESH_OK)
        return MESH_PROBE_ERROR;
    *envelope = (MeshEnvelope){.bounded = true, .work_upper = 2, .payload_upper = sizeof(int64_t)};
    return MESH_PROBE_MATCH;
}

static MeshProbe import_probe(const void *user, const void *typed, size_t size,
                              MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    (void)user;
    if (size != sizeof(int64_t))
        return MESH_PROBE_INCOMPATIBLE;
    int64_t n;
    memcpy(&n, typed, sizeof n);
    if (n < -100 || n > 100)
        return MESH_PROBE_INCOMPATIBLE;
    return scalar_metadata(writer, envelope);
}

static MeshApiStatus write_scalar(MeshKernelScope *scope, const void *input, void *payload,
                                  size_t size, size_t capacity, size_t *written)
{
    if (size != sizeof(int64_t) || size != capacity)
        return MESH_INVALID;
    MeshApiStatus status = mesh_scope_charge(scope, 1);
    if (status == MESH_OK) {
        memcpy(payload, input, size);
        *written = size;
    }
    return status;
}

static MeshApiStatus import_run(const void *user, MeshKernelScope *scope, const void *typed,
                                size_t size, void *payload, size_t capacity, size_t *written)
{
    (void)user;
    return write_scalar(scope, typed, payload, size, capacity, written);
}

static MeshApiStatus validate(const void *user, MeshKernelScope *scope, MeshNativeView value)
{
    (void)user;
    if (value.bytes != sizeof(int64_t))
        return MESH_INVALID;
    return mesh_scope_charge(scope, 1);
}

static MeshProbe double_probe(const void *user, const MeshMeta *const *inputs, size_t count,
                              const MeshAttr *attrs, size_t attr_count, const MeshPolicy *policy,
                              MeshMetaWriter *writer, MeshEnvelope *envelope)
{
    (void)user;
    (void)attrs;
    (void)policy;
    MeshValueInfo metadata;
    if (count != 1 || attr_count || mesh_meta_describe(inputs[0], &metadata) != MESH_OK ||
        strcmp(metadata.format_id, format_id) != 0)
        return MESH_PROBE_INCOMPATIBLE;
    return scalar_metadata(writer, envelope);
}

static MeshApiStatus double_run(const void *user, MeshKernelScope *scope, const MeshNativeView *inputs,
                                size_t count, const MeshAttr *attrs, size_t attr_count, void *payload,
                                size_t capacity, size_t *written)
{
    (void)user;
    (void)attrs;
    if (count != 1 || attr_count || inputs[0].bytes != sizeof(int64_t))
        return MESH_INVALID;
    int64_t n;
    memcpy(&n, inputs[0].data, sizeof n);
    if (n < -100 || n > 100)
        return MESH_RANGE;
    n *= 2;
    return write_scalar(scope, &n, payload, sizeof n, capacity, written);
}

static void check_extension_and_plan(void)
{
    MeshContext *ctx = NULL, *other = NULL;
    STATUS(mesh_context_create(NULL, &ctx), MESH_OK);
    STATUS(mesh_context_create(NULL, &other), MESH_OK);
    MeshFormatRegistration format = {
        .api_version = MESH_API_VERSION,
        .format_id = format_id,
        .semantic_kind = "scalar",
        .native_input_size = sizeof(int64_t),
        .probe_work_upper = 1,
        .import_probe = import_probe,
        .import_run = import_run,
        .validate = validate,
    };
    const char *formats[] = {format_id};
    const MeshOperationRegistration op = {
        .api_version = MESH_API_VERSION,
        .registration_kind = MESH_REG_PRIMITIVE,
        .specialist_id = specialist_id,
        .implementation_id = implementation_id,
        .operation_id = specialist_id,
        .input_format_ids = formats,
        .input_count = 1,
        .output_format_id = format_id,
        .probe_work_upper = 1,
        .guarantee = MESH_PRECISION_EXACT,
        .probe = double_probe,
        .run = double_run,
    };
    STATUS(mesh_register_format(ctx, &format), MESH_OK);
    STATUS(mesh_register_operation(ctx, &op), MESH_OK);
    STATUS(mesh_register_operation(ctx, &op), MESH_INVALID);

    size_t count = mesh_registry_specialist_count(ctx);
    CHECK(count == mesh_registry_specialist_count(other) + 1);
    CHECK(strcmp(mesh_registry_specialist_id(ctx, count - 1), specialist_id) == 0);
    MeshBlob blob = {0};
    STATUS(mesh_registry_describe(other, implementation_id, &blob), MESH_UNSUPPORTED);
    STATUS(mesh_registry_describe(ctx, implementation_id, &blob), MESH_OK);
    CHECK(strstr(blob.data, "consumer.double.v1 consumer.double "
                           "consumer.integer@1 -> consumer.integer@1 exact"));
    mesh_blob_release(ctx, &blob);
    CHECK(!blob.data && !blob.size && !blob._owned);
    STATUS(mesh_context_destroy(other), MESH_OK);

    const int64_t n = -17;
    MeshValue *input = NULL, *result = NULL;
    STATUS(mesh_value_import(ctx, format_id, &n, sizeof n, &input), MESH_OK);
    const MeshValue *args[] = {input};
    const MeshRequest request = {.operation_id = specialist_id};
    STATUS(mesh_call_specialist(ctx, implementation_id, &request, args, 1, NULL, &result), MESH_OK);
    STATUS(mesh_value_export(ctx, result, "application/octet-stream", NULL, 0, &blob), MESH_OK);
    CHECK(blob.size == sizeof n);
    int64_t decoded;
    memcpy(&decoded, blob.data, sizeof decoded);
    CHECK(decoded == -34);
    mesh_blob_release(ctx, &blob);
    mesh_value_release(result);

    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, node;
    STATUS(mesh_graph_create(ctx, &graph), MESH_OK);
    STATUS(mesh_graph_input(graph, 0, &slot), MESH_OK);
    STATUS(mesh_graph_add(graph, &request, &slot, 1, &node), MESH_OK);
    STATUS(mesh_graph_set_outputs(graph, &node, 1), MESH_OK);
    STATUS(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan), MESH_OK);
    mesh_graph_release(graph);
    CHECK(mesh_plan_output_count(plan) == 1);
    result = input;
    STATUS(mesh_plan_run(ctx, plan, args, 1, &result, 0), MESH_BUFFER_SMALL);
    CHECK(result == input);
    STATUS(mesh_plan_run(ctx, plan, args, 1, &result, 1), MESH_OK);
    mesh_value_release(result);

    format.format_id = "consumer.second@1";
    STATUS(mesh_register_format(ctx, &format), MESH_OK);
    result = input;
    STATUS(mesh_plan_run(ctx, plan, args, 1, &result, 1), MESH_STALE_PLAN);
    CHECK(result == input);
    mesh_value_release(input);
    STATUS(mesh_context_destroy(ctx), MESH_INVALID);
    mesh_plan_release(plan);
    STATUS(mesh_context_destroy(ctx), MESH_OK);
}

int main(void)
{
    check_numeric_and_budget();
    check_enclosure();
    check_extension_and_plan();
    puts("RC1 consumer passed numerical, registration, lifecycle, and budget checks");
    return EXIT_SUCCESS;
}
