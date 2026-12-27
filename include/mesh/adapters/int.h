#ifndef MESH_ADAPTERS_INT_H
#define MESH_ADAPTERS_INT_H
#include <mesh/formats/discrete.h>
#include <mesh/formats/arithmetic.h>
#include <mesh/formats/legacy.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Inputs and policies are borrowed for the call. Returned values belong to the
 * caller and must be released. On failure, output pointers are unchanged. */

/** Import `MeshConstraintsInput` as `bool.constraints@1` with packed GF(2) rows and bias. */
MESH_PUBLIC MeshApiStatus mesh_int_constraints(MeshContext *, const MeshConstraintsInput *, MeshValue **);

/** Request `constraints.count` for the supplied constraints and receive an exact symbolic
 * count. */
MESH_PUBLIC MeshApiStatus mesh_int_count(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Request `constraints.witness`. The result gives an assignment in the variable axis order. An
 * infeasible system can return `MESH_INVALID`. */
MESH_PUBLIC MeshApiStatus mesh_int_witness(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Import a checked signed 64-bit affine map. */
MESH_PUBLIC MeshApiStatus mesh_int_affine(MeshContext *ctx, const MeshIntegerAffine *input, MeshValue **out);

/** Import a checked affine pipeline at a fixed power-of-two modulus. Stages execute in their
 * array order. */
MESH_PUBLIC MeshApiStatus mesh_int_modular_affine(MeshContext *ctx, const MeshModularAffineInput *input,
                                      MeshValue **out);

/** Compose the outer map after the inner map. Domains, ordered axes and modular widths must
 * satisfy the selected route. */
MESH_PUBLIC MeshApiStatus mesh_int_compose(MeshContext *ctx, const MeshValue *outer, const MeshValue *inner,
                               const MeshPolicy *policy, MeshValue **out);

/** Compare legacy affine maps modulo 2^bits. The result contains exact agreement and
 * disagreement counts and a witness when the maps differ. */
MESH_PUBLIC MeshApiStatus mesh_int_compare_affine(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                      uint64_t bits, const MeshPolicy *policy, MeshValue **out);

/** Compare two width-bound modular affine maps of equal width. Returns symbolic counts and, on
 * disagreement, a witness. */
MESH_PUBLIC MeshApiStatus mesh_int_compare_modular(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                       const MeshPolicy *policy, MeshValue **out);

/** Import an exact sparse dyadic count with signed coefficients in increasing exponent order. */
MESH_PUBLIC MeshApiStatus mesh_int_dyadic_count(MeshContext *ctx, const MeshDyadicCountInput *input, MeshValue **out);

/** Compare symbolic counts exactly and return −1, zero or 1. The cost of certifying order is
 * subject to the context budget. */
MESH_PUBLIC MeshApiStatus mesh_int_compare_counts(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                      const MeshPolicy *policy, MeshValue **out);

/** Import a labelled packed GF(2) affine map. */
MESH_PUBLIC MeshApiStatus mesh_int_binary_affine(MeshContext *ctx, const MeshAffineGF2Input *input, MeshValue **out);

/** Evaluate a Boolean map at one zero or one per input axis in order. The result contains bits
 * in output-axis order. */
MESH_PUBLIC MeshApiStatus mesh_int_evaluate_bits(MeshContext *ctx, const MeshValue *map, const uint64_t *input,
                                     size_t count, const MeshPolicy *policy, MeshValue **out);
#ifdef __cplusplus
}
#endif
#endif
