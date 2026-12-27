#ifndef MESH_API_VECTOR_H
#define MESH_API_VECTOR_H

/* Numeric vectors associate coordinates with cells. Views alias the payload and must not outlive
 * the value. Construction returns writable storage for initialization before publication. */

#include "core/numeric.h"
#include "registry/routes.h"

extern const MeshNativeModule mesh_vector_module;

MeshApiStatus mesh_vector_metadata(MeshDomain, size_t n, size_t bits, MeshMetadata *);
MeshApiStatus mesh_vector_new(MeshContext *, const MeshMetadata *, MeshValue **, uint64_t **axis_ids,
                              MeshNum **entries);
MeshApiStatus mesh_vector_view(const MeshValue *, size_t *n, const uint64_t **axis_ids,
                               const MeshNum **entries);

#endif
