/* Registration copies identifiers and borrows callback data. A successful change advances the
 * generation so compiled plans cannot silently use old route assumptions. */
#include "registry/extension.h"
#include "api/native.h"
#include <mesh/mesh_extension.h>

#include <string.h>

enum { EXTENSION_FORMATS = 64, EXTENSION_ROUTES = 128, ID_CAPACITY = 40, KERNEL_OVERHEAD = 512 };

typedef struct {
    MeshFormatRegistration callbacks;
    char id[ID_CAPACITY], semantic_kind[ID_CAPACITY];
    MeshKind kind;
} Format;

typedef struct {
    MeshBuiltinRoute route;
    MeshOperationRegistration callbacks;
    char specialist[ID_CAPACITY], implementation[ID_CAPACITY], operation[ID_CAPACITY];
    const Format *format;
} Operation;

struct MeshExtensionRegistry {
    Format *formats[EXTENSION_FORMATS];
    Operation *operations[EXTENSION_ROUTES];
    const char *specialists[EXTENSION_ROUTES];
    size_t format_count, operation_count, specialist_count;
};

struct MeshMeta {
    const MeshMetadata *value;
};

struct MeshMetaWriter {
    MeshMetadata meta;
    bool wrote_info;
};

typedef union Scratch Scratch;
union Scratch {
    max_align_t alignment;
    struct {
        Scratch *next;
        size_t bytes;
    } block;
};

struct MeshKernelScope {
    MeshContext *context;
    Scratch *first;
    size_t work_left, scratch_limit, scratch_live;
    MeshApiStatus failure;
};

static bool identifier(const char *id)
{
    if (!id)
        return false;
    for (size_t i = 0; i < ID_CAPACITY; ++i) {
        const unsigned char c = (unsigned char)id[i];
        if (c == 0)
            return i != 0;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
              c == '_' || c == '-' || c == '@'))
            return false;
    }
    return false;
}

static const Format *format_at(const MeshContext *ctx, MeshKind kind)
{
    if (!ctx || !ctx->extensions || !mesh_extension_kind(kind))
        return NULL;
    const size_t index = (size_t)kind - MESH_KIND_LIMIT;
    return index < ctx->extensions->format_count ? ctx->extensions->formats[index] : NULL;
}

static const Format *find_format(const MeshContext *ctx, const char *id)
{
    if (!ctx->extensions)
        return NULL;
    for (size_t i = 0; i < ctx->extensions->format_count; ++i)
        if (!strcmp(id, ctx->extensions->formats[i]->id))
            return ctx->extensions->formats[i];
    return NULL;
}

static MeshApiStatus ensure_registry(MeshContext *ctx)
{
    if (ctx->extensions)
        return MESH_OK;
    void *storage = NULL;
    MeshApiStatus status = mesh_api_charge(ctx, sizeof *ctx->extensions);
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, sizeof *ctx->extensions, &storage);
    if (status == MESH_OK) {
        ctx->extensions = storage;
        *ctx->extensions = (MeshExtensionRegistry){0};
    }
    return status;
}

static MeshApiStatus registration_result(MeshContext *ctx, MeshApiStatus status)
{
    return status == MESH_OK ? status : mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
}

MeshApiStatus mesh_register_format(MeshContext *ctx, const MeshFormatRegistration *registration)
{
    mesh_api_clear_diagnostic(ctx);
    if (!ctx || !registration || registration->api_version != MESH_API_VERSION ||
        !identifier(registration->format_id) || !identifier(registration->semantic_kind) ||
        !registration->import_probe || !registration->import_run || !registration->validate)
        return registration_result(ctx, MESH_INVALID);
    MeshApiStatus status = mesh_api_charge(ctx, ID_CAPACITY * (MESH_KIND_LIMIT + EXTENSION_FORMATS + 2));
    if (status != MESH_OK)
        return registration_result(ctx, status);
    for (MeshKind kind = 0; kind < MESH_KIND_LIMIT; ++kind) {
        const MeshMetadata builtin = mesh_api_metadata(kind, 0, 0, 0);
        if (builtin.info.format_id && !strcmp(builtin.info.format_id, registration->format_id))
            return registration_result(ctx, MESH_INVALID);
    }
    if (find_format(ctx, registration->format_id))
        return registration_result(ctx, MESH_INVALID);
    if (ctx->generation == UINT64_MAX ||
        (ctx->extensions && ctx->extensions->format_count == EXTENSION_FORMATS))
        return registration_result(ctx, MESH_BUDGET);
    void *storage = NULL;
    status = mesh_api_charge(ctx, sizeof(Format));
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, sizeof(Format), &storage);
    if (status == MESH_OK)
        status = ensure_registry(ctx);
    if (status != MESH_OK) {
        mesh_api_free(ctx, storage, sizeof(Format));
        return registration_result(ctx, status);
    }
    Format *format = storage;
    *format = (Format){.callbacks = *registration,
                       .kind = (MeshKind)(MESH_KIND_LIMIT + ctx->extensions->format_count)};
    strcpy(format->id, registration->format_id);
    strcpy(format->semantic_kind, registration->semantic_kind);
    format->callbacks.format_id = format->id;
    format->callbacks.semantic_kind = format->semantic_kind;
    ctx->extensions->formats[ctx->extensions->format_count++] = format;
    ++ctx->generation;
    return MESH_OK;
}

MeshApiStatus mesh_register_operation(MeshContext *ctx, const MeshOperationRegistration *registration)
{
    mesh_api_clear_diagnostic(ctx);
    if (!ctx || !registration || registration->api_version != MESH_API_VERSION ||
        !identifier(registration->specialist_id) || !identifier(registration->implementation_id) ||
        !identifier(registration->operation_id) || !identifier(registration->output_format_id) ||
        !strcmp(registration->specialist_id, registration->implementation_id) ||
        registration->input_count > MESH_API_INPUTS ||
        (registration->input_count && !registration->input_format_ids) || !registration->probe ||
        !registration->run || (unsigned)registration->guarantee > MESH_PRECISION_IEEE64 ||
        (unsigned)registration->registration_kind > MESH_REG_CONVERSION ||
        (registration->registration_kind == MESH_REG_CONVERSION &&
         (registration->input_count != 1 || strncmp(registration->operation_id, "convert.", 8))))
        return registration_result(ctx, MESH_INVALID);
    MeshApiStatus status = mesh_api_charge(ctx, ID_CAPACITY * (EXTENSION_FORMATS * 4 + 8));
    if (status != MESH_OK)
        return registration_result(ctx, status);
    const Format *output = find_format(ctx, registration->output_format_id);
    if (!output)
        return registration_result(ctx, MESH_UNSUPPORTED);
    MeshKind kinds[MESH_API_INPUTS] = {0};
    for (size_t i = 0; i < registration->input_count; ++i) {
        if (!identifier(registration->input_format_ids[i]))
            return registration_result(ctx, MESH_INVALID);
        const Format *input = find_format(ctx, registration->input_format_ids[i]);
        if (!input)
            return registration_result(ctx, MESH_UNSUPPORTED);
        kinds[i] = input->kind;
    }
    if (ctx->generation == UINT64_MAX || ctx->extensions->operation_count == EXTENSION_ROUTES)
        return registration_result(ctx, MESH_BUDGET);
    bool new_specialist = true;
    for (size_t i = 0;; ++i) {
        const MeshBuiltinRoute *route = mesh_api_context_route_at(ctx, i);
        if (!route)
            break;
        status = mesh_api_charge(ctx, ID_CAPACITY * 4);
        if (status != MESH_OK)
            return registration_result(ctx, status);
        if (!strcmp(route->implementation_id, registration->implementation_id) ||
            !strcmp(route->implementation_id, registration->specialist_id) ||
            !strcmp(route->specialist_id, registration->implementation_id))
            return registration_result(ctx, MESH_INVALID);
        if (!strcmp(route->specialist_id, registration->specialist_id))
            new_specialist = false;
    }
    void *storage = NULL;
    status = mesh_api_charge(ctx, sizeof(Operation));
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, sizeof(Operation), &storage);
    if (status != MESH_OK)
        return registration_result(ctx, status);
    Operation *operation = storage;
    *operation = (Operation){.callbacks = *registration, .format = output};
    strcpy(operation->specialist, registration->specialist_id);
    strcpy(operation->implementation, registration->implementation_id);
    strcpy(operation->operation, registration->operation_id);
    operation->callbacks.specialist_id = operation->specialist;
    operation->callbacks.implementation_id = operation->implementation;
    operation->callbacks.operation_id = operation->operation;
    operation->callbacks.input_format_ids = NULL;
    operation->callbacks.output_format_id = output->id;
    operation->route = (MeshBuiltinRoute){.specialist_id = operation->specialist,
                                          .implementation_id = operation->implementation,
                                          .operation_id = operation->operation,
                                          .input_count = registration->input_count,
                                          .output = output->kind,
                                          .guarantee = registration->guarantee};
    memcpy(operation->route.inputs, kinds, sizeof kinds);
    MeshExtensionRegistry *registry = ctx->extensions;
    registry->operations[registry->operation_count++] = operation;
    if (new_specialist)
        registry->specialists[registry->specialist_count++] = operation->specialist;
    ++ctx->generation;
    return MESH_OK;
}

const MeshBuiltinRoute *mesh_extension_route_at(const MeshContext *ctx, size_t index)
{
    if (!ctx || !ctx->extensions || index >= ctx->extensions->operation_count)
        return NULL;
    return &ctx->extensions->operations[index]->route;
}

bool mesh_extension_is_conversion(const MeshBuiltinRoute *route)
{
    const Operation *operation = (const Operation *)route;
    return operation->callbacks.registration_kind == MESH_REG_CONVERSION;
}

void mesh_extension_describe_route(const MeshBuiltinRoute *route, const char **signature,
                                   const char **documentation)
{
    const Operation *operation = (const Operation *)route;
    *signature = operation->callbacks.signature;
    *documentation = operation->callbacks.documentation;
}

const char *mesh_extension_format_id(const MeshContext *ctx, MeshKind kind)
{
    const Format *format = format_at(ctx, kind);
    return format ? format->id : NULL;
}

size_t mesh_extension_specialist_count(const MeshContext *ctx)
{
    return ctx->extensions ? ctx->extensions->specialist_count : 0;
}

const char *mesh_extension_specialist_id(const MeshContext *ctx, size_t index)
{
    return index < mesh_extension_specialist_count(ctx) ? ctx->extensions->specialists[index] : NULL;
}

void mesh_extension_clear(MeshContext *ctx)
{
    MeshExtensionRegistry *registry = ctx->extensions;
    if (!registry)
        return;
    for (size_t i = 0; i < registry->operation_count; ++i)
        mesh_api_free(ctx, registry->operations[i], sizeof(Operation));
    for (size_t i = 0; i < registry->format_count; ++i)
        mesh_api_free(ctx, registry->formats[i], sizeof(Format));
    mesh_api_free(ctx, registry, sizeof *registry);
    ctx->extensions = NULL;
}

MeshApiStatus mesh_meta_describe(const MeshMeta *meta, MeshValueInfo *out)
{
    if (!meta || !out)
        return MESH_INVALID;
    *out = meta->value->info;
    return MESH_OK;
}

MeshApiStatus mesh_meta_axis_group(const MeshMeta *meta, const char *space, size_t index,
                                   MeshAxisGroup *out)
{
    if (!meta || !space || !out || strcmp(space, "domain") || index || !meta->value->group_count)
        return MESH_INVALID;
    *out = meta->value->axis;
    return MESH_OK;
}

static size_t meta_tag(const char *key)
{
    if (!key || strncmp(key, "tag", 3) || key[3] < '0' || key[3] > '3' || key[4])
        return 4;
    return (size_t)(key[3] - '0');
}

MeshApiStatus mesh_meta_get_u64(const MeshMeta *meta, const char *key, uint64_t *out)
{
    const size_t tag = meta_tag(key);
    if (!meta || !out || tag >= 4)
        return MESH_INVALID;
    *out = meta->value->layout[tag];
    return MESH_OK;
}

MeshApiStatus mesh_meta_set_info(MeshMetaWriter *writer, const MeshValueInfo *info)
{
    if (!writer || !info || !info->bounds_known || (unsigned)info->domain > MESH_DOMAIN_IEEE64 ||
        (unsigned)info->guarantee > MESH_PRECISION_IEEE64 ||
        (info->domain == MESH_DOMAIN_INTERVAL) != (info->guarantee == MESH_PRECISION_ENCLOSED) ||
        (info->domain == MESH_DOMAIN_IEEE64) != (info->guarantee == MESH_PRECISION_IEEE64))
        return MESH_INVALID;
    const char *id = writer->meta.info.format_id;
    const char *semantics = writer->meta.info.semantic_kind;
    writer->meta.info = *info;
    writer->meta.info.format_id = id;
    writer->meta.info.semantic_kind = semantics;
    writer->wrote_info = true;
    return MESH_OK;
}

MeshApiStatus mesh_meta_add_axis_group(MeshMetaWriter *writer, const char *space, MeshAxisGroup group)
{
    if (!writer || !space || strcmp(space, "domain") || writer->meta.group_count || !group.count ||
        !group.arity || group.count - 1 > UINT64_MAX - group.id_base)
        return MESH_INVALID;
    writer->meta.axis = group;
    writer->meta.group_count = 1;
    return MESH_OK;
}

MeshApiStatus mesh_meta_set_u64(MeshMetaWriter *writer, const char *key, uint64_t value)
{
    const size_t tag = meta_tag(key);
    if (!writer || tag >= 4)
        return MESH_INVALID;
    if (value > SIZE_MAX)
        return MESH_RANGE;
    writer->meta.layout[tag] = (size_t)value;
    return MESH_OK;
}

MeshApiStatus mesh_scope_charge(MeshKernelScope *scope, size_t work)
{
    if (!scope)
        return MESH_INVALID;
    if (scope->failure != MESH_OK)
        return scope->failure;
    if (work > scope->work_left)
        return scope->failure = MESH_BUDGET;
    const MeshApiStatus status = mesh_api_charge(scope->context, work);
    if (status == MESH_OK)
        scope->work_left -= work;
    return scope->failure = status;
}

MeshApiStatus mesh_scope_alloc(MeshKernelScope *scope, size_t bytes, void **out)
{
    if (!scope || !out || !bytes)
        return MESH_INVALID;
    size_t actual;
    if (!mesh_api_add_size(bytes, sizeof(Scratch), &actual) ||
        actual > scope->scratch_limit - scope->scratch_live)
        return scope->failure = MESH_BUDGET;
    MeshApiStatus status = mesh_scope_charge(scope, actual);
    void *storage = NULL;
    if (status == MESH_OK)
        status = mesh_api_alloc(scope->context, actual, &storage);
    if (status != MESH_OK)
        return scope->failure = status;
    Scratch *slot = storage;
    slot->block.next = scope->first;
    slot->block.bytes = actual;
    scope->first = slot;
    scope->scratch_live += actual;
    *out = slot + 1;
    return MESH_OK;
}

void mesh_scope_free(MeshKernelScope *scope, void *ptr)
{
    if (!scope || !ptr)
        return;
    Scratch **link = &scope->first;
    while (*link) {
        if (mesh_scope_charge(scope, 1) != MESH_OK)
            return;
        Scratch *slot = *link;
        if ((void *)(slot + 1) == ptr) {
            *link = slot->block.next;
            scope->scratch_live -= slot->block.bytes;
            mesh_api_free(scope->context, slot, slot->block.bytes);
            return;
        }
        link = &slot->block.next;
    }
    scope->failure = MESH_INVALID;
}

static MeshMetaWriter writer_for(const Format *format)
{
    return (MeshMetaWriter){
        .meta = {.kind = format->kind,
                 .info = {.format_id = format->id, .semantic_kind = format->semantic_kind}}};
}

static MeshApiStatus finish_probe(MeshContext *ctx, MeshProbe result, MeshMetaWriter *writer,
                                  const MeshEnvelope *envelope, size_t runtime_probe_work,
                                  MeshMetadata *out, MeshApiBound *bound)
{
    if (result == MESH_PROBE_UNKNOWN || result == MESH_PROBE_INCOMPATIBLE)
        return MESH_NO_ROUTE;
    if (result != MESH_PROBE_MATCH || !writer->wrote_info || envelope->extra_metadata_upper ||
        !envelope->bounded)
        return MESH_INVALID;
    MeshMetadata meta = writer->meta;
    if (meta.group_count &&
        (!meta.info.logical_axis_count_known || meta.info.logical_axis_count != meta.axis.count))
        return MESH_INVALID;
    const size_t payload = envelope->payload_upper;
    meta.info.stored_bytes = payload;
    if (!mesh_api_add_size(sizeof(MeshValue), payload ? payload : 1, &meta.retained_bytes) ||
        !mesh_api_add_size(envelope->scratch_upper, meta.retained_bytes, &bound->live_bytes) ||
        !mesh_api_add_size(envelope->work_upper, payload ? payload : 1, &bound->work) ||
        !mesh_api_add_size(bound->work, KERNEL_OVERHEAD, &bound->work) ||
        !mesh_api_add_size(bound->work, runtime_probe_work, &bound->work))
        return MESH_BUDGET;
    const MeshApiStatus status = mesh_api_check_metadata(ctx, &meta);
    if (status == MESH_OK)
        *out = meta;
    return status;
}

static MeshNativeView native_view(const MeshValue *value, MeshMeta *meta)
{
    meta->value = &value->meta;
    return (MeshNativeView){value->data.native.payload, value->meta.info.stored_bytes, meta};
}

static MeshApiStatus execute(MeshContext *ctx, const Format *format, const Operation *operation,
                             const MeshValue *const *inputs, const MeshRequest *request, const void *input,
                             size_t input_size, const MeshMetadata *meta, const MeshApiBound *bound,
                             MeshValue **out)
{
    const size_t payload = meta->info.stored_bytes;
    const size_t reserve = bound->work - (operation ? operation->callbacks.probe_work_upper : 0);
    MeshApiStatus status = mesh_api_admit(ctx, reserve, bound->live_bytes);
    if (status == MESH_OK)
        status = mesh_api_begin_kernel(ctx, reserve);
    if (status != MESH_OK)
        return status;

    /* Execution and validation share one scope. Defer reclaiming outstanding scratch until both have
     * finished so validation cannot exceed the combined envelope. */
    MeshKernelScope scope = {.context = ctx,
                             .work_left = reserve - (payload ? payload : 1) - KERNEL_OVERHEAD,
                             .scratch_limit = bound->live_bytes - meta->retained_bytes};
    MeshValue *value = NULL;
    status = mesh_native_new(ctx, meta, payload, &value);
    size_t written = 0;
    if (status == MESH_OK && operation) {
        MeshNativeView views[MESH_API_INPUTS];
        MeshMeta metadata[MESH_API_INPUTS];
        for (size_t i = 0; i < operation->route.input_count; ++i)
            views[i] = native_view(inputs[i], &metadata[i]);
        status = operation->callbacks.run(operation->callbacks.user, &scope, views,
                                          operation->route.input_count, request->attrs, request->attr_count,
                                          value->data.native.payload, payload, &written);
    } else if (status == MESH_OK) {
        status = format->callbacks.import_run(format->callbacks.user, &scope, input, input_size,
                                              value->data.native.payload, payload, &written);
    }
    if (status == MESH_OK && (written != payload || scope.failure != MESH_OK))
        status = scope.failure != MESH_OK ? scope.failure : MESH_INVALID;
    if (status == MESH_OK) {
        MeshMeta actual;
        status = format->callbacks.validate(format->callbacks.user, &scope, native_view(value, &actual));
    }
    if (status == MESH_OK)
        status = scope.failure;
    while (scope.first) {
        Scratch *slot = scope.first;
        scope.first = slot->block.next;
        mesh_api_free(ctx, slot, slot->block.bytes);
    }
    mesh_api_end_kernel(ctx);
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

MeshApiStatus mesh_extension_import(MeshContext *ctx, const char *id, const void *input, size_t size,
                                    MeshValue **out)
{
    MeshExtensionRegistry *registry = ctx->extensions;
    if (!registry)
        return MESH_UNSUPPORTED;
    MeshApiStatus status = mesh_api_charge(ctx, registry->format_count * ID_CAPACITY);
    if (status != MESH_OK)
        return status;
    const Format *format = find_format(ctx, id);
    if (!format)
        return MESH_UNSUPPORTED;
    if (size != format->callbacks.native_input_size)
        return MESH_INVALID;
    status = mesh_api_charge(ctx, format->callbacks.probe_work_upper);
    if (status != MESH_OK)
        return status;
    MeshMetaWriter writer = writer_for(format);
    MeshEnvelope envelope = {0};
    const MeshProbe result =
        format->callbacks.import_probe(format->callbacks.user, input, size, &writer, &envelope);
    MeshMetadata meta;
    MeshApiBound bound;
    status = finish_probe(ctx, result, &writer, &envelope, 0, &meta, &bound);
    return status == MESH_OK ? execute(ctx, format, NULL, NULL, NULL, input, size, &meta, &bound, out)
                             : status;
}

MeshApiStatus mesh_extension_probe(MeshContext *ctx, const MeshBuiltinRoute *route,
                                   const MeshMetadata *const *inputs, const MeshRequest *request,
                                   const MeshPolicy *policy, MeshMetadata *output, MeshApiBound *bound)
{
    const Operation *operation = (const Operation *)route;
    if (route->guarantee == MESH_PRECISION_ENCLOSED &&
        (policy->use_abs_tolerance || policy->use_rel_tolerance))
        return MESH_GUARANTEE;
    const size_t cost = operation->callbacks.probe_work_upper;
    MeshApiStatus status = mesh_api_charge(ctx, cost);
    if (status != MESH_OK)
        return status;
    MeshMetaWriter writer = writer_for(operation->format);
    MeshEnvelope envelope = {0};
    MeshMeta metadata[MESH_API_INPUTS];
    const MeshMeta *refs[MESH_API_INPUTS];
    for (size_t i = 0; i < route->input_count; ++i) {
        if (inputs[i]->kind != route->inputs[i])
            return MESH_NO_ROUTE;
        metadata[i].value = inputs[i];
        refs[i] = &metadata[i];
    }
    const MeshProbe result =
        operation->callbacks.probe(operation->callbacks.user, refs, route->input_count, request->attrs,
                                   request->attr_count, policy, &writer, &envelope);
    if (result == MESH_PROBE_MATCH && writer.meta.info.guarantee != route->guarantee)
        return MESH_GUARANTEE;
    return finish_probe(ctx, result, &writer, &envelope, cost, output, bound);
}

MeshApiStatus mesh_extension_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                 const MeshValue *const *inputs, const MeshRequest *request,
                                 const MeshMetadata *output, const MeshApiBound *bound, MeshValue **out)
{
    const Operation *operation = (const Operation *)route;
    return execute(ctx, operation->format, operation, inputs, request, NULL, 0, output, bound, out);
}
