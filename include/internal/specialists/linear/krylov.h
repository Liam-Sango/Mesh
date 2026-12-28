#ifndef MESH_INTERNAL_LINEAR_KRYLOV_H
#define MESH_INTERNAL_LINEAR_KRYLOV_H

#include "specialists/linear/matrix_module.h"

MESH_PRIVATE MeshApiStatus mesh_cg_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                         const MeshRequest *, MeshMetadata *, MeshApiBound *);
MESH_PRIVATE MeshApiStatus mesh_cg_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                       const MeshRequest *, MeshValue **);
MESH_PRIVATE MeshApiStatus mesh_gmres_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                            const MeshRequest *, MeshMetadata *, MeshApiBound *);
MESH_PRIVATE MeshApiStatus mesh_gmres_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                          const MeshRequest *, MeshValue **);

/* The common driver owns every temporary, including partially filled vectors.
 * Arithmetic may replace either input. Commit only after the width check. */
typedef struct {
    MeshContext *ctx;
    const MeshValue *a;
    const MeshNum *b;
    size_t n, bits, count;
    MeshNum *cells;
    MeshNum product;
} MeshKrylov;

typedef MeshApiStatus (*MeshKrylovOp)(MeshContext *, MeshDomain, const MeshNum *, const MeshNum *,
                                      MeshNum *);

#define KRYLOV_TRY(expr)                                                                                    \
    do {                                                                                                    \
        MeshApiStatus status_ = (expr);                                                                      \
        if (status_ != MESH_OK)                                                                             \
            return status_;                                                                                 \
    } while (0)

MESH_PRIVATE MeshApiStatus mesh_krylov_bound(size_t bits, size_t cells, size_t ops, size_t extra,
                                             MeshApiBound *);
MESH_PRIVATE MeshApiStatus mesh_krylov_open(MeshKrylov *, MeshContext *, const MeshValue *,
                                            const MeshValue *, const MeshRequest *, size_t);
MESH_PRIVATE void mesh_krylov_close(MeshKrylov *);
MESH_PRIVATE MeshApiStatus mesh_krylov_set(MeshKrylov *, MeshNum *, const MeshNum *);
MESH_PRIVATE MeshApiStatus mesh_krylov_op(MeshKrylov *, MeshNum *, MeshKrylovOp, const MeshNum *,
                                          const MeshNum *);
MESH_PRIVATE MeshApiStatus mesh_krylov_dot(MeshKrylov *, MeshNum *, const MeshNum *, const MeshNum *);
MESH_PRIVATE MeshApiStatus mesh_krylov_apply(MeshKrylov *, MeshNum *, const MeshNum *, bool);
MESH_PRIVATE MeshApiStatus mesh_krylov_update(MeshKrylov *, MeshNum *, const MeshNum *, const MeshNum *,
                                              const MeshNum *, bool);
MESH_PRIVATE bool mesh_krylov_zero(const MeshKrylov *, const MeshNum *);

#endif
