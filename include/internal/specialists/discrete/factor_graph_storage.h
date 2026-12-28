#ifndef MESH_FACTOR_GRAPH_STORAGE_H
#define MESH_FACTOR_GRAPH_STORAGE_H

#include "core/numeric.h"

typedef struct {
    uint64_t id;
    size_t arity;
} MeshFactorGraphAxis;

typedef struct {
    uint64_t scope;
    size_t size, start;
} MeshFactorGraphFactor;

typedef struct {
    size_t n, f, k, total, max_cells, final_cells;
    MeshDomain domain;
    bool observable;
} MeshFactorGraphPayload;

static inline size_t mesh_factor_graph_padding(size_t offset, size_t alignment)
{
    return (alignment - offset % alignment) % alignment;
}

/* These offsets are used only after payload_size has checked the allocation. */
static inline size_t mesh_factor_graph_axes_offset(void)
{
    const size_t offset = sizeof(MeshFactorGraphPayload);
    return offset + mesh_factor_graph_padding(offset, _Alignof(MeshFactorGraphAxis));
}

static inline size_t mesh_factor_graph_order_offset(size_t n)
{
    const size_t offset = mesh_factor_graph_axes_offset() + n * sizeof(MeshFactorGraphAxis);
    return offset + mesh_factor_graph_padding(offset, _Alignof(size_t));
}

static inline size_t mesh_factor_graph_factors_offset(size_t n, size_t k)
{
    const size_t offset = mesh_factor_graph_order_offset(n) + k * sizeof(size_t);
    return offset + mesh_factor_graph_padding(offset, _Alignof(MeshFactorGraphFactor));
}

static inline size_t mesh_factor_graph_entries_offset(size_t n, size_t k, size_t f)
{
    const size_t offset = mesh_factor_graph_factors_offset(n, k) + f * sizeof(MeshFactorGraphFactor);
    return offset + mesh_factor_graph_padding(offset, _Alignof(MeshNum));
}

#endif
