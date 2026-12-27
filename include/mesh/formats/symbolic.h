#ifndef MESH_FORMATS_SYMBOLIC_H
#define MESH_FORMATS_SYMBOLIC_H
#include <mesh/formats/arithmetic.h>
/* axis_ids are strictly increasing; supports are term-major packed words,
 * ceil(axis_count/64) per term. Bit i identifies axis_ids[i]. Supports are
 * strictly increasing in lexicographic word order; duplicate supports,
 * zero coefficients and nonzero padding bits are invalid. Arrays are copied.
 * Empty support is the constant term, including for zero dimensions.
 *
 * function.evaluate: `indices` is a U64_LIST of 0/1 values in axis order.
 * calculus.partial: `axis` is a U64 axis ID.
 * distribution.expectation: `numerators`, `denominators` are U64_LISTs
 * in axis order, specifying independent Bernoulli probabilities; each
 * denominator is nonzero and each numerator is no larger than it.
 * calculus.box_integral: `lower_numerators`, `lower_denominators`,
 * `upper_numerators`, `upper_denominators` are U64_LISTs in axis order.
 * Numerators use zigzag encoding (0,1,2,3 represent 0,-1,1,-2), and
 * denominators must be positive. Each lower bound must not exceed upper.
 * spectral.noise: `numerator` is I64 and `denominator` is U64; the latter
 * is positive and the ratio must lie in [-1,1].
 */
typedef struct {
    size_t axis_count, term_count;
    const uint64_t *axis_ids, *supports;
    const MeshNumberInput *coefficients;
    MeshDomain domain;
} MeshSymbolicInput;
#endif
