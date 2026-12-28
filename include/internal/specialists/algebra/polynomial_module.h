#ifndef MESH_INTERNAL_POLYNOMIAL_MODULE_H
#define MESH_INTERNAL_POLYNOMIAL_MODULE_H

/* Shared polynomial storage and coefficient bounds. Keep the planned domain and precision
 * consistent with the cells initialized by execution. */

#include "core/visibility.h"
#include "api/native.h"
#include "specialists/algebra/polynomial.h"
#include "core/vector.h"

#include <mesh/formats/polynomial.h>
#include <string.h>

typedef struct {
    uint64_t exponent;
    MeshNum coefficient;
} PolyTerm;

typedef enum { POLY_ADD, POLY_MULTIPLY, POLY_DERIVATIVE } PolyOperation;

typedef struct {
    bool bounded;
} Continuous;

typedef struct {
    uint64_t *axis_ids;
    MeshValue **factors;
    MeshNum *lower, *upper;
} ContinuousView;

/* Private interface between the module dispatcher and its kernels. */
MESH_PRIVATE bool mesh_polynomial_polynomial_domain(MeshDomain domain);
MESH_PRIVATE MeshPrecision mesh_polynomial_domain_precision(MeshDomain domain);
MESH_PRIVATE MeshApiStatus mesh_polynomial_poly_meta(MeshDomain domain, size_t terms, size_t bits,
                                                     uint64_t exponent, MeshMetadata *out);
MESH_PRIVATE void mesh_polynomial_clear_poly(MeshValue *value);
MESH_PRIVATE size_t mesh_polynomial_ceil_log2(size_t n);
MESH_PRIVATE MeshApiStatus mesh_polynomial_poly_operation_bound(PolyOperation operation,
                                                                const MeshMetadata *a, const MeshMetadata *b,
                                                                MeshMetadata *out, MeshApiBound *bound, bool v2);
MESH_PRIVATE MeshApiStatus mesh_polynomial_poly_transform(MeshContext *ctx, PolyOperation operation,
                                                          const MeshValue *a, const MeshValue *b,
                                                          const MeshMetadata *meta, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_polynomial_add_to(MeshContext *ctx, MeshDomain domain, MeshNum *a,
                                                  const MeshNum *b);
MESH_PRIVATE MeshApiStatus mesh_polynomial_scalar_bound(const MeshMetadata *meta, size_t operations,
                                                        MeshApiBound *out);
MESH_PRIVATE bool mesh_polynomial_is_op(const MeshRequest *request, const char *id);
MESH_PRIVATE MeshApiStatus mesh_polynomial_probe_univariate(const MeshBuiltinRoute *route,
                                                            const MeshMetadata *const *in,
                                                            const MeshRequest *request, MeshMetadata *out,
                                                            MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_polynomial_run_univariate(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                          const MeshValue *const *in,
                                                          const MeshRequest *request, MeshValue **out);
MESH_PRIVATE ContinuousView mesh_polynomial_continuous_view(const MeshValue *value);
MESH_PRIVATE void mesh_polynomial_clear_continuous(MeshValue *value);
MESH_PRIVATE MeshApiStatus mesh_polynomial_import_continuous(MeshContext *ctx,
                                                             const MeshContinuousCpInput *input,
                                                             MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_polynomial_probe_continuous(const MeshBuiltinRoute *route,
                                                            const MeshMetadata *const *in,
                                                            const MeshRequest *req, MeshMetadata *out,
                                                            MeshApiBound *bound, bool v2);
MESH_PRIVATE MeshApiStatus mesh_polynomial_run_continuous(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                          const MeshValue *const *in,
                                                          const MeshRequest *request, MeshValue **out);

#endif
