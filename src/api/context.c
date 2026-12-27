/* Own the execution allocator, registry generation and diagnostic storage. External resident
 * bytes count against the limit even before the first value is imported. */
#include "api/context.h"
#include "registry/extension.h"

#include "core/execution.h"

#include <stdlib.h>
#include <string.h>

static void *default_alloc(void *user, size_t bytes)
{
    (void)user;
    return malloc(bytes);
}

static void *default_realloc(void *user, void *data, size_t bytes)
{
    (void)user;
    return realloc(data, bytes);
}

static void default_free(void *user, void *data)
{
    (void)user;
    free(data);
}

MeshConfig mesh_config_default(void)
{
    return (MeshConfig){
        .api_version = MESH_API_VERSION,
        .budget = {
            .work_units = 100000000,
            .live_bytes = 256 * (size_t)1024 * 1024,
            .output_bytes = 16 * (size_t)1024 * 1024,
            .max_coefficient_bits = 1048576,
            .max_terms = 1000000,
            .max_rank = 256,
            .max_context_bits = 16,
            .max_plan_candidates = 256,
            .max_conversion_depth = 2,
            .max_plan_states = 8,
        },
    };
}

MeshPolicy mesh_policy_default(void)
{
    return (MeshPolicy){ .precision = MESH_PRECISION_EXACT, .compact_only = true };
}

bool mesh_api_add_size(size_t a, size_t b, size_t *out)
{
    if (b > SIZE_MAX - a) {
        return false;
    }
    *out = a + b;
    return true;
}

bool mesh_api_mul_size(size_t a, size_t b, size_t *out)
{
    if (a != 0 && b > SIZE_MAX / a) {
        return false;
    }
    *out = a * b;
    return true;
}

MeshApiStatus mesh_api_from_core(MeshStatus status)
{
    switch (status) {
    case MESH_STATUS_OK: return MESH_OK;
    case MESH_STATUS_INVALID_ARGUMENT: return MESH_INVALID;
    case MESH_STATUS_FORMAT_MISMATCH: return MESH_UNSUPPORTED;
    case MESH_STATUS_BUDGET_EXCEEDED: return MESH_BUDGET;
    case MESH_STATUS_OUT_OF_MEMORY: return MESH_NOMEM;
    case MESH_STATUS_ARITHMETIC_OVERFLOW: return MESH_RANGE;
    case MESH_STATUS_UNSUPPORTED_ENVIRONMENT: return MESH_GUARANTEE;
    }
    return MESH_INTERNAL;
}

const char *mesh_status_string(MeshApiStatus status)
{
    switch (status) {
    case MESH_OK: return "ok";
    case MESH_INVALID: return "invalid input";
    case MESH_UNSUPPORTED: return "unsupported type or operation";
    case MESH_NO_ROUTE: return "no eligible route";
    case MESH_BUDGET: return "resource limit exceeded";
    case MESH_RANGE: return "arithmetic range exceeded";
    case MESH_GUARANTEE: return "numerical guarantee unavailable";
    case MESH_NOMEM: return "allocation failed";
    case MESH_STALE_PLAN: return "plan no longer matches inputs or registry";
    case MESH_BUFFER_SMALL: return "output buffer too small";
    case MESH_INTERNAL: return "internal error";
    }
    return "unknown status";
}

const char *mesh_version(void)
{
    return MESH_VERSION_STRING;
}

MeshApiStatus mesh_context_create(const MeshConfig *config, MeshContext **out)
{
    if (out == NULL) {
        return MESH_INVALID;
    }
    MeshConfig settings = config == NULL ? mesh_config_default() : *config;
    if (settings.api_version != MESH_API_VERSION) {
        return MESH_INVALID;
    }
    MeshAllocator *allocator = &settings.allocator;
    if (allocator->alloc == NULL && allocator->realloc == NULL && allocator->free == NULL) {
        *allocator = (MeshAllocator){ NULL, default_alloc, default_realloc, default_free };
    } else if (allocator->alloc == NULL || allocator->realloc == NULL || allocator->free == NULL) {
        return MESH_INVALID;
    }
    size_t resident;
    if (!mesh_api_add_size(settings.budget.resident_bytes, sizeof(MeshContext), &resident) ||
        resident > settings.budget.live_bytes) {
        return MESH_BUDGET;
    }
    MeshContext *ctx = allocator->alloc(allocator->user, sizeof *ctx);
    if (ctx == NULL) {
        return MESH_NOMEM;
    }
    *ctx = (MeshContext){ .config = settings, .generation = 1 };
    const MeshLimits limits = { settings.budget.work_units, settings.budget.live_bytes };
    const MeshStatus status = mesh_execution_create_managed(limits, resident, &ctx->config.allocator,
                                                            &ctx->execution);
    if (status != MESH_STATUS_OK) {
        allocator->free(allocator->user, ctx);
        return mesh_api_from_core(status);
    }
    mesh_api_clear_diagnostic(ctx);
    *out = ctx;
    return MESH_OK;
}

MeshApiStatus mesh_context_destroy(MeshContext *ctx)
{
    if (ctx == NULL) {
        return MESH_INVALID;
    }
    if (ctx->handles != 0) {
        return mesh_api_fail(ctx, MESH_INVALID, UINT32_MAX, NULL, NULL, "context still owns live handles");
    }
    mesh_extension_clear(ctx);
    if (mesh_execution_destroy(ctx->execution) != MESH_STATUS_OK) {
        return mesh_api_fail(ctx, MESH_INVALID, UINT32_MAX, NULL, NULL, "context still owns live handles");
    }
    const MeshAllocator allocator = ctx->config.allocator;
    allocator.free(allocator.user, ctx);
    return MESH_OK;
}

MeshAccounting mesh_context_usage(const MeshContext *ctx)
{
    const MeshUsage usage = ctx == NULL ? (MeshUsage){0} : mesh_execution_usage(ctx->execution);
    return (MeshAccounting){
        .charged_work = usage.work,
        .live_bytes = usage.live_bytes,
        .peak_bytes = usage.peak_bytes,
        .emitted_bytes = ctx == NULL ? 0 : ctx->emitted_bytes,
        .work_model = "mesh.work.v1",
    };
}

MeshDiagnostic mesh_context_diagnostic(const MeshContext *ctx)
{
    return ctx == NULL ? (MeshDiagnostic){ .code = MESH_INVALID, .node = UINT32_MAX } : ctx->diagnostic;
}

void mesh_api_clear_diagnostic(MeshContext *ctx)
{
    if (ctx != NULL) {
        ctx->diagnostic = (MeshDiagnostic){ .code = MESH_OK, .node = UINT32_MAX };
    }
}

static const char *diagnostic_copy(char *buffer, size_t capacity, const char *text)
{
    if (text == NULL) {
        return NULL;
    }
    size_t bytes = 0;
    while (bytes + 1 < capacity && text[bytes] != '\0') {
        ++bytes;
    }
    memmove(buffer, text, bytes);
    buffer[bytes] = '\0';
    return buffer;
}

MeshApiStatus mesh_api_fail(MeshContext *ctx, MeshApiStatus status, MeshNodeId node,
                            const char *operation, const char *implementation, const char *message)
{
    if (ctx != NULL) {
        ctx->diagnostic = (MeshDiagnostic){
            .code = status,
            .node = node,
            .operation_id = diagnostic_copy(ctx->diagnostic_operation, sizeof ctx->diagnostic_operation,
                                            operation),
            .implementation_id = diagnostic_copy(ctx->diagnostic_implementation,
                                                 sizeof ctx->diagnostic_implementation, implementation),
            .message = diagnostic_copy(ctx->diagnostic_message, sizeof ctx->diagnostic_message,
                                       message == NULL ? mesh_status_string(status) : message),
        };
    }
    return status;
}

MeshApiStatus mesh_api_alloc(MeshContext *ctx, size_t size, void **out)
{
    MeshBuffer buffer = {0};
    const MeshStatus status = mesh_execution_allocate(ctx->execution, size, &buffer);
    if (status == MESH_STATUS_OK) {
        *out = buffer.data;
    }
    return mesh_api_from_core(status);
}

void mesh_api_free(MeshContext *ctx, void *data, size_t bytes)
{
    if (data != NULL) {
        mesh_execution_free(ctx->execution, (MeshBuffer){ data, bytes });
    }
}

MeshApiStatus mesh_api_charge(MeshContext *ctx, size_t work)
{
    return mesh_api_from_core(mesh_execution_charge(ctx->execution, work));
}

MeshApiStatus mesh_api_begin_kernel(MeshContext *ctx, size_t work)
{
    return mesh_api_from_core(mesh_execution_begin_work(ctx->execution, work));
}

void mesh_api_end_kernel(MeshContext *ctx)
{
    mesh_execution_end_work(ctx->execution);
}

MeshApiStatus mesh_api_admit(const MeshContext *ctx, size_t work, size_t extra_bytes)
{
    const MeshUsage usage = mesh_execution_usage(ctx->execution);
    const MeshBudget *limits = &ctx->config.budget;
    if (work > limits->work_units - usage.work || extra_bytes > limits->live_bytes - usage.live_bytes) {
        return MESH_BUDGET;
    }
    return MESH_OK;
}

MeshApiStatus mesh_api_emit(MeshContext *ctx, size_t bytes)
{
    if (bytes > ctx->config.budget.output_bytes - ctx->emitted_bytes) {
        return MESH_BUDGET;
    }
    const MeshApiStatus status = mesh_api_charge(ctx, bytes);
    if (status == MESH_OK) {
        ctx->emitted_bytes += bytes;
    }
    return status;
}
