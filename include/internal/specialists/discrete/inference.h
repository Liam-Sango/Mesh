#ifndef MESH_INTERNAL_INFERENCE_H
#define MESH_INTERNAL_INFERENCE_H

#include "api/native.h"
#include "core/vector.h"
#include <mesh/formats/inference.h>

/* Incidence lists use SIZE_MAX as the end marker. Table offsets are in
 * assignment cells, before multiplying by the number of pair components. */
typedef struct {
    size_t parent, child, sibling, factor, degree;
    size_t count, *axes, cells, offset;
    size_t shared, *separator, states, edge;
} InferenceBag;

typedef struct {
    size_t count, *axes, start, next;
} InferenceFactor;

/* IDs, index arrays and numeric slots are regions of one allocation.
 * Only the first initialized numeric slots own limbs. */
typedef struct MeshInferenceModel {
    MeshDomain domain;
    size_t n, bags, factors, cuts, stride;
    uint64_t *ids;
    size_t *arity, *cut;
    InferenceBag *bag;
    InferenceFactor *factor;
    MeshNum *table;
    size_t initialized, rows, cells, edges, max_degree, width, largest, cases;
    size_t bits, visits, validation, incidences;
} Inference;

/* Retains the source decomposition, independently of the caller. The
 * cache owns count numeric cells in its flexible array. */
typedef struct {
    MeshValue *source;
    size_t count;
    MeshNum cells[];
} InferenceCache;

/* Saturate intermediate bounds. SIZE_MAX is never an admitted allocation. */
static inline size_t inf_add(size_t a, size_t b)
{
    size_t result;
    return mesh_api_add_size(a, b, &result) ? result : SIZE_MAX;
}

static inline size_t inf_mul(size_t a, size_t b)
{
    size_t result;
    return mesh_api_mul_size(a, b, &result) ? result : SIZE_MAX;
}

/* The final listed axis varies fastest. The axis list can describe a bag,
 * a separator or a factor using the same full assignment array. */
static inline void inf_decode(const Inference *m, size_t count, const size_t *axes, size_t row,
                              size_t *assignment)
{
    while (count) {
        size_t a = axes[--count];
        assignment[a] = row % m->arity[a];
        row /= m->arity[a];
    }
}

static inline size_t inf_index(const Inference *m, size_t count, const size_t *axes,
                               const size_t *assignment)
{
    size_t row = 0;
    for (size_t i = 0; i < count; ++i)
        row = row * m->arity[axes[i]] + assignment[axes[i]];
    return row;
}

MeshApiStatus inf_import(MeshContext *, const MeshInferenceInput *, MeshValue **);
MeshApiStatus inf_bridge(MeshContext *, const MeshInferenceGraphInput *, MeshValue **);
MeshApiStatus inf_validate(MeshContext *, const Inference *);
MeshApiStatus inf_bag(MeshContext *, const Inference *, size_t, MeshValue **);
MeshApiStatus inf_product(MeshContext *, const Inference *, MeshNum *, const MeshNum *);
MeshApiStatus inf_add_pair(MeshContext *, const Inference *, MeshNum *, const MeshNum *);
MeshApiStatus inf_vector(MeshContext *, const MeshMetadata *, const MeshNum *, size_t, bool, MeshValue **);
size_t inf_workspace(const Inference *);
MeshApiStatus inf_pass(MeshContext *, const Inference *, size_t *, MeshNum *, MeshNum *, MeshNum *);
MeshApiStatus inf_condition(MeshContext *, const Inference *, MeshNum *, MeshValue **);
size_t inf_trace_bytes(const Inference *, size_t);
MeshApiStatus inf_trace(MeshContext *, const Inference *, size_t, MeshValue **);

#endif
