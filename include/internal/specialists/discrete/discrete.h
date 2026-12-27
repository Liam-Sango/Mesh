#ifndef MESH_API_DISCRETE_H
#define MESH_API_DISCRETE_H

/* These views borrow discrete payloads. Relation replay must stay within the planned magnitude
 * and denominator bounds as well as matching the axes. */

#include "api/value.h"
#include "registry/routes.h"

enum { MESH_AFFINE_OUTPUTS = 0, MESH_AFFINE_INPUTS = 1 };
enum { RELATION_MAGNITUDE = 2, RELATION_DENOMINATOR = 3 };
/* Canonical affine accessors. Returned arrays are borrowed and immutable. */
MeshApiStatus mesh_discrete_affine_view(const MeshValue *value, size_t *rows, size_t *cols,
                                        const uint64_t **input_ids, const uint64_t **output_ids,
                                        const uint64_t **matrix, const uint64_t **bias);
MeshApiStatus mesh_discrete_control_view(const MeshValue *, size_t *n, size_t *k, size_t *stride,
                                         size_t *contexts, const uint64_t **ids, const uint64_t **control,
                                         const uint64_t **masks);
#endif
