#ifndef MESH_API_FIELD_WRAPPER_H
#define MESH_API_FIELD_WRAPPER_H

/* A field wrapper holds references to component values. Views borrow those components. Release
 * each retained reference when destroying the wrapper. */

#include "api/native.h"
MeshApiStatus mesh_field_v2_bound(const MeshBuiltinRoute *, const MeshMetadata *, const MeshRequest *,
                                  MeshApiBound *);
MeshApiStatus mesh_field_wrapper_import(MeshContext *, const void *, size_t, bool vector_input, MeshValue **);
MeshApiStatus mesh_field_wrapper_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                       const MeshRequest *, MeshMetadata *, MeshApiBound *);
MeshApiStatus mesh_field_wrapper_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                     const MeshRequest *, MeshValue **);
MeshApiStatus mesh_field_wrapper_axis(const MeshValue *, const char *, size_t, MeshAxisGroup *);
void mesh_field_wrapper_destroy(MeshValue *);
MeshApiStatus mesh_field_component_probe(MeshContext *, const MeshBuiltinRoute *, const MeshMetadata *const *,
                                         const MeshRequest *, MeshMetadata *, MeshApiBound *);
MeshApiStatus mesh_field_component_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                       const MeshRequest *, MeshValue **);

#endif
