#ifndef MESH_INTERNAL_LINEAR_QR_H
#define MESH_INTERNAL_LINEAR_QR_H

#include "specialists/linear/matrix_module.h"
#include <mesh/formats/qr.h>

/* The schedule owns copied index arrays. The factor owns its own copy of
 * the schedule and all numerical coefficients for later solves. */
MESH_PRIVATE MeshApiStatus mesh_qr_import(MeshContext *, const void *, size_t, MeshValue **);
MESH_PRIVATE void mesh_qr_destroy(MeshValue *);
MESH_PRIVATE MeshApiStatus mesh_qr_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                         const MeshRequest *, MeshMetadata *, MeshApiBound *);
MESH_PRIVATE MeshApiStatus mesh_qr_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                       const MeshRequest *, MeshValue **);
#endif
