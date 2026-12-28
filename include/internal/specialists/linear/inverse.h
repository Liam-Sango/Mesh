#ifndef MESH_INTERNAL_LINEAR_INVERSE_H
#define MESH_INTERNAL_LINEAR_INVERSE_H

#include "specialists/linear/matrix_module.h"
#include <mesh/formats/inverse.h>

enum { INVERSE_N, INVERSE_A_NNZ, INVERSE_M_NNZ, INVERSE_PRODUCTS };

typedef struct {
    MeshValue *a, *m;
} MeshInverse;

MESH_PRIVATE MeshApiStatus mesh_inverse_import(MeshContext *, const char *, const void *, size_t,
                                               MeshValue **);
MESH_PRIVATE void mesh_inverse_destroy(MeshValue *);
MESH_PRIVATE MeshApiStatus mesh_inverse_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                              const MeshRequest *, MeshMetadata *, MeshApiBound *);
MESH_PRIVATE MeshApiStatus mesh_inverse_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                            const MeshRequest *, MeshValue **);

/* S70 calls these with the proposal width bound, then its rational cells
 * inside the admitted kernel. Verification publishes only on success. */
MESH_PRIVATE MeshApiStatus mesh_inverse_bound(const MeshMetadata *pair, const MeshMetadata *b,
                                              size_t xbits, MeshMetadata *out, MeshApiBound *);
MESH_PRIVATE MeshApiStatus mesh_inverse_verify(MeshContext *, const MeshValue *pair, const MeshValue *b,
                                               const MeshNum *x, const MeshMetadata *, MeshValue **out);
#endif
