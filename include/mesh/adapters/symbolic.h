#ifndef MESH_ADAPTERS_SYMBOLIC_H
#define MESH_ADAPTERS_SYMBOLIC_H
#include <mesh/formats/polynomial.h>
#include <mesh/formats/symbolic.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Inputs and policies are borrowed for the call. Returned values belong to the
 * caller and must be released. On failure, output pointers are unchanged. */

/** Import `MeshUnivariateInput` as `polynomial.univariate@1`. */
MESH_PUBLIC MeshApiStatus mesh_symbolic_polynomial(MeshContext *, const MeshUnivariateInput *, MeshValue **);

/** Request the univariate `calculus.partial` operation without an axis attribute. */
MESH_PUBLIC MeshApiStatus mesh_symbolic_derivative(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Request `polynomial.evaluate` with polynomial first and point second. Use the scalar domain
 * admitted by the polynomial route. */
MESH_PUBLIC MeshApiStatus mesh_symbolic_evaluate(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Import a sparse Boolean-coordinate polynomial with canonical packed monomial supports. */
MESH_PUBLIC MeshApiStatus mesh_symbolic_boolean_polynomial(MeshContext *ctx, const MeshSymbolicInput *input,
                                               MeshValue **out);

/** Import a sparse Walsh spectrum with canonical packed character supports. */
MESH_PUBLIC MeshApiStatus mesh_symbolic_walsh(MeshContext *ctx, const MeshSymbolicInput *input, MeshValue **out);

/** Evaluate a Boolean-coordinate polynomial or Walsh spectrum at a bit string in axis order. */
MESH_PUBLIC MeshApiStatus mesh_symbolic_evaluate_bits(MeshContext *ctx, const MeshValue *function,
                                          const uint64_t *indices, size_t count, const MeshPolicy *policy,
                                          MeshValue **out);

/** Convert a Z or Q Boolean-coordinate polynomial to an exact Q Walsh spectrum under the subset
 * expansion caps. */
MESH_PUBLIC MeshApiStatus mesh_symbolic_to_walsh(MeshContext *ctx, const MeshValue *polynomial,
                                     const MeshPolicy *policy, MeshValue **out);

/** Differentiate the canonical polynomial at the supplied axis ID. The selected route
 * determines supported coefficient domains. */
MESH_PUBLIC MeshApiStatus mesh_symbolic_partial(MeshContext *ctx, const MeshValue *function, uint64_t axis,
                                    const MeshPolicy *policy, MeshValue **out);

/** Integrate a univariate polynomial between two scalar endpoints. Use Q endpoints for exact
 * integration or compatible interval endpoints under an enclosed policy. */
MESH_PUBLIC MeshApiStatus mesh_symbolic_definite_integral(MeshContext *ctx, const MeshValue *polynomial,
                                              const MeshValue *lower, const MeshValue *upper,
                                              const MeshPolicy *policy, MeshValue **out);
#ifdef __cplusplus
}
#endif
#endif
