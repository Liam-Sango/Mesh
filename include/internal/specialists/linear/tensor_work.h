#ifndef MESH_LINEAR_TENSOR_WORK_H
#define MESH_LINEAR_TENSOR_WORK_H

#include "specialists/linear/tensor_module.h"
#include <limits.h>
#include <string.h>
/* A transfer keeps its intermediate state private. Each debit is the next
 * indivisible structural or fixed-width step. The numeric helpers independently
 * gate their own entries, setup and arithmetic before committing work. */
static inline MeshApiStatus tensor_step(MeshContext *ctx, size_t work)
{
    return mesh_api_v2(ctx) ? mesh_api_charge(ctx, work) : MESH_OK;
}

static inline MeshApiStatus tensor_condition_step(MeshContext *ctx, size_t work)
{
    return mesh_api_v2(ctx) ? mesh_api_charge(ctx, work) : MESH_OK;
}

static inline MeshApiStatus tensor_zero_scratch(MeshContext *ctx, size_t count, size_t bytes,
                                                MeshNum **out)
{
    MeshNum *cells = NULL;
    MeshApiStatus status = mesh_api_alloc(ctx, bytes, (void **)&cells);
    if (status != MESH_OK)
        return status;
    /* Pay for initialization and the final cleanup traversal before any
     * slot is initialized. Refusing this gate needs only a raw free. */
    const size_t clear_work = mesh_api_byte_work(bytes);
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx) && count <= SIZE_MAX - clear_work)
        mesh_recount_expected(bytes / sizeof(MeshNum) + bytes / 4 + (bytes % 4 != 0));
#endif
    if (mesh_api_v2(ctx))
        status = count <= SIZE_MAX - clear_work
                     ? mesh_api_charge(ctx, count + clear_work)
                     : MESH_RANGE;
    if (status != MESH_OK) {
        mesh_api_free(ctx, cells, bytes);
        return status;
    }
    memset(cells, 0, bytes);
    *out = cells;
    return MESH_OK;
}

/* Two arrays have independent clear passes and ownership traversals. */
static inline bool tensor_scratch_work(size_t cells, size_t *work)
{
    size_t bytes, per_array, both;
    return mesh_api_mul_size(cells, sizeof(MeshNum), &bytes) &&
           mesh_api_add_size(cells, mesh_api_byte_work(bytes), &per_array) &&
           mesh_api_mul_size(per_array, 2, &both) &&
           mesh_api_add_size(*work, both, work);
}

static inline bool tensor_transfer_work(size_t visits, size_t visit_work, size_t axes,
                                        size_t axis_work, size_t *work)
{
    size_t cells, outer;
    return mesh_api_mul_size(visits, visit_work, &cells) &&
           mesh_api_mul_size(axes, axis_work, &outer) &&
           mesh_api_add_size(*work, cells, work) &&
           mesh_api_add_size(*work, outer, work);
}

MeshApiStatus mesh_tensor_condition_outer_bound(const MeshMetadata *in, size_t fixed, size_t *work);

/* The metered wrappers share bound calculations with the context-free ones. */
MeshApiStatus mesh_tensor_probe_condition_metered(MeshContext *ctx, const MeshMetadata *in,
                                                 const MeshRequest *req, MeshMetadata *out,
                                                 MeshApiBound *bound);
MeshApiStatus mesh_tensor_probe_applied_metered(MeshContext *ctx, const MeshMetadata *const *in,
                                               const MeshRequest *req, MeshMetadata *out,
                                               MeshApiBound *bound);

#endif
