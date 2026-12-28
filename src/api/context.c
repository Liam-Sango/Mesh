/* Own the execution allocator, registry generation and diagnostic storage. External resident
 * bytes count against the limit even before the first value is imported. */
#include "api/context.h"
#include "api/work_ledger.h"
#include "registry/extension.h"

#include "core/execution.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    MeshContext base;
    MeshWorkLedger ledger;
} MeshContextV2;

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

size_t mesh_api_byte_work(size_t bytes)
{
    return bytes / 4 + (bytes % 4 != 0);
}

static MeshApiStatus context_create(MeshConfig settings, MeshWorkPolicy work_policy,
                                    MeshContext **out)
{
    if (out == NULL) {
        return MESH_INVALID;
    }
    if (settings.api_version != MESH_API_VERSION) {
        return MESH_INVALID;
    }
    MeshAllocator *allocator = &settings.allocator;
    if (allocator->alloc == NULL && allocator->realloc == NULL && allocator->free == NULL) {
        *allocator = (MeshAllocator){ NULL, default_alloc, default_realloc, default_free };
    } else if (allocator->alloc == NULL || allocator->realloc == NULL || allocator->free == NULL) {
        return MESH_INVALID;
    }
    const size_t header = work_policy ? sizeof(MeshContextV2) : sizeof(MeshContext);
    size_t resident;
    if (!mesh_api_add_size(settings.budget.resident_bytes, header, &resident) ||
        resident > settings.budget.live_bytes) {
        return MESH_BUDGET;
    }
    const MeshLimits limits = { settings.budget.work_units, settings.budget.live_bytes };
    size_t provisional_work = 0;
    if (work_policy) {
        if (sizeof(MeshExecution) > limits.live_bytes - resident || limits.work == 0) {
            return MESH_BUDGET;
        }
        provisional_work = 1; /* Context header allocation attempt. */
    }
    MeshContext *ctx = allocator->alloc(allocator->user, header);
    if (ctx == NULL) {
        return MESH_NOMEM;
    }
    if (work_policy) {
        const size_t setup = mesh_api_byte_work(header) + 1;
        if (setup > limits.work - provisional_work) {
            allocator->free(allocator->user, ctx);
            return MESH_BUDGET;
        }
        provisional_work += setup; /* Context initialization and execution allocation. */
        const size_t init_execution = mesh_api_byte_work(sizeof(MeshExecution));
        if (init_execution > limits.work - provisional_work) {
            allocator->free(allocator->user, ctx);
            return MESH_BUDGET;
        }
        provisional_work += init_execution;
    }
    *ctx = (MeshContext){ .config = settings, .generation = 1 };
    const MeshStatus status = mesh_execution_create_managed(limits, resident, &ctx->config.allocator,
                                                            &ctx->execution);
    if (status != MESH_STATUS_OK) {
        allocator->free(allocator->user, ctx);
        return mesh_api_from_core(status);
    }
    mesh_api_clear_diagnostic(ctx);
    if (work_policy) {
        mesh_api_work_attach(ctx, &((MeshContextV2 *)ctx)->ledger, work_policy);
        ctx->execution->usage.work = provisional_work;
    }
    *out = ctx;
    return MESH_OK;
}

MeshApiStatus mesh_context_create(const MeshConfig *config, MeshContext **out)
{
    if (out == NULL) {
        return MESH_INVALID;
    }
    return context_create(config == NULL ? mesh_config_default() : *config, 0, out);
}

MeshApiStatus mesh_context_create_v2(const MeshContextConfigV2 *config, MeshContext **out)
{
    if (out == NULL || config == NULL || config->version != MESH_CONTEXT_CONFIG_V2_VERSION ||
        config->work_model == NULL || strcmp(config->work_model, MESH_WORK_MODEL_V2) != 0 ||
        (config->work_policy != MESH_WORK_GUARANTEED &&
         config->work_policy != MESH_WORK_INCREMENTAL)) {
        return MESH_INVALID;
    }
    MeshConfig settings = config->config;
    settings.budget.work_units = config->work_limit;
    return context_create(settings, config->work_policy, out);
}

MeshApiStatus mesh_context_destroy(MeshContext *ctx)
{
    if (ctx == NULL) {
        return MESH_INVALID;
    }
    if (mesh_api_v2(ctx)) {
        mesh_api_clear_diagnostic(ctx);
    }
    if (ctx->handles != 0 || (mesh_api_v2(ctx) && ctx->execution->facade_ledger->scope)) {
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
        .work_model = mesh_api_v2(ctx) ? MESH_WORK_MODEL_V2 : "mesh.work.v1",
    };
}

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
                status = MESH_INTERNAL;
            }
            if (status == MESH_OK) {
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

MeshApiStatus mesh_api_alloc(MeshContext *ctx, size_t size, void **out)
{
    const MeshExecution *execution = ctx->execution;
    const size_t remaining = execution->limits.live_bytes - execution->usage.live_bytes;
    if (mesh_api_v2(ctx)) {
        if (size > remaining) {
            mesh_api_resource_failure(ctx, MESH_RESOURCE_LIVE_MEMORY, size, remaining);
            MeshWorkLedger *ledger = execution->facade_ledger;
            ledger->failure_code = ledger->broken_proof ? MESH_INTERNAL : MESH_BUDGET;
            return ledger->failure_code;
        }
        const MeshApiStatus charge = mesh_api_charge(ctx, 1);
        if (charge != MESH_OK) {
            return charge;
        }
    }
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

size_t mesh_api_work_available(const MeshContext *ctx)
{
    const MeshExecution *execution = ctx->execution;
    const size_t unspent = execution->limits.work - execution->usage.work;
    if (!mesh_api_v2(ctx)) {
        return execution->work_reserved ? execution->reserved_work : unspent;
    }
    const MeshWorkLedger *ledger = execution->facade_ledger;
    return ledger->scope != NULL ? ledger->scope->balance : unspent - ledger->reserved;
}

static MeshApiStatus refuse_work(MeshContext *ctx, size_t work, size_t available)
{
    MeshWorkLedger *ledger = ctx->execution->facade_ledger;
    if (ledger->broken_proof) {
        return MESH_INTERNAL;
    }
    mesh_api_resource_failure(ctx, MESH_RESOURCE_WORK, work, available);
    ledger->broken_proof = ledger->scope != NULL;
    ledger->failure_code = ledger->broken_proof ? MESH_INTERNAL : MESH_BUDGET;
    return ledger->failure_code;
}

static void observe_work_gate(MeshContext *ctx, const char *gate, size_t work)
{
    MeshExecution *execution = ctx->execution;
    const MeshWorkLedger *ledger = execution->facade_ledger;
    if (!ledger->observe_gate || ledger->scope || !work) {
        return;
    }
    const size_t committed = execution->usage.work;
    if (work <= execution->limits.work - committed &&
        ledger->observe_gate(ledger->observe_gate_user, ledger, gate, committed, work) &&
        ledger->policy == MESH_WORK_INCREMENTAL) {
        const size_t limit = committed + (work - 1);
        execution->limits.work = ctx->config.budget.work_units = limit;
    }
}

#ifdef MESH_BENCH_RECOUNT
MeshApiStatus mesh_recount_charge(MeshContext *ctx, size_t work, const char *file, unsigned line)
#else
MeshApiStatus mesh_api_charge(MeshContext *ctx, size_t work)
#endif
{
    MeshExecution *execution = ctx->execution;
    if (!mesh_api_v2(ctx)) {
        return mesh_api_from_core(mesh_execution_charge(execution, work));
    }
    MeshWorkLedger *ledger = execution->facade_ledger;
    if (ledger->broken_proof) {
        return MESH_INTERNAL;
    }
    const bool step_required = work && ledger->running &&
                               ledger->policy == MESH_WORK_INCREMENTAL && !ledger->scope;
    if (!step_required) {
        observe_work_gate(ctx, "debit", work);
        const size_t available = mesh_api_work_available(ctx);
        if (work > available)
            return refuse_work(ctx, work, available);
    }
    /* The smallest incremental step is an unconditional debit. A kernel
     * with a larger indivisible scope already owns its required balance. */
    MeshWorkScope step = {0};
    if (step_required) {
        const MeshApiStatus status = mesh_api_reserve_work(ctx, &step, work);
        if (status != MESH_OK)
            return status;
    }
    if (work > ledger->largest_phase)
        ledger->largest_phase = work;
    if (ledger->scope != NULL) {
        ledger->scope->balance -= work;
        ledger->reserved -= work;
        ledger->scoped += work;
    }
#ifdef MESH_BENCH_RECOUNT
    mesh_recount_debit(work, file, line);
#endif
    execution->usage.work += work;
    if (step.active)
        mesh_api_release_work(ctx, &step);
    if (ledger->debit_fingerprint)
        *ledger->debit_fingerprint = (*ledger->debit_fingerprint ^ work) * UINT64_C(1099511628211);
    return MESH_OK;
}

MeshApiStatus mesh_api_charge_opaque(MeshContext *ctx, size_t work)
{
    const MeshApiStatus status = mesh_api_charge(ctx, work);
    if (status == MESH_OK && mesh_api_v2(ctx)) {
        ctx->execution->facade_ledger->opaque += work;
    }
    return status;
}

static void saturating_add(size_t value, size_t *total, bool *overflow)
{
    if (value > SIZE_MAX - *total) {
        *total = SIZE_MAX;
        *overflow = true;
    } else {
        *total += value;
    }
}

MeshApiStatus mesh_api_reserve_work(MeshContext *ctx, MeshWorkScope *scope, size_t work)
{
    if (!mesh_api_v2(ctx) || scope == NULL || scope->active) {
        return MESH_INTERNAL;
    }
    MeshWorkLedger *ledger = ctx->execution->facade_ledger;
    if (ledger->broken_proof) {
        return MESH_INTERNAL;
    }
    observe_work_gate(ctx, "reserve", work);
    const size_t available = mesh_api_work_available(ctx);
    if (work > available) {
        return refuse_work(ctx, work, available);
    }
    if (ledger->scope != NULL) {
        ledger->scope->balance -= work;
    } else {
        ledger->reserved += work;
        if (ledger->reserved > ledger->peak_reserved) {
            ledger->peak_reserved = ledger->reserved;
        }
        saturating_add(work, &ledger->issued, &ledger->issued_overflow);
    }
    if (work > ledger->largest_reservation) {
        ledger->largest_reservation = work;
    }
    *scope = (MeshWorkScope){ .parent = ledger->scope, .balance = work, .active = true };
    ledger->scope = scope;
#ifdef MESH_BENCH_RECOUNT
    mesh_recount_scope(scope, work, true);
#endif
    return MESH_OK;
}

void mesh_api_release_work(MeshContext *ctx, MeshWorkScope *scope)
{
    assert(mesh_api_v2(ctx) && scope != NULL && ctx->execution->facade_ledger->scope == scope);
    MeshWorkLedger *ledger = ctx->execution->facade_ledger;
#ifdef MESH_BENCH_RECOUNT
    mesh_recount_scope(scope, scope->balance, false);
#endif
    ledger->scope = scope->parent;
    if (scope->parent != NULL) {
        scope->parent->balance += scope->balance;
    } else {
        ledger->reserved -= scope->balance;
        saturating_add(scope->balance, &ledger->released, &ledger->released_overflow);
    }
    *scope = (MeshWorkScope){0};
}

MeshApiStatus mesh_api_begin_kernel(MeshContext *ctx, size_t work)
{
    if (mesh_api_v2(ctx)) {
        MeshWorkLedger *ledger = ctx->execution->facade_ledger;
        const MeshApiStatus status = mesh_api_reserve_work(ctx, &ledger->kernel, work);
        if (status == MESH_OK && work > ledger->largest_phase)
            ledger->largest_phase = work;
        return status;
    }
    return mesh_api_from_core(mesh_execution_begin_work(ctx->execution, work));
}

void mesh_api_end_kernel(MeshContext *ctx)
{
    if (mesh_api_v2(ctx)) {
        mesh_api_release_work(ctx, &ctx->execution->facade_ledger->kernel);
    } else {
        mesh_execution_end_work(ctx->execution);
    }
}

MeshApiStatus mesh_api_check_admit(const MeshContext *ctx, size_t work, size_t extra_bytes)
{
    const MeshUsage usage = mesh_execution_usage(ctx->execution);
    const MeshBudget *limits = &ctx->config.budget;
    const size_t available = mesh_api_v2(ctx) ? mesh_api_work_available(ctx)
                                             : limits->work_units - usage.work;
    if (work > available || extra_bytes > limits->live_bytes - usage.live_bytes) {
        return MESH_BUDGET;
    }
    return MESH_OK;
}

MeshApiStatus mesh_api_admit(MeshContext *ctx, size_t work, size_t extra_bytes)
{
    if (!mesh_api_v2(ctx)) {
        return mesh_api_check_admit(ctx, work, extra_bytes);
    }
    const MeshExecution *execution = ctx->execution;
    if (execution->facade_ledger->broken_proof) {
        return MESH_INTERNAL;
    }
    const size_t available_bytes = execution->limits.live_bytes - execution->usage.live_bytes;
    if (extra_bytes > available_bytes) {
        mesh_api_resource_failure(ctx, MESH_RESOURCE_LIVE_MEMORY, extra_bytes, available_bytes);
        execution->facade_ledger->failure_code = MESH_BUDGET;
        return MESH_BUDGET;
    }
    observe_work_gate(ctx, "admit", work);
    const size_t available_work = mesh_api_work_available(ctx);
    return work > available_work ? refuse_work(ctx, work, available_work) : MESH_OK;
}

MeshApiStatus mesh_api_admit_phase(MeshContext *ctx, size_t work, size_t extra_bytes)
{
    return mesh_api_admit(ctx, mesh_api_incremental(ctx) && work > 1 ? 1 : work, extra_bytes);
}

MeshApiStatus mesh_api_emit(MeshContext *ctx, size_t bytes)
{
    const size_t remaining = ctx->config.budget.output_bytes - ctx->emitted_bytes;
    if (bytes > remaining) {
        mesh_api_resource_failure(ctx, MESH_RESOURCE_OUTPUT, bytes, remaining);
        return MESH_BUDGET;
    }
    const MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx)
                                                   ? mesh_api_byte_work(bytes) : bytes);
    if (status == MESH_OK) {
        ctx->emitted_bytes += bytes;
    }
    return status;
}
