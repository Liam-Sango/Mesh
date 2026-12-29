#ifndef MESH_INTERNAL_SYMBOLIC_MODULE_H
#define MESH_INTERNAL_SYMBOLIC_MODULE_H

/* Packed masks identify subsets of the ordered axes. Polynomial and Walsh bases share storage but
 * use different multiplication laws. */

#include "core/visibility.h"
#include "specialists/algebra/symbolic.h"
#include "core/numeric.h"
#include "specialists/discrete/discrete.h"
#include "specialists/algebra/separated.h"
#include <mesh/formats/symbolic.h>
#include <limits.h>
#include <string.h>

typedef struct {
    /* The trailing axes and masks start at p + 1, even on ILP32. */
    _Alignas(uint64_t) size_t n;
    size_t terms, words, capacity;
    MeshDomain domain;
} Symbolic;

_Static_assert(sizeof(Symbolic) % _Alignof(MeshNum) == 0 &&
               sizeof(uint64_t) % _Alignof(MeshNum) == 0, "symbolic coefficient alignment");

/* Payload contains a small header followed by axes, masks and MeshNum terms. */

static inline uint64_t *mesh_symbolic_axes(Symbolic *p)
{
    return (uint64_t *)(p + 1);
}

static inline uint64_t *mesh_symbolic_masks(Symbolic *p)
{
    return mesh_symbolic_axes(p) + p->n;
}

static inline MeshNum *mesh_symbolic_coeff(Symbolic *p)
{
    return (MeshNum *)(mesh_symbolic_masks(p) + p->capacity * p->words);
}

/* Private interface between the module dispatcher and its kernels. */
MESH_PRIVATE void mesh_symbolic_finalize(MeshValue *v);
MESH_PRIVATE MeshApiStatus mesh_symbolic_new(MeshContext *ctx, const MeshMetadata *meta, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_symbolic_integral_bound(MeshContext *meter, bool planning,
                                                        const MeshMetadata *const *in, const MeshRequest *req,
                                                        MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_symbolic_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                               const MeshRequest *req, MeshMetadata *out, MeshApiBound *b);
MESH_PRIVATE int mesh_symbolic_mask_compare(const uint64_t *a, const uint64_t *b, size_t words);
MESH_PRIVATE MeshApiStatus mesh_symbolic_insert(MeshContext *ctx, Symbolic *p, const uint64_t *m,
                                                const MeshNum *c);
MESH_PRIVATE MeshApiStatus mesh_symbolic_run_poly(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                  const MeshValue *const *in, const MeshRequest *req,
                                                  MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_symbolic_run_expectation(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                         const MeshValue *const *in, const MeshRequest *req,
                                                         MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_symbolic_run_integral(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                      const MeshValue *const *in, const MeshRequest *req,
                                                      MeshValue **out);
MESH_PRIVATE size_t mesh_symbolic_weight(const uint64_t *m, size_t words);
MESH_PRIVATE MeshApiStatus mesh_symbolic_run_walsh(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                   const MeshValue *const *in, const MeshRequest *req,
                                                   MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_symbolic_run_pullback(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                      const MeshValue *const *in, const MeshRequest *req,
                                                      MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_symbolic_canonicalize_candidates(MeshContext *ctx, Symbolic *value);
MESH_PRIVATE MeshApiStatus mesh_symbolic_run_convert(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                     const MeshValue *const *in, const MeshRequest *req,
                                                     MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_symbolic_run_cp(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                const MeshValue *const *in, const MeshRequest *req,
                                                MeshValue **out);

#endif
