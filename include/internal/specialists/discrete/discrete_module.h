#ifndef MESH_INTERNAL_DISCRETE_MODULE_H
#define MESH_INTERNAL_DISCRETE_MODULE_H

/* Shared bit packing and variable-length storage. Use the same word counts in allocation,
 * indexing and validation, including a partial final word. */

#include "core/visibility.h"
#include "specialists/discrete/discrete.h"
#include "api/native.h"
#include "core/numeric.h"
#include "specialists/algebra/separated.h"
#include <mesh/formats/discrete.h>
#include <string.h>

/* Views borrow the native payload. The owner must outlive every pointer. */
typedef struct {
    size_t m, n, w;
    const uint64_t *ids, *rows, *a, *b;
} LinearView;

typedef struct {
    size_t n, cap;
    uint64_t *ids, *arities, *values, *offsets;
} ProductView;

typedef struct {
    size_t n, k, w, contexts;
    uint64_t *ids, *control, *masks;
} ControlView;

typedef struct {
    size_t m, n;
    uint64_t *rows, *cols;
    MeshNum *a;
} RelationView;

enum { RELATION_DENOMINATOR_WORK = 1024 };

typedef struct {
    size_t bits;
    /* Entries are below 2^magnitude and share a denominator <= 2^denominator. */
    size_t magnitude, denominator;
} RelationWidth;

/* Private interface between the module dispatcher and its kernels. */
MESH_PRIVATE bool mesh_discrete_unique_ids(const uint64_t *a, size_t n);
MESH_PRIVATE bool mesh_discrete_words_for(size_t n, size_t *w);
MESH_PRIVATE bool mesh_discrete_affine_bytes(size_t m, size_t n, size_t *bytes, size_t *stride);
MESH_PRIVATE LinearView mesh_discrete_linear_view(const MeshValue *v);
MESH_PRIVATE bool mesh_discrete_bit_at(const uint64_t *p, size_t i);
MESH_PRIVATE void mesh_discrete_set_bit(uint64_t *p, size_t i);
MESH_PRIVATE bool mesh_discrete_augmented_bytes(size_t rows, size_t words, size_t *stride, size_t *bytes);
MESH_PRIVATE MeshApiStatus mesh_discrete_probe_linear(const MeshBuiltinRoute *r,
                                                      const MeshMetadata *const *in, const MeshRequest *req,
                                                      MeshMetadata *out, MeshApiBound *b);
MESH_PRIVATE size_t mesh_discrete_eliminate(uint8_t *a, size_t m, size_t n, const size_t *order, size_t cols);
MESH_PRIVATE bool mesh_discrete_inconsistent(const uint8_t *a, size_t m, size_t n);
/* The final word of each row stores its right-hand side separately from
 * the packed coefficients. Elimination changes the two together. */
MESH_PRIVATE size_t mesh_discrete_eliminate_packed(uint64_t *rows, size_t m, size_t stride,
                                                   const size_t *order, size_t cols, bool reduced);
/* On success, the caller owns *out and frees exactly *bytes through ctx. */
MESH_PRIVATE MeshApiStatus mesh_discrete_copy_packed_rows(MeshContext *ctx, LinearView x, bool image,
                                                          const MeshAttr *target, uint64_t **out,
                                                          size_t *stride, size_t *bytes);
MESH_PRIVATE MeshApiStatus mesh_discrete_run_packed_count(MeshContext *ctx, LinearView x, bool image,
                                                          const MeshAttr *target, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_discrete_run_linear(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                    const MeshValue *const *in, const MeshRequest *req,
                                                    MeshValue **out);
/* With NULL offsets, every axis has the same certified cardinality. */
MESH_PRIVATE MeshApiStatus mesh_discrete_product_count(MeshContext *, size_t, const uint64_t *,
                                                       uint64_t, MeshNum *);
MESH_PRIVATE MeshApiStatus mesh_discrete_import_product(MeshContext *ctx, const void *arg, size_t size,
                                                        MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_discrete_probe_product(const MeshBuiltinRoute *r,
                                                       const MeshMetadata *const *in, const MeshRequest *req,
                                                       MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_discrete_run_product(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                     const MeshValue *const *in, const MeshRequest *req,
                                                     MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_discrete_import_control(MeshContext *ctx, const void *arg, size_t size,
                                                        MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_discrete_probe_control(const MeshBuiltinRoute *r,
                                                       const MeshMetadata *const *in, const MeshRequest *req,
                                                       MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_discrete_run_control(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                     const MeshValue *const *in, const MeshRequest *req,
                                                     MeshValue **out);
MESH_PRIVATE RelationView mesh_discrete_relation_view(const MeshValue *v);
MESH_PRIVATE MeshApiStatus mesh_discrete_import_relation(MeshContext *ctx, const void *arg, size_t size,
                                                         MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_discrete_probe_relation(const MeshBuiltinRoute *r,
                                                        const MeshMetadata *const *in, const MeshRequest *req,
                                                        MeshMetadata *out, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_discrete_run_relation(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                      const MeshValue *const *in, const MeshRequest *req,
                                                      MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_discrete_probe_legacy_control(const MeshBuiltinRoute *r,
                                                              const MeshMetadata *const *in,
                                                              const MeshRequest *req, MeshMetadata *out,
                                                              MeshApiBound *b);
MESH_PRIVATE MeshApiStatus mesh_discrete_run_legacy_control(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                            const MeshValue *const *in,
                                                            const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_discrete_probe_unary(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                                     const MeshRequest *req, MeshMetadata *out,
                                                     MeshApiBound *b);
MESH_PRIVATE MeshApiStatus mesh_discrete_run_unary(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                   const MeshValue *const *in, const MeshRequest *req,
                                                   MeshValue **out);

#endif
