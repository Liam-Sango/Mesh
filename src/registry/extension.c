/* Registration copies identifiers and borrows callback data. A successful change advances the
 * generation so compiled plans cannot silently use old route assumptions. */
#include "registry/extension.h"
#include "api/native.h"
#include "core/execution.h"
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

/* Entries have stable addresses for values and compiled routes. Specialist
 * names borrow storage from the first operation registered under that ID. */
struct MeshExtensionRegistry {
    Format *formats[EXTENSION_FORMATS];
    Operation *operations[EXTENSION_ROUTES];
    const char *specialists[EXTENSION_ROUTES];
    size_t format_count, operation_count, specialist_count;
};

/* The extra declaration storage belongs only to v2 contexts. */
typedef struct {
    MeshExtensionRegistry registry;
    MeshProbePricingV2 formats[EXTENSION_FORMATS];
} RegistryV2;

/* The first member is the operation addressed by a compiled route. */
typedef struct {
    Operation operation;
    MeshProbePricingV2 pricing;
} OperationV2;

static size_t operation_bytes(const MeshContext *ctx)
{
    return mesh_api_v2(ctx) ? sizeof(OperationV2) : sizeof(Operation);
}

static size_t registry_bytes(const MeshContext *ctx)
{
    return mesh_api_v2(ctx) ? sizeof(RegistryV2) : sizeof(MeshExtensionRegistry);
}

struct MeshMeta {
    const MeshMetadata *value;
};

struct MeshMetaWriter {
    MeshMetadata meta;
    bool wrote_info;
    MeshContext *meter;
    size_t remaining;
    MeshApiStatus failure;
};

typedef union Scratch Scratch;
union Scratch {
    MeshMaxAlign alignment;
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

static bool identifier(MeshContext *ctx, const char *id, MeshApiStatus *status)
{
    if (!id)
        return false;
    for (size_t i = 0; i < ID_CAPACITY; ++i) {
        if (mesh_api_v2(ctx) && i % 4 == 0 && (*status = mesh_api_charge(ctx, 1)) != MESH_OK)
            return false;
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

static const Format *find_format(MeshContext *ctx, const char *id, MeshApiStatus *status)
{
    if (!ctx->extensions)
        return NULL;
    for (size_t i = 0; i < ctx->extensions->format_count; ++i) {
        if (mesh_api_v2(ctx) && (*status = mesh_api_charge(ctx, 2)) != MESH_OK)
            return NULL;
        if (!strcmp(id, ctx->extensions->formats[i]->id))
            return ctx->extensions->formats[i];
    }
    return NULL;
}

static MeshApiStatus ensure_registry(MeshContext *ctx)
{
    if (ctx->extensions)
        return MESH_OK;
    void *storage = NULL;
    const size_t bytes = registry_bytes(ctx);
    MeshApiStatus status = mesh_api_v2(ctx) ? MESH_OK : mesh_api_charge(ctx, bytes);
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, bytes, &storage);
    if (status == MESH_OK && mesh_api_v2(ctx))
        status = mesh_api_charge(ctx, mesh_api_byte_work(bytes));
    if (status == MESH_OK) {
        if (mesh_api_v2(ctx))
            *(RegistryV2 *)storage = (RegistryV2){0};
        else
            *(MeshExtensionRegistry *)storage = (MeshExtensionRegistry){0};
        ctx->extensions = storage;
    } else {
        mesh_api_free(ctx, storage, bytes);
    }
    return status;
}

static MeshApiStatus registration_result(MeshContext *ctx, MeshApiStatus status)
{
    return status == MESH_OK ? status : mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
}

static bool valid_contract(const MeshCallbackContractV2 *contract)
{
    return contract && contract->version == 2 && contract->probe_limit &&
           (contract->pricing == MESH_PROBE_FIXED_V2 || contract->pricing == MESH_PROBE_METERED_V2);
}

static MeshApiStatus register_format(MeshContext *ctx, const MeshFormatRegistration *registration,
                                     const MeshCallbackContractV2 *contract);

MeshApiStatus mesh_register_format(MeshContext *ctx, const MeshFormatRegistration *registration)
{
    if (mesh_api_v2(ctx)) {
        mesh_api_clear_diagnostic(ctx);
        return registration_result(ctx, MESH_UNSUPPORTED);
    }
    return register_format(ctx, registration, NULL);
}

MeshApiStatus mesh_register_format_v2(MeshContext *ctx, const MeshFormatRegistration *registration,
                                      const MeshCallbackContractV2 *contract)
{
    mesh_api_clear_diagnostic(ctx);
    if (!ctx || !mesh_api_v2(ctx) || !registration || registration->probe_work_upper ||
        !valid_contract(contract))
        return registration_result(ctx, MESH_INVALID);
    mesh_api_work_enter(ctx);
    MeshApiStatus status = mesh_api_charge(ctx, 1);
    if (status == MESH_OK)
        status = register_format(ctx, registration, contract);
    return mesh_api_work_leave(ctx, registration_result(ctx, status));
}

static MeshApiStatus register_format(MeshContext *ctx, const MeshFormatRegistration *registration,
                                     const MeshCallbackContractV2 *contract)
{
    mesh_api_clear_diagnostic(ctx);
    MeshApiStatus status = MESH_OK;
    if (!ctx || !registration || registration->api_version != MESH_API_VERSION ||
        !identifier(ctx, registration->format_id, &status) || !identifier(ctx, registration->semantic_kind, &status) ||
        !registration->import_probe || !registration->import_run || !registration->validate)
        return registration_result(ctx, status == MESH_OK ? MESH_INVALID : status);
    /* These selectors import into a different stored format. Scanning only
     * stored kinds would let an extension claim a name already handled by
     * the built-in importer, which always runs before extension callbacks. */
    static const char *const import_only[] = {
        "function.dense_constant_certified@1", "function.dense_product_certified@1",
        "linear.csc@1", "linear.dense_diagonal_certified@1"
    };
    const size_t selector_count = sizeof import_only / sizeof import_only[0];
    status = contract ? MESH_OK : mesh_api_charge(ctx, ID_CAPACITY *
                                                   (MESH_KIND_LIMIT + EXTENSION_FORMATS + 2 + selector_count));
    if (status != MESH_OK)
        return registration_result(ctx, status);
    for (MeshKind kind = 0; kind < MESH_KIND_LIMIT; ++kind) {
        if (contract && (status = mesh_api_charge(ctx, 1)) != MESH_OK)
            return registration_result(ctx, status);
        const MeshMetadata builtin = mesh_api_metadata(kind, 0, 0, 0);
        if (contract && builtin.info.format_id && (status = mesh_api_charge(ctx, 1)) != MESH_OK)
            return registration_result(ctx, status);
        if (builtin.info.format_id && !strcmp(builtin.info.format_id, registration->format_id))
            return registration_result(ctx, MESH_INVALID);
    }
    for (size_t i = 0; i < selector_count; ++i) {
        if (contract && (status = mesh_api_charge(ctx, 1)) != MESH_OK)
            return registration_result(ctx, status);
        if (!strcmp(import_only[i], registration->format_id))
            return registration_result(ctx, MESH_INVALID);
    }
    if (find_format(ctx, registration->format_id, &status) || status != MESH_OK)
        return registration_result(ctx, status == MESH_OK ? MESH_INVALID : status);
    if (ctx->generation == UINT64_MAX ||
        (ctx->extensions && ctx->extensions->format_count == EXTENSION_FORMATS))
        return registration_result(ctx, MESH_BUDGET);
    void *storage = NULL;
    if (!contract)
        status = mesh_api_charge(ctx, sizeof(Format));
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, sizeof(Format), &storage);
    if (status == MESH_OK && contract) {
        /* Include the eventual traversal in mesh_extension_clear. */
        const size_t work = mesh_api_byte_work(sizeof(Format)) + 1 +
                            mesh_api_byte_work(strlen(registration->format_id) + 1) +
                            mesh_api_byte_work(strlen(registration->semantic_kind) + 1);
        status = mesh_api_charge(ctx, work);
    }
    if (status == MESH_OK)
        status = ensure_registry(ctx);
    if (status != MESH_OK) {
        mesh_api_free(ctx, storage, sizeof(Format));
        return registration_result(ctx, status);
    }
    Format *format = storage;
    *format = (Format){.callbacks = *registration,
                       .kind = (MeshKind)(MESH_KIND_LIMIT + ctx->extensions->format_count)};
    memcpy(format->id, registration->format_id, strlen(registration->format_id) + 1);
    memcpy(format->semantic_kind, registration->semantic_kind, strlen(registration->semantic_kind) + 1);
    format->callbacks.format_id = format->id;
    format->callbacks.semantic_kind = format->semantic_kind;
    if (contract) {
        format->callbacks.probe_work_upper = contract->probe_limit;
        ((RegistryV2 *)ctx->extensions)->formats[ctx->extensions->format_count] = contract->pricing;
    }
    /* Publish the fully initialized entry and invalidate old plans only
     * after the last allocation and work debit can no longer fail. */
    ctx->extensions->formats[ctx->extensions->format_count++] = format;
    ++ctx->generation;
    return MESH_OK;
}

static MeshApiStatus register_operation(MeshContext *ctx, const MeshOperationRegistration *registration,
                                     const MeshCallbackContractV2 *contract);

MeshApiStatus mesh_register_operation(MeshContext *ctx, const MeshOperationRegistration *registration)
{
    if (mesh_api_v2(ctx)) {
        mesh_api_clear_diagnostic(ctx);
        return registration_result(ctx, MESH_UNSUPPORTED);
    }
    return register_operation(ctx, registration, NULL);
}

MeshApiStatus mesh_register_operation_v2(MeshContext *ctx, const MeshOperationRegistration *registration,
                                      const MeshCallbackContractV2 *contract)
{
    mesh_api_clear_diagnostic(ctx);
    if (!ctx || !mesh_api_v2(ctx) || !registration || registration->probe_work_upper ||
        !valid_contract(contract))
        return registration_result(ctx, MESH_INVALID);
    mesh_api_work_enter(ctx);
    MeshApiStatus status = mesh_api_charge(ctx, 1);
    if (status == MESH_OK)
        status = register_operation(ctx, registration, contract);
    return mesh_api_work_leave(ctx, registration_result(ctx, status));
}

static MeshApiStatus register_operation(MeshContext *ctx, const MeshOperationRegistration *registration,
                                     const MeshCallbackContractV2 *contract)
{
    mesh_api_clear_diagnostic(ctx);
    MeshApiStatus status = MESH_OK;
    if (!ctx || !registration || registration->api_version != MESH_API_VERSION ||
        !identifier(ctx, registration->specialist_id, &status) || !identifier(ctx, registration->implementation_id, &status) ||
        !identifier(ctx, registration->operation_id, &status) || !identifier(ctx, registration->output_format_id, &status) ||
        !strcmp(registration->specialist_id, registration->implementation_id) ||
        registration->input_count > MESH_API_INPUTS ||
        (registration->input_count && !registration->input_format_ids) || !registration->probe ||
        !registration->run || (unsigned)registration->guarantee > MESH_PRECISION_IEEE64 ||
        (unsigned)registration->registration_kind > MESH_REG_CONVERSION ||
        (registration->registration_kind == MESH_REG_CONVERSION &&
         (registration->input_count != 1 || strncmp(registration->operation_id, "convert.", 8))))
        return registration_result(ctx, status == MESH_OK ? MESH_INVALID : status);
    status = contract ? MESH_OK : mesh_api_charge(ctx, ID_CAPACITY * (EXTENSION_FORMATS * 4 + 8));
    if (status != MESH_OK)
        return registration_result(ctx, status);
    const Format *output = find_format(ctx, registration->output_format_id, &status);
    if (!output)
        return registration_result(ctx, status == MESH_OK ? MESH_UNSUPPORTED : status);
    MeshKind kinds[MESH_API_INPUTS] = {0};
    for (size_t i = 0; i < registration->input_count; ++i) {
        if (!identifier(ctx, registration->input_format_ids[i], &status))
            return registration_result(ctx, status == MESH_OK ? MESH_INVALID : status);
        const Format *input = find_format(ctx, registration->input_format_ids[i], &status);
        if (!input)
            return registration_result(ctx, status == MESH_OK ? MESH_UNSUPPORTED : status);
        kinds[i] = input->kind;
    }
    if (ctx->generation == UINT64_MAX || ctx->extensions->operation_count == EXTENSION_ROUTES)
        return registration_result(ctx, MESH_BUDGET);
    bool new_specialist = true;
    for (size_t i = 0;; ++i) {
        const MeshBuiltinRoute *route = mesh_api_context_route_at(ctx, i);
        if (!route)
            break;
        status = mesh_api_charge(ctx, contract ? 5 : ID_CAPACITY * 4);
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
    const size_t bytes = operation_bytes(ctx);
    if (!contract)
        status = mesh_api_charge(ctx, bytes);
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, bytes, &storage);
    if (status == MESH_OK && contract) {
        const size_t work = mesh_api_byte_work(sizeof(Operation)) + 1 +
                            mesh_api_byte_work(strlen(registration->specialist_id) + 1) +
                            mesh_api_byte_work(strlen(registration->implementation_id) + 1) +
                            mesh_api_byte_work(strlen(registration->operation_id) + 1) +
                            mesh_api_byte_work(sizeof kinds);
        status = mesh_api_charge(ctx, work);
    }
    if (status != MESH_OK) {
        mesh_api_free(ctx, storage, bytes);
        return registration_result(ctx, status);
    }
    Operation *operation = storage;
    *operation = (Operation){.callbacks = *registration, .format = output};
    memcpy(operation->specialist, registration->specialist_id, strlen(registration->specialist_id) + 1);
    memcpy(operation->implementation, registration->implementation_id, strlen(registration->implementation_id) + 1);
    memcpy(operation->operation, registration->operation_id, strlen(registration->operation_id) + 1);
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
    if (contract) {
        operation->callbacks.probe_work_upper = contract->probe_limit;
        ((OperationV2 *)storage)->pricing = contract->pricing;
    }
    /* The route and specialist index are committed together with the
     * generation. A rejected registration leaves existing plans usable. */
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
        mesh_api_free(ctx, registry->operations[i], operation_bytes(ctx));
    for (size_t i = 0; i < registry->format_count; ++i)
        mesh_api_free(ctx, registry->formats[i], sizeof(Format));
    mesh_api_free(ctx, registry, registry_bytes(ctx));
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
    if (!mesh_api_v2(scope->context) && work > scope->work_left)
        return scope->failure = MESH_BUDGET;
    const MeshApiStatus status = mesh_api_charge(scope->context, work);
    if (status == MESH_OK && !mesh_api_v2(scope->context))
        scope->work_left -= work;
    return scope->failure = status;
}

MeshApiStatus mesh_scope_alloc(MeshKernelScope *scope, size_t bytes, void **out)
{
    if (!scope)
        return MESH_INVALID;
    if (mesh_api_v2(scope->context) && scope->failure != MESH_OK)
        return scope->failure;
    if (!out || !bytes)
        return mesh_api_v2(scope->context) ? (scope->failure = MESH_INVALID) : MESH_INVALID;
    size_t actual;
    if (!mesh_api_add_size(bytes, sizeof(Scratch), &actual)) {
        mesh_api_resource_failure(scope->context, MESH_RESOURCE_ARITHMETIC_RANGE,
                                  bytes, SIZE_MAX - sizeof(Scratch));
        return scope->failure = MESH_BUDGET;
    }
    const size_t remaining = scope->scratch_limit - scope->scratch_live;
    if (actual > remaining) {
        mesh_api_resource_failure(scope->context, MESH_RESOURCE_LIVE_MEMORY, actual, remaining);
        return scope->failure = MESH_BUDGET;
    }
    /* The v2 allocation attempt is charged by mesh_api_alloc. Two visits
     * cover linking and unconditional reclamation on scope exit. */
    MeshApiStatus status = mesh_scope_charge(scope, mesh_api_v2(scope->context) ? 2 : actual);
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
    if (!scope || !ptr || (mesh_api_v2(scope->context) && scope->failure != MESH_OK))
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

MeshApiStatus mesh_meta_charge_v2(MeshMetaWriter *writer, size_t units)
{
    if (!writer || !writer->meter)
        return MESH_INVALID;
    if (writer->failure != MESH_OK)
        return writer->failure;
    if (units > writer->remaining) {
        mesh_api_resource_failure(writer->meter, MESH_RESOURCE_WORK, units, writer->remaining);
        writer->meter->execution->facade_ledger->broken_proof = true;
        return writer->failure = MESH_INTERNAL;
    }
    writer->remaining -= units;
    return writer->failure = mesh_api_charge(writer->meter, units);
}

static MeshApiStatus begin_probe(MeshContext *ctx, MeshMetaWriter *writer,
                                 MeshProbePricingV2 pricing, size_t limit)
{
    if (!mesh_api_v2(ctx))
        return mesh_api_charge(ctx, limit);
    if (pricing == MESH_PROBE_FIXED_V2)
        return mesh_api_charge_opaque(ctx, limit);
    writer->meter = ctx;
    writer->remaining = limit;
    return mesh_meta_charge_v2(writer, 1);
}

static MeshApiStatus finish_probe(MeshContext *ctx, MeshProbe result, MeshMetaWriter *writer,
                                  const MeshEnvelope *envelope, size_t runtime_probe_work,
                                  MeshMetadata *out, MeshApiBound *bound)
{
    if (writer->failure != MESH_OK)
        return writer->failure;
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
    /* mesh_native_new allocates the value and backing store, then clears
     * the latter, including its one-byte sentinel for an empty payload. */
    const size_t backing = payload ? payload : 1;
    const size_t initialization = mesh_api_v2(ctx) ? mesh_api_byte_work(backing) : backing;
    const size_t overhead = mesh_api_v2(ctx) ? 2 + mesh_api_byte_work(sizeof(MeshValue)) : KERNEL_OVERHEAD;
    meta.info.stored_bytes = payload;
    if (!mesh_api_add_size(sizeof(MeshValue), payload ? payload : 1, &meta.retained_bytes) ||
        !mesh_api_add_size(envelope->scratch_upper, meta.retained_bytes, &bound->live_bytes) ||
        !mesh_api_add_size(envelope->work_upper, initialization, &bound->work) ||
        !mesh_api_add_size(bound->work, overhead, &bound->work) ||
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
    MeshApiStatus status = mesh_api_v2(ctx) ? mesh_api_admit_phase(ctx, 0, bound->live_bytes)
                                             : mesh_api_admit(ctx, reserve, bound->live_bytes);
    if (status == MESH_OK)
        status = mesh_api_begin_kernel(ctx, reserve);
    if (status != MESH_OK)
        return status;

    /* Execution and validation share one scope. Defer reclaiming outstanding scratch until both have
     * finished so validation cannot exceed the combined envelope. */
    const size_t backing = payload ? payload : 1;
    const size_t plumbing = mesh_api_v2(ctx) ? mesh_api_byte_work(backing) + 2 + mesh_api_byte_work(sizeof(MeshValue))
                                               : backing + KERNEL_OVERHEAD;
    MeshKernelScope scope = {.context = ctx,
                             .work_left = reserve - plumbing,
                             .scratch_limit = bound->live_bytes - meta->retained_bytes};
    MeshValue *value = NULL;
    status = mesh_native_new(ctx, meta, payload, &value);
    size_t written = 0;
    /* Only the declared body allowance is visible to callbacks. Scratch
     * allocation attempts and validation draw from the same child balance. */
    MeshWorkScope body = {0};
    if (status == MESH_OK && mesh_api_v2(ctx)) {
        mesh_api_work_stage(ctx, "callback");
        status = mesh_api_reserve_work(ctx, &body, scope.work_left);
        if (status == MESH_OK)
            status = mesh_scope_charge(&scope, 1);
    }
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
    if (mesh_api_v2(ctx) && scope.failure != MESH_OK)
        status = scope.failure;
    if (status == MESH_OK && (written != payload || scope.failure != MESH_OK))
        status = scope.failure != MESH_OK ? scope.failure : MESH_INVALID;
    if (status == MESH_OK && mesh_api_v2(ctx)) {
        mesh_api_work_stage(ctx, "callback validation");
        status = mesh_scope_charge(&scope, 1);
    }
    if (status == MESH_OK) {
        MeshMeta actual;
        status = format->callbacks.validate(format->callbacks.user, &scope, native_view(value, &actual));
    }
    if (status == MESH_OK || (mesh_api_v2(ctx) && scope.failure != MESH_OK))
        status = scope.failure;
    while (scope.first) {
        Scratch *slot = scope.first;
        scope.first = slot->block.next;
        mesh_api_free(ctx, slot, slot->block.bytes);
    }
    if (body.active)
        mesh_api_release_work(ctx, &body);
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
    MeshApiStatus status = mesh_api_v2(ctx) ? MESH_OK : mesh_api_charge(ctx, registry->format_count * ID_CAPACITY);
    if (status != MESH_OK)
        return status;
    const Format *format = find_format(ctx, id, &status);
    if (!format)
        return status == MESH_OK ? MESH_UNSUPPORTED : status;
    if (size != format->callbacks.native_input_size)
        return MESH_INVALID;
    MeshMetaWriter writer = writer_for(format);
    const MeshProbePricingV2 pricing = mesh_api_v2(ctx)
        ? ((RegistryV2 *)registry)->formats[format->kind - MESH_KIND_LIMIT] : 0;
    status = begin_probe(ctx, &writer, pricing, format->callbacks.probe_work_upper);
    if (status != MESH_OK)
        return status;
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
    MeshMetaWriter writer = writer_for(operation->format);
    const MeshProbePricingV2 pricing = mesh_api_v2(ctx) ? ((const OperationV2 *)operation)->pricing : 0;
    MeshApiStatus status = begin_probe(ctx, &writer, pricing, cost);
    if (status != MESH_OK)
        return status;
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
    if (writer.failure != MESH_OK)
        return writer.failure;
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
