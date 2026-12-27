#ifndef MESH_API_FIELD_INSTANCES_H
#define MESH_API_FIELD_INSTANCES_H

/* Geometry instances share a transform representation. Keep instance counts and payload extents
 * consistent between import, inference and execution. */

#include "api/native.h"
MeshApiStatus mesh_instances_import(MeshContext *, const void *, size_t, MeshValue **);
MeshApiStatus mesh_instances_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                   const MeshRequest *, MeshMetadata *, MeshApiBound *);
MeshApiStatus mesh_instances_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                 const MeshRequest *, MeshValue **);
void mesh_instances_destroy(MeshValue *);
#endif
