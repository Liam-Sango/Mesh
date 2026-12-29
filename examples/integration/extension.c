/* Register a host scalar and a doubling operation in one v1 context.
 * Payloads here use the host's int64_t layout and must stay local. */
#include "../common/example.h"
#include <mesh/mesh_extension.h>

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

static MeshApiStatus double_run(const void *user, MeshKernelScope *scope, const MeshNativeView *inputs,
                                size_t count, const MeshAttr *attrs, size_t attr_count, void *payload,
                                size_t capacity, size_t *written)
{
    (void)attrs;
    (void)attr_count;
    if (count != 1 || inputs[0].bytes != sizeof(int64_t) || capacity < sizeof(int64_t))
        return MESH_INVALID;
    (void)user;
    MeshApiStatus status = mesh_scope_charge(scope, 2);
    if (status != MESH_OK)
        return status;
    int64_t n;
    memcpy(&n, inputs[0].data, sizeof n);
    if (n < -1000000 || n > 1000000)
        return MESH_RANGE;
    n *= 2;
    memcpy(payload, &n, sizeof n);
    *written = sizeof n;
    return MESH_OK;
}

int main(void)
{
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *result = NULL;
    MeshBlob blob = {0};
    MeshApiStatus status;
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
                                    .probe = double_probe,
                                    .run = double_run,
                                    .signature = "scalar -> scalar",
                                    .documentation = "Twice the input, checked against 2*x."};
    EX_TRY(mesh_context_create(NULL, &ctx));
    /* The operation's input and output formats must already exist. */
    EX_TRY(mesh_register_format(ctx, &format));
    EX_TRY(mesh_register_operation(ctx, &op));
    const int64_t n = 21;
    EX_TRY(mesh_value_import(ctx, format.format_id, &n, sizeof n, &input));
    const MeshValue *args[] = {input};
    EX_TRY(example_call(ctx, op.operation_id, NULL, 0, args, 1, &result));
    EX_TRY(mesh_value_export(ctx, result, "application/octet-stream", NULL, 0, &blob));
    int64_t answer;
    EX_CHECK(blob.size == sizeof answer);
    memcpy(&answer, blob.data, sizeof answer);
    EX_CHECK(answer == 42);
    printf("Host scalar doubled to %" PRId64 "\n", answer);
cleanup:
    mesh_blob_release(ctx, &blob);
    mesh_value_release(result);
    mesh_value_release(input);
    return example_finish(ctx, status);
}
