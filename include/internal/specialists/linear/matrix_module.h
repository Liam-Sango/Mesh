#ifndef MESH_INTERNAL_MATRIX_MODULE_H
#define MESH_INTERNAL_MATRIX_MODULE_H

/* Matrix values share scalar operations but have distinct payload layouts. Match each format to
 * the corresponding probe, execution path and cell destructor. */

#include "core/visibility.h"
#include "api/native.h"
#include "core/numeric.h"
#include "core/vector.h"
#include <mesh/formats/matrix.h>
#include <string.h>

/* Low-rank and CSR share row and column slots. Low-rank and banded
 * payloads share the cell count used during destruction. */
enum { MESH_MATRIX_ROWS = 0, MESH_MATRIX_COLUMNS = 1, MESH_LOW_RANK_RANK = 2, MESH_MATRIX_CELLS = 3 };
enum { MESH_CSR_NNZ = 2 };
enum { MESH_BAND_DIMENSION = 0, MESH_BAND_LOWER = 1, MESH_BAND_UPPER = 2 };

/* U and V follow each other, row-major. Zero initialized cells own no limbs. */
static inline MeshNum *mesh_matrix_cells(const MeshValue *v)
{
    return v->data.native.payload;
}

static inline size_t *mesh_matrix_rowptr(const MeshValue *v)
{
    return v->data.native.payload;
}

static inline size_t *mesh_matrix_colidx(const MeshValue *v)
{
    return mesh_matrix_rowptr(v) + v->meta.layout[MESH_MATRIX_ROWS] + 1;
}

static inline size_t mesh_matrix_csr_index_bytes(size_t rows, size_t nnz)
{
    size_t raw = (rows + 1 + nnz) * sizeof(size_t), align = _Alignof(MeshNum);
    return raw + (align - raw % align) % align;
}

static inline MeshNum *mesh_matrix_csrvalues(const MeshValue *v)
{
    return (MeshNum *)(void *)((unsigned char *)v->data.native.payload +
                               mesh_matrix_csr_index_bytes(v->meta.layout[MESH_MATRIX_ROWS],
                                                           v->meta.layout[MESH_CSR_NNZ]));
}

/* Private interface between the module dispatcher and its kernels. */
MESH_PRIVATE bool mesh_matrix_supported(MeshDomain d);
MESH_PRIVATE size_t mesh_matrix_fixed_coefficient_bits(MeshDomain domain);
MESH_PRIVATE MeshApiStatus mesh_matrix_import_lr(MeshContext *ctx, const char *id, const void *input,
                                                 size_t sz, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_matrix_add_product(MeshContext *ctx, MeshDomain d, MeshNum *acc,
                                                   const MeshNum *x, const MeshNum *y);
MESH_PRIVATE bool mesh_matrix_matrix_add_work(size_t count, size_t units, size_t *total);
MESH_PRIVATE MeshApiStatus mesh_matrix_import_csr(MeshContext *ctx, const char *id, const void *input,
                                                  size_t sz, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_matrix_probe_csr(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                                 const MeshRequest *req, MeshMetadata *out,
                                                 MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_matrix_run_csr(MeshContext *ctx, const MeshBuiltinRoute *route,
                                               const MeshValue *const *in, const MeshRequest *req,
                                               MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_matrix_import_band(MeshContext *ctx, const char *id, const void *input,
                                                   size_t sz, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_matrix_probe_band(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                  const MeshMetadata *const *in, const MeshRequest *req,
                                                  MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_matrix_run_band(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                const MeshValue *const *in, const MeshRequest *req,
                                                MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_matrix_probe_low_rank(const MeshBuiltinRoute *route,
                                                      const MeshMetadata *const *in, const MeshRequest *req,
                                                      MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_matrix_run_low_rank(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                    const MeshValue *const *in, const MeshRequest *req,
                                                    MeshValue **out);

#endif
