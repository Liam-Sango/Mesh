#ifndef MESH_INTERNAL_GEOMETRY_H
#define MESH_INTERNAL_GEOMETRY_H

/* Geometry operations act on compact transforms. Preserve operand order when composing maps. */

#include "core/visibility.h"
#include "api/native.h"

MESH_PRIVATE void mesh_geometry_destroy(MeshValue *v);
MESH_PRIVATE MeshApiStatus mesh_geometry_import(MeshContext *c, const char *id, const void *data, size_t size,
                                                MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_geometry_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                               const MeshRequest *req, MeshMetadata *out,
                                               MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_geometry_run(MeshContext *c, const MeshBuiltinRoute *r,
                                             const MeshValue *const *in, const MeshRequest *req,
                                             MeshValue **out);

#endif
