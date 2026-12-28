#ifndef MESH_INTERNAL_LINEAR_PATTERN_H
#define MESH_INTERNAL_LINEAR_PATTERN_H

#include "specialists/linear/matrix_module.h"

/* Both payloads contain the order, n+1 offsets and sorted strict lower
 * row positions in elimination coordinates. The first row in a nonempty
 * column is its tree parent. S66 appends the number of new edges. S67
 * prefixes n pivots and one multiplier per strict lower position. */
enum { PATTERN_N, PATTERN_EDGES, PATTERN_SQUARES, PATTERN_WIDTH };

typedef struct {
    size_t *order, *offset, *row;
} MeshPattern;

static inline MeshPattern mesh_pattern_view(const MeshValue *value)
{
    size_t n = value->meta.layout[PATTERN_N];
    size_t *order = value->data.native.payload;
    if (value->meta.kind == MESH_KIND_LDLT)
        order = (size_t *)(void *)(mesh_matrix_cells(value) + n + value->meta.layout[PATTERN_EDGES]);
    return (MeshPattern){order, order + n, order + 2 * n + 1};
}

MESH_PRIVATE MeshApiStatus mesh_pattern_symmetric(MeshContext *, const MeshValue *, size_t *, bool);
MESH_PRIVATE MeshApiStatus mesh_pattern_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                              const MeshRequest *, MeshMetadata *, MeshApiBound *);
MESH_PRIVATE MeshApiStatus mesh_pattern_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                            const MeshRequest *, MeshValue **);
MESH_PRIVATE MeshApiStatus mesh_ldlt_probe(const MeshBuiltinRoute *, const MeshMetadata *const *,
                                           const MeshRequest *, MeshMetadata *, MeshApiBound *);
MESH_PRIVATE MeshApiStatus mesh_ldlt_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                         const MeshRequest *, MeshValue **);
MESH_PRIVATE void mesh_ldlt_destroy(MeshValue *);

#endif
