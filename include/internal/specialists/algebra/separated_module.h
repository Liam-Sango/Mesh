#ifndef MESH_INTERNAL_SEPARATED_MODULE_H
#define MESH_INTERNAL_SEPARATED_MODULE_H

/* The accessors describe consecutive regions of one allocation. Changes to axis, arity or cell
 * offsets must also be reflected in allocation and destruction. */

#include "core/visibility.h"
#include "specialists/algebra/separated.h"
#include "core/numeric.h"
#include "specialists/discrete/discrete.h"
#include <mesh/formats/separated.h>
#include <string.h>

/* Self-contained axis arrays followed by owning MeshNum cells. */
static inline uint64_t *mesh_separated_ids(const MeshValue *v)
{
    return v->data.native.payload;
}

static inline uint64_t *mesh_separated_arities(const MeshValue *v)
{
    return mesh_separated_ids(v) + v->meta.layout[MESH_PRODUCT_AXES];
}

static inline MeshNum *mesh_separated_factors(const MeshValue *v)
{
    return (MeshNum *)(void *)(mesh_separated_arities(v) + v->meta.layout[MESH_PRODUCT_AXES]);
}

static inline MeshAxisGroup *mesh_separated_groups(const MeshValue *v)
{
    return v->data.native.payload;
}

static inline MeshNum *mesh_separated_group_factors(const MeshValue *v)
{
    return (MeshNum *)(void *)(mesh_separated_groups(v) + v->meta.layout[MESH_AXIS_GROUP_COUNT]);
}

/* Private interface between the module dispatcher and its kernels. */
MESH_PRIVATE bool mesh_separated_bound_retained(MeshMetadata *m, MeshDomain d, size_t bits, size_t count,
                                                size_t *heap);
MESH_PRIVATE MeshApiStatus mesh_separated_actual_retained(MeshValue *v, MeshNum *f, size_t count);
MESH_PRIVATE bool mesh_separated_supported(MeshDomain d);
MESH_PRIVATE MeshApiStatus mesh_separated_import_grouped(MeshContext *ctx, const void *p, size_t sz,
                                                         MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_separated_import_constant(MeshContext *ctx, const void *p, size_t sz,
                                                          MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_separated_verify_certified_product(MeshContext *ctx,
                                                                   const MeshCertifiedProductI64Input *input);
MESH_PRIVATE bool mesh_separated_transform(const MeshBuiltinRoute *r);
MESH_PRIVATE size_t mesh_separated_fixed_cp_width(MeshDomain domain);
MESH_PRIVATE MeshApiStatus mesh_separated_probe_transform(const MeshBuiltinRoute *r,
                                                          const MeshMetadata *const *in,
                                                          const MeshRequest *req, MeshMetadata *out,
                                                          MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_separated_probe_grouped(const MeshBuiltinRoute *r,
                                                        const MeshMetadata *const *in, const MeshRequest *req,
                                                        MeshMetadata *out, MeshApiBound *b);
MESH_PRIVATE MeshApiStatus mesh_separated_probe_condition(const MeshMetadata *in, const MeshRequest *req,
                                                          MeshMetadata *out, MeshApiBound *b);
MESH_PRIVATE MeshApiStatus mesh_separated_probe_tropical(const MeshBuiltinRoute *r, const MeshMetadata *in,
                                                         const MeshRequest *req, MeshMetadata *out,
                                                         MeshApiBound *b);
MESH_PRIVATE bool mesh_separated_distribution(const MeshBuiltinRoute *r);
MESH_PRIVATE bool mesh_separated_reduction_width(const MeshMetadata *left, const MeshMetadata *right,
                                                 bool point, size_t *bits);
MESH_PRIVATE MeshApiStatus mesh_separated_probe_distribution_metered(
    MeshContext *ctx, const MeshBuiltinRoute *route, const MeshMetadata *const *in, const MeshRequest *req,
    MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_separated_probe_distribution(const MeshBuiltinRoute *r,
                                                             const MeshMetadata *const *in,
                                                             const MeshRequest *req, MeshMetadata *out,
                                                             MeshApiBound *b);
MESH_PRIVATE MeshApiStatus mesh_separated_probe_pullback(const MeshMetadata *const *in,
                                                         const MeshRequest *req, MeshMetadata *out,
                                                         MeshApiBound *b);
MESH_PRIVATE MeshApiStatus mesh_separated_identity(MeshContext *ctx, MeshDomain d, bool product,
                                                   MeshNum *out);
MESH_PRIVATE MeshApiStatus mesh_separated_accumulate(MeshContext *ctx, MeshDomain d, MeshNum *a,
                                                     const MeshNum *b, bool mul);
MESH_PRIVATE MeshApiStatus mesh_separated_run_transform(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                        const MeshValue *const *in, const MeshRequest *req,
                                                        MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_separated_run_grouped(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                      const MeshValue *const *in, const MeshRequest *req,
                                                      MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_separated_run_condition(MeshContext *ctx, const MeshValue *v,
                                                        const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_separated_run_tropical(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                       const MeshValue *v, const MeshRequest *req,
                                                       MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_separated_run_pullback(MeshContext *ctx, const MeshValue *const *in,
                                                       const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_separated_run_distribution(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                           const MeshValue *const *in, const MeshRequest *req,
                                                           MeshValue **out);

#endif
