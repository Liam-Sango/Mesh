#ifndef MESH_INTERNAL_CIRCUIT_H
#define MESH_INTERNAL_CIRCUIT_H

#include "api/native.h"
#include "core/numeric.h"
#include <mesh/formats/circuit.h>

/* The frontier owns a single allocation. Pointers borrow aligned regions
 * within it, including the axis and row data referenced by each table. */
typedef struct {
    size_t n, values, count;
    MeshNum *weight;
    uint64_t *ids;
    size_t *arity, *forget, *base;
    MeshFrontierConstraint *table;
} MeshFrontierPayload;

/* Metadata layout in order: n, nodes, edges, values. Offsets delimit
 * literal weights per axis. branch[start[i]+j] includes the decision's
 * literal and all missing child scopes. total includes missing root axes. */
/* All array pointers borrow regions of the containing native payload.
 * It owns the numeric limbs in weight, mass, branch and total. */
typedef struct {
    size_t n, nodes, edges, values;
    uint64_t *ids;
    size_t *offset;
    MeshCircuitNode *node;
    MeshNum *weight, *mass, *branch;
    size_t *start, *children;
    MeshNum total;
} Circuit;

static inline size_t circuit_add(size_t a, size_t b)
{
    size_t result;
    return mesh_api_add_size(a, b, &result) ? result : SIZE_MAX;
}

static inline size_t circuit_mul(size_t a, size_t b)
{
    size_t result;
    return mesh_api_mul_size(a, b, &result) ? result : SIZE_MAX;
}

MeshApiStatus circuit_metadata(size_t, size_t, size_t, size_t, size_t, MeshMetadata *);
MeshApiStatus circuit_new(MeshContext *, const MeshMetadata *, MeshValue **);
MeshApiStatus circuit_weights(MeshContext *, size_t, const uint64_t *, const size_t *,
                              const MeshNumberInput *, MeshNum *, size_t *);
MeshApiStatus circuit_layered(MeshContext *, Circuit *);

#endif
