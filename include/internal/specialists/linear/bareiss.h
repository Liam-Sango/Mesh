#ifndef MESH_INTERNAL_BAREISS_H
#define MESH_INTERNAL_BAREISS_H
#include "core/visibility.h"
#include "api/native.h"
#include "core/vector.h"
#include <mesh/formats/blocks.h>
#include <string.h>

/* Factor a nonempty row-major Q matrix in place. scales[n], det initially empty.
 * A zero determinant succeeds but leaves unusable factors. Solve overwrites one
 * RHS of length n. Callers own and clear all cells even on failure. */
MESH_PRIVATE MeshApiStatus mesh_bareiss_factor(MeshContext *, size_t n, MeshNum *a, MeshNum *scales,
                                              size_t *pivots, MeshNum *det);
MESH_PRIVATE MeshApiStatus mesh_bareiss_solve(MeshContext *, size_t n, const MeshNum *a,
                                             const MeshNum *scales, const size_t *pivots, MeshNum *rhs);
MESH_PRIVATE bool mesh_bareiss_bounds(size_t n, size_t matrix_bits, bool matrix_integral, size_t rhs_bits,
                                      bool rhs_integral, size_t *factor_bits, size_t *result_bits,
                                      size_t *kernel_bits);

MESH_PRIVATE MeshApiStatus mesh_bareiss_import(MeshContext *, const char *, const void *, size_t, MeshValue **);
MESH_PRIVATE MeshApiStatus mesh_bareiss_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                             const MeshRequest *, MeshMetadata *, MeshApiBound *);
MESH_PRIVATE MeshApiStatus mesh_bareiss_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                           const MeshRequest *, MeshValue **);
MESH_PRIVATE void mesh_bareiss_destroy(MeshValue *);

MESH_PRIVATE MeshApiStatus mesh_blocks_import(MeshContext *, const char *, const void *, size_t, MeshValue **);
MESH_PRIVATE MeshApiStatus mesh_blocks_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                             const MeshRequest *, MeshMetadata *, MeshApiBound *);
MESH_PRIVATE MeshApiStatus mesh_blocks_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                           const MeshRequest *, MeshValue **);
MESH_PRIVATE void mesh_blocks_destroy(MeshValue *);

/* Shared packed representation. Only S64 stores the two transforms,
 * unfactored diagonal blocks and block boundaries. */
enum { EXACT_N, EXACT_PACKED, EXACT_MINOR, EXACT_CELLS };
typedef struct {
    MeshNum *det, *trace, *scales, *factors, *blocks, *u, *v;
    size_t *pivots, *offsets;
} MeshExactView;

MESH_PRIVATE MeshExactView mesh_exact_view(const MeshValue *);
MESH_PRIVATE MeshApiStatus mesh_exact_new(MeshContext *, size_t n, size_t packed, size_t offsets,
                                          MeshValue **);
MESH_PRIVATE MeshApiStatus mesh_exact_publish(MeshValue *, MeshApiStatus, MeshValue **);
MESH_PRIVATE MeshApiStatus mesh_exact_prepare(MeshValue *, size_t start, size_t width, size_t pos);
MESH_PRIVATE MeshApiStatus mesh_blocks_vector(MeshContext *, const MeshValue *, bool solve,
                                              const MeshNum *rhs, MeshNum *result);
#endif
