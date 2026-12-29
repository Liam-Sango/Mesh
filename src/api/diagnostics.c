/* Nested calls share their outer operation's snapshot. Preserve the first
 * broken reservation through error reporting and unwinding. */
#include "api/context.h"

#include <assert.h>
#include <string.h>

MeshDiagnostic mesh_context_diagnostic(const MeshContext *ctx)
{
    return ctx == NULL ? (MeshDiagnostic){ .code = MESH_INVALID, .node = UINT32_MAX } : ctx->diagnostic;
}

MeshWorkDiagnosticV2 mesh_context_work_diagnostic_v2(const MeshContext *ctx)
{
    if (!mesh_api_v2(ctx)) {
        return (MeshWorkDiagnosticV2){ .version = MESH_WORK_DIAGNOSTIC_V2_VERSION,
                                       .code = MESH_INVALID, .node = UINT32_MAX };
    }
    const MeshExecution *execution = ctx->execution;
    const MeshWorkLedger *ledger = execution->facade_ledger;
    const size_t consumed = execution->usage.work;
    return (MeshWorkDiagnosticV2){
        .version = MESH_WORK_DIAGNOSTIC_V2_VERSION,
        .code = ledger->failure_code != MESH_OK ? ledger->failure_code : ctx->diagnostic.code,
        .policy = ledger->policy,
        .resource = ledger->resource,
        .node = ledger->failure_node != UINT32_MAX ? ledger->failure_node : ctx->diagnostic.node,
        .phase = ledger->failure_phase,
        .requested = ledger->requested, .remaining = ledger->remaining,
        .work_limit = execution->limits.work,
        .charged_delta = consumed - ledger->entry_work,
        .direct_work = consumed - ledger->scoped,
        .scoped_work = ledger->scoped, .opaque_work = ledger->opaque,
        .available_work = execution->limits.work - consumed - ledger->reserved,
        .reserved_work = ledger->reserved, .peak_reserved_work = ledger->peak_reserved,
        .issued_work = ledger->issued, .issued_work_overflow = ledger->issued_overflow,
        .released_work = ledger->released, .released_work_overflow = ledger->released_overflow,
        .largest_reservation = ledger->largest_reservation, .largest_phase = ledger->largest_phase,
        .resident_bytes = ctx->config.budget.resident_bytes,
        .owned_live_bytes = execution->usage.live_bytes - ctx->config.budget.resident_bytes,
        .broken_proof = ledger->broken_proof,
    };
}

void mesh_api_clear_diagnostic(MeshContext *ctx)
{
    if (ctx != NULL) {
        if (mesh_api_v2(ctx)) {
            MeshWorkLedger *ledger = ctx->execution->facade_ledger;
            if (ledger->operation_depth != 0 || ledger->scope != NULL) {
                return;
            }
            ledger->entry_work = ctx->execution->usage.work;
            ledger->failure_code = MESH_OK;
            ledger->node = ledger->failure_node = UINT32_MAX;
            ledger->phase = ledger->failure_phase = NULL;
            ledger->resource = MESH_RESOURCE_NONE;
            ledger->remaining = ledger->requested = 0;
            ledger->broken_proof = false;
        }
        ctx->diagnostic = (MeshDiagnostic){ .code = MESH_OK, .node = UINT32_MAX };
    }
}

void mesh_api_work_enter(MeshContext *ctx)
{
    if (mesh_api_v2(ctx)) {
        mesh_api_clear_diagnostic(ctx);
        ++ctx->execution->facade_ledger->operation_depth;
    }
}

MeshApiStatus mesh_api_work_leave(MeshContext *ctx, MeshApiStatus status)
{
    if (mesh_api_v2(ctx)) {
        MeshWorkLedger *ledger = ctx->execution->facade_ledger;
        assert(ledger->operation_depth != 0);
        if (--ledger->operation_depth == 0) {
            assert(ledger->scope == NULL);
            if (ledger->broken_proof) {
                if (ctx->diagnostic.code != MESH_INTERNAL)
                    mesh_api_fail(ctx, MESH_INTERNAL, UINT32_MAX, NULL, NULL, NULL);
                status = MESH_INTERNAL;
            }
            if (status == MESH_OK) {
                ctx->diagnostic = (MeshDiagnostic){ .code = MESH_OK, .node = UINT32_MAX };
                ledger->failure_node = UINT32_MAX;
                ledger->failure_phase = NULL;
                ledger->resource = MESH_RESOURCE_NONE;
                ledger->remaining = ledger->requested = 0;
            }
            ledger->failure_code = status;
        }
    }
    return status;
}

void mesh_api_work_phase(MeshContext *ctx, MeshNodeId node, const char *phase)
{
    if (mesh_api_v2(ctx)) {
        MeshWorkLedger *ledger = ctx->execution->facade_ledger;
        ledger->node = node;
        ledger->phase = phase;
    }
}

void mesh_api_work_stage(MeshContext *ctx, const char *phase)
{
    if (mesh_api_v2(ctx)) {
        ctx->execution->facade_ledger->phase = phase;
    }
}

void mesh_api_resource_failure(MeshContext *ctx, MeshResourceKind resource,
                              size_t requested, size_t remaining)
{
    if (mesh_api_v2(ctx)) {
        MeshWorkLedger *ledger = ctx->execution->facade_ledger;
        if (!ledger->broken_proof) {
            ledger->resource = resource;
            ledger->requested = requested;
            ledger->remaining = remaining;
            ledger->failure_node = ledger->node;
            ledger->failure_phase = ledger->phase;
        }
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
        if (mesh_api_v2(ctx)) {
            MeshWorkLedger *ledger = ctx->execution->facade_ledger;
            if (!ledger->broken_proof) {
                ledger->failure_code = status;
                if (ledger->failure_node == UINT32_MAX) {
                    ledger->failure_node = node;
                }
                if (ledger->failure_phase == NULL) {
                    ledger->failure_phase = ledger->phase;
                }
                if (status == MESH_RANGE && ledger->resource == MESH_RESOURCE_NONE) {
                    ledger->resource = MESH_RESOURCE_ARITHMETIC_RANGE;
                }
            } else {
                status = MESH_INTERNAL;
            }
        }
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
