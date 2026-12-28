#ifndef MESH_INTERNAL_SYMMETRY_H
#define MESH_INTERNAL_SYMMETRY_H

#include "api/native.h"
#include "core/numeric.h"
#include <mesh/formats/symmetry.h>
#include <string.h>

static inline size_t sym_add(size_t x, size_t y)
{
    size_t z;
    return mesh_api_add_size(x, y, &z) ? z : SIZE_MAX;
}

static inline size_t sym_mul(size_t x, size_t y)
{
    size_t z;
    return mesh_api_mul_size(x, y, &z) ? z : SIZE_MAX;
}

/* Cover one arithmetic operation at a time, plus all live scalar owners. */
static inline MeshApiStatus sym_bound(size_t bits, size_t ops, size_t scans, size_t bytes,
                                      MeshApiBound *bound)
{
    size_t work, scratch, heap;
    if (bits == SIZE_MAX || !mesh_num_bound(MESH_DOMAIN_Q, bits, &work, &scratch) ||
        !mesh_num_heap_bound(MESH_DOMAIN_Q, bits, 8, &heap))
        return MESH_BUDGET;
    bound->live_bytes = sym_add(bytes, sym_add(scratch, heap));
    bound->work = sym_add(sym_mul(work, ops), sym_add(scans, sym_mul(2, bound->live_bytes)));
    return bound->work == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

#endif
