#ifndef MESH_INTERNAL_WORK_LEDGER_H
#define MESH_INTERNAL_WORK_LEDGER_H

/* Production attaches once at creation. Prepared-call benchmarks reset
 * their isolated ledger between trials without importing hidden symbols. */
#include "api/context.h"
#include "core/execution.h"
#include <assert.h>

static inline void mesh_api_work_attach(MeshContext *ctx, MeshWorkLedger *ledger, MeshWorkPolicy policy)
{
    assert(!ctx->execution->facade_work_v2 && !ctx->execution->work_reserved);
    *ledger = (MeshWorkLedger){ .owner = ctx, .policy = policy,
                               .entry_work = ctx->execution->usage.work,
                               .node = UINT32_MAX, .failure_node = UINT32_MAX };
    ctx->execution->facade_ledger = ledger;
    ctx->execution->facade_work_v2 = true;
}

static inline void mesh_api_work_detach(MeshContext *ctx)
{
    assert(ctx->execution->facade_work_v2 && !ctx->execution->facade_ledger->scope);
    ctx->execution->facade_work_v2 = false;
    ctx->execution->reserved_work = 0;
}

#endif
