/* Admission tests capacity. Only a successful debit consumes work. A root
 * reservation removes headroom from direct callers until release, while a
 * child only transfers its parent's balance. Keep this distinction even
 * when an incremental step opens and closes around one debit. */
#include "api/context.h"

#include <assert.h>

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
