#ifndef MESH_API_PIECEWISE_H
#define MESH_API_PIECEWISE_H

/* Piecewise operations depend on ordered breakpoints. Probe and execution must agree about the
 * maximum number of resulting pieces. */

#include "api/native.h"
MeshApiStatus mesh_piecewise_import(MeshContext *, const void *, size_t, MeshValue **);
MeshApiStatus mesh_piecewise_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                   const MeshRequest *, MeshMetadata *, MeshApiBound *, bool v2);
MeshApiStatus mesh_piecewise_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                 const MeshRequest *, MeshValue **);
void mesh_piecewise_destroy(MeshValue *);
#endif
