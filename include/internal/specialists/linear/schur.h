#ifndef MESH_INTERNAL_SCHUR_H
#define MESH_INTERNAL_SCHUR_H

#include "api/native.h"
#include "core/vector.h"
#include "core/visibility.h"
#include <mesh/formats/schur.h>

/* The matrix holds the common boundary and each interior's two couplings
 * to it. Independent interiors have no stored cross-interior blocks. */
MESH_PRIVATE MeshApiStatus mesh_schur_import(MeshContext *, const void *, size_t, MeshValue **);
MESH_PRIVATE void mesh_schur_clear(MeshValue *);
MESH_PRIVATE MeshApiStatus mesh_schur_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                            const MeshRequest *, MeshMetadata *, MeshApiBound *);
MESH_PRIVATE MeshApiStatus mesh_schur_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                          const MeshRequest *, MeshValue **);

#endif
