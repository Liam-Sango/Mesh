#ifndef MESH_INTERNAL_STRUCTURED_NUMERIC_MODULE_H
#define MESH_INTERNAL_STRUCTURED_NUMERIC_MODULE_H

/* Shared structured numeric routes. Each operation must include temporary arithmetic storage and
 * retained result cells in its resource estimate. */

#include "core/visibility.h"
#include "api/native.h"
#include "core/vector.h"
#include <mesh/formats/polynomial.h>
#include <mesh/formats/structured_numeric.h>
#include <string.h>

/* Private interface between the module dispatcher and its kernels. */
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_field_import(MeshContext *ctx, const char *id,
                                                                const void *data, size_t size,
                                                                MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_field_probe(const MeshBuiltinRoute *route,
                                                               const MeshMetadata *const *in,
                                                               const MeshRequest *req, MeshMetadata *out,
                                                               MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_field_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                             const MeshValue *const *in,
                                                             const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_interp_probe(const MeshBuiltinRoute *route,
                                                                const MeshMetadata *const *in,
                                                                const MeshRequest *req, MeshMetadata *out,
                                                                MeshApiBound *bound);
MESH_PRIVATE void mesh_structured_numeric_interp_clear(MeshValue *v);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_interp_import(MeshContext *ctx, const void *input,
                                                                 size_t size, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_interp_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                              const MeshValue *const *in,
                                                              const MeshRequest *req, MeshValue **out);
MESH_PRIVATE bool mesh_structured_numeric_num_positive(MeshDomain d, const MeshNum *x);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_ridge_import(MeshContext *ctx, const void *raw,
                                                                size_t size, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_nacc(MeshContext *ctx, MeshDomain d, MeshNum *dst,
                                                        const MeshNum *a, const MeshNum *b, bool subtract);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_small_solve(MeshContext *ctx, MeshDomain d, MeshNum *mat,
                                                               MeshNum *rhs, size_t n);
MESH_PRIVATE bool mesh_structured_numeric_small_system_bounds(size_t rank, size_t matrix_bits,
                                                              size_t rhs_bits, size_t *minor,
                                                              size_t *rhs_minor, size_t *update_bits);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_ridge_probe(const MeshBuiltinRoute *route,
                                                               const MeshMetadata *const *in,
                                                               const MeshRequest *req, MeshMetadata *out,
                                                               MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_ridge_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                             const MeshValue *const *in,
                                                             const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_wood_import(MeshContext *ctx, const void *raw, size_t size,
                                                               MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_wood_probe(const MeshBuiltinRoute *route,
                                                              const MeshMetadata *const *in,
                                                              const MeshRequest *req, MeshMetadata *out,
                                                              MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_structured_numeric_wood_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                            const MeshValue *const *in,
                                                            const MeshRequest *req, MeshValue **out);

#endif
