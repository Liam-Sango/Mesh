#ifndef MESH_INTERNAL_TENSOR_MODULE_H
#define MESH_INTERNAL_TENSOR_MODULE_H

/* Tensor train and matrix product operators share bond dimensions. Core offsets depend on both
 * adjacent ranks and the physical arities. */

#include "core/visibility.h"
#include "api/native.h"
#include "specialists/linear/tensor.h"
#include "core/numeric.h"
#include "specialists/algebra/separated.h"
#include <mesh/formats/tensor.h>
#include <string.h>

/* Payload: ids[n], dimensions[n], ranks[n+1], then owning coefficients. */
static inline uint64_t *mesh_tensor_ids(const MeshValue *v)
{
    return v->data.native.payload;
}

static inline uint64_t *mesh_tensor_dims(const MeshValue *v)
{
    return mesh_tensor_ids(v) + v->meta.layout[MESH_AXIS_COUNT];
}

static inline uint64_t *mesh_tensor_ranks(const MeshValue *v)
{
    return mesh_tensor_dims(v) + v->meta.layout[MESH_AXIS_COUNT];
}

static inline MeshNum *mesh_tensor_cells(const MeshValue *v)
{
    return (MeshNum *)(void *)(mesh_tensor_ranks(v) + v->meta.layout[MESH_AXIS_COUNT] + 1);
}

/* Kronecker payload: output IDs, input IDs, output sizes, input sizes,
 * followed by term/axis/row/column coefficients. */
static inline uint64_t *mesh_tensor_kron_output_ids(const MeshValue *v)
{
    return v->data.native.payload;
}

static inline uint64_t *mesh_tensor_kron_input_ids(const MeshValue *v)
{
    return mesh_tensor_kron_output_ids(v) + v->meta.layout[MESH_AXIS_COUNT];
}

static inline uint64_t *mesh_tensor_kron_rows(const MeshValue *v)
{
    return mesh_tensor_kron_input_ids(v) + v->meta.layout[MESH_AXIS_COUNT];
}

static inline uint64_t *mesh_tensor_kron_columns(const MeshValue *v)
{
    return mesh_tensor_kron_rows(v) + v->meta.layout[MESH_AXIS_COUNT];
}

static inline MeshNum *mesh_tensor_kron_cells(const MeshValue *v)
{
    return (MeshNum *)(void *)(mesh_tensor_kron_columns(v) + v->meta.layout[MESH_AXIS_COUNT]);
}

/* MPO payload: four axis arrays, bond ranks, then cores. */
static inline uint64_t *mesh_tensor_mpo_output_ids(const MeshValue *v)
{
    return v->data.native.payload;
}

static inline uint64_t *mesh_tensor_mpo_input_ids(const MeshValue *v)
{
    return mesh_tensor_mpo_output_ids(v) + v->meta.layout[MESH_AXIS_COUNT];
}

static inline uint64_t *mesh_tensor_mpo_rows(const MeshValue *v)
{
    return mesh_tensor_mpo_input_ids(v) + v->meta.layout[MESH_AXIS_COUNT];
}

static inline uint64_t *mesh_tensor_mpo_columns(const MeshValue *v)
{
    return mesh_tensor_mpo_rows(v) + v->meta.layout[MESH_AXIS_COUNT];
}

static inline uint64_t *mesh_tensor_mpo_ranks(const MeshValue *v)
{
    return mesh_tensor_mpo_columns(v) + v->meta.layout[MESH_AXIS_COUNT];
}

static inline MeshNum *mesh_tensor_mpo_cells(const MeshValue *v)
{
    return (MeshNum *)(void *)(mesh_tensor_mpo_ranks(v) + v->meta.layout[MESH_AXIS_COUNT] + 1);
}

/* Private interface between the module dispatcher and its kernels. */
MESH_PRIVATE bool mesh_tensor_supported(MeshDomain d);
MESH_PRIVATE bool mesh_tensor_local_bond_pairs(const MeshMetadata *meta, size_t *pairs);
MESH_PRIVATE MeshApiStatus mesh_tensor_probe_transform(const MeshBuiltinRoute *route,
                                                       const MeshMetadata *const *in, const MeshRequest *req,
                                                       MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_tensor_probe_cp_to_tt(const MeshMetadata *in, const MeshRequest *req,
                                                      MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE bool mesh_tensor_lifted_tt_bits(const MeshMetadata *input, size_t *bits);
MESH_PRIVATE MeshApiStatus mesh_tensor_probe_contract(MeshContext *ctx, const MeshMetadata *const *in, const MeshRequest *req,
                                                      MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE bool mesh_tensor_is_tt_distribution(const MeshBuiltinRoute *route);
MESH_PRIVATE bool mesh_tensor_tt_condition_attributes(const MeshRequest *req, size_t n, const MeshAttr **axes,
                                                      const MeshAttr **indices);
MESH_PRIVATE MeshApiStatus mesh_tensor_publish_cell_bounds(MeshContext *ctx, MeshValue *value,
                                                           const MeshNum *entries, size_t count);
MESH_PRIVATE MeshApiStatus mesh_tensor_run_transform(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                     const MeshValue *v, const MeshValue *w,
                                                     const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_run_cp_to_tt(MeshContext *ctx, const MeshValue *cp,
                                                    const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_run_contract(MeshContext *ctx, const MeshValue *v, const MeshValue *w,
                                                    const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_import_kronecker(MeshContext *ctx, const void *p, size_t sz,
                                                        MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_probe_kronecker(const MeshBuiltinRoute *route,
                                                       const MeshMetadata *const *in, const MeshRequest *req,
                                                       MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_tensor_run_kronecker(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                     const MeshValue *const *in, const MeshRequest *req,
                                                     MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_import_mpo(MeshContext *ctx, const void *p, size_t sz,
                                                  MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_probe_mpo(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                                 const MeshRequest *req, MeshMetadata *out,
                                                 MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_tensor_run_mpo(MeshContext *ctx, const MeshBuiltinRoute *route,
                                               const MeshValue *const *in, const MeshRequest *req,
                                               MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_probe_k_to_mpo(const MeshMetadata *in, const MeshRequest *req,
                                                      MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_tensor_run_k_to_mpo(MeshContext *ctx, const MeshValue *v,
                                                    const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_probe_contract_applied(const MeshMetadata *const *in,
                                                              const MeshRequest *req, MeshMetadata *out,
                                                              MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_tensor_run_contract_applied(MeshContext *ctx, const MeshValue *const *in,
                                                            const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_probe_mpo_transfer(MeshContext *ctx, const MeshMetadata *const *in,
                                                          const MeshRequest *req, MeshMetadata *out,
                                                          MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_tensor_run_mpo_transfer(MeshContext *ctx, const MeshValue *const *in,
                                                        const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_probe_tt_condition(const MeshMetadata *in, const MeshRequest *req,
                                                          MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_tensor_run_tt_condition(MeshContext *ctx, const MeshValue *v,
                                                        const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_probe_tt_distribution(const MeshBuiltinRoute *route,
                                                             const MeshMetadata *const *in,
                                                             const MeshRequest *req, MeshMetadata *out,
                                                             MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_tensor_run_tt_distribution(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                           const MeshValue *const *in, const MeshRequest *req,
                                                           MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_tensor_cell_metadata(MeshKind kind, MeshDomain domain, size_t axes,
                                                     size_t words, size_t count, size_t bits,
                                                     MeshMetadata *out);

#endif
