#ifndef MESH_API_POLYNOMIAL_H
#define MESH_API_POLYNOMIAL_H

/* Polynomial entry points used across modules. Inputs are borrowed. Sampling and differentiation
 * must respect the coefficient domain carried by the value. */

#include "core/numeric.h"
#include <mesh/formats/polynomial.h>

MeshApiStatus mesh_polynomial_import(MeshContext *, const MeshUnivariateInput *, MeshValue **);
MeshApiStatus mesh_polynomial_sample(MeshContext *, MeshDomain, const MeshValue *, const MeshNum *,
                                     const MeshNum *, MeshNum *);
MeshApiStatus mesh_polynomial_derivative(MeshContext *, const MeshValue *, MeshValue **);
MeshApiStatus mesh_polynomial_derivative_bound(const MeshMetadata *, MeshMetadata *, MeshApiBound *);
MeshApiStatus mesh_polynomial_match_interval_coefficients(MeshContext *, const MeshValue *, const MeshValue *,
                                                            uint64_t through_exponent);
MeshApiStatus mesh_polynomial_sample_bound(MeshDomain, size_t terms, size_t coefficient_bits,
                                           uint64_t degree, size_t point_bits, bool integral, size_t *bits,
                                           size_t *operations);

#endif
