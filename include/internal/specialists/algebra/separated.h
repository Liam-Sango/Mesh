#ifndef MESH_API_SEPARATED_H
#define MESH_API_SEPARATED_H

/* CP views borrow axis and coefficient storage. Reductions account for all eliminated
 * coordinates, including dimensions represented without a dense table. */

#include "api/native.h"
#include "core/numeric.h"
bool mesh_separated_cp_reduction_bits(const MeshMetadata *, const MeshMetadata *, size_t *);
/* Borrowed view; term/axis/coordinate layout, valid while value is retained. */
MeshApiStatus mesh_separated_cp_view(const MeshValue *, size_t *, size_t *, size_t *, const uint64_t **,
                                     const uint64_t **, const MeshNum **);
/* Caller admits/starts the kernel and supplies validated axes and factors. */
MeshApiStatus mesh_separated_cp_metadata(MeshDomain, size_t axes, size_t terms, size_t arity_sum,
                                         size_t bits, MeshMetadata *, size_t *payload_bytes);
MeshApiStatus mesh_separated_cp_new(MeshContext *, const MeshMetadata *, const uint64_t *, const uint64_t *,
                                    const MeshNum *, MeshValue **);
#endif
