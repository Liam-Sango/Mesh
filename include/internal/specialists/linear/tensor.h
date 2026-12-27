#ifndef MESH_API_TENSOR_H
#define MESH_API_TENSOR_H

/* Views borrow train storage. Keep rank, axis and coefficient bounds consistent with the physical
 * cores when reusing a compiled signature. */

#include "core/numeric.h"

enum { MESH_TRAIN_AXES = 0, MESH_TRAIN_CELLS = 1, MESH_TRAIN_MAX_RANK = 2 };

/* Zero means the train uses the generic stored-cell bound. */
enum { MESH_TT_LIFTED_WIDTH = 3 };

typedef struct {
    size_t axis_count, coefficient_count;
    const uint64_t *axis_ids, *arities, *ranks;
    const MeshNum *coefficients;
} MeshTensorTrainView;

MeshApiStatus mesh_tensor_tt_view(const MeshValue *, MeshTensorTrainView *);
bool mesh_tensor_tt_reduction_bits(const MeshMetadata *, const MeshMetadata *, size_t *);
bool mesh_tensor_tt_effective_bits(const MeshMetadata *, size_t *);
MeshApiStatus mesh_tensor_tt_metadata(MeshDomain, size_t axes, size_t count, size_t max_rank, size_t bits,
                                      MeshMetadata *);
MeshApiStatus mesh_tensor_tt_new(MeshContext *, const MeshMetadata *, const uint64_t *ids,
                                 const uint64_t *arities, const uint64_t *ranks, MeshValue **out,
                                 MeshNum **coefficients);
MeshApiStatus mesh_tensor_kron_metadata(MeshDomain, size_t axes, size_t rank, size_t sum_out,
                                        size_t matrix_entries, size_t bits, MeshMetadata *);
MeshApiStatus mesh_tensor_kron_new(MeshContext *, const MeshMetadata *, const uint64_t *ids,
                                   const uint64_t *arities, MeshValue **out, MeshNum **coefficients);

#endif
