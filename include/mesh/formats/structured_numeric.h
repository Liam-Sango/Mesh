#ifndef MESH_FORMATS_STRUCTURED_NUMERIC_H
#define MESH_FORMATS_STRUCTURED_NUMERIC_H
#include <mesh/formats/arithmetic.h>

/* S40: polynomial.interpolate accepts two vector.number@1 operands, nodes
 * and corresponding values, of equal nonzero length and matching labels.
 * Their domain must be Q or interval. Nodes must be distinct or certified
 * disjoint for intervals. The result is polynomial.newton@1. Evaluate with
 * polynomial.evaluate and a scalar of the same domain. Convert with
 * polynomial.to_monomial to polynomial.univariate@1. */

typedef struct {
    MeshDomain domain;
    size_t length;
    const MeshNumberInput *nodes, *coefficients;
} MeshNewtonPolynomialInput;

/* system.woodbury@1: A0 is dimension x dimension, U, V and W
 * are dimension x rank, and C is rank x rank, all row-major; f and x0
 * have dimension entries. Imported rational base solves are checked exactly.
 * system.solve_updated returns the solution vector, and system.observe takes
 * this descriptor and a labelled observation vector, returning its dot product.
 * `system.woodbury@1/enclosed-input` accepts the same exact Q input,
 * verifies it exactly, then encloses all coefficients for interval execution.
 */
typedef struct {
    MeshDomain domain;
    size_t dimension, rank;
    const MeshNumberInput *a0, *u, *v, *c, *f, *w, *x0;
} MeshWoodburyInput;

/* linear.design_low_rank@1. U is rows x rank and V is columns x rank,
 * row-major. y has rows entries; lambda must be strictly positive.
 * optimization.ridge_solve returns a numeric vector of columns entries.
 * optimization.loss accepts the design and a same-domain weight vector. */
typedef struct {
    MeshDomain domain;
    size_t rows, columns, rank;
    const MeshNumberInput *u, *v, *y;
    MeshNumberInput lambda;
} MeshRidgeDesignInput;

/* signal.modular@1: coefficients in the fixed prime field F_998244353.
 * Entries must be canonical residues. Arrays are copied on import.
 * spectral.ntt accepts optional BOOL inverse (default false), and requires
 * a nonempty power-of-two length at most 2^23. signal.convolve takes two
 * signals and computes their linear convolution. Export with array/u32. */
typedef struct {
    size_t length;
    const uint32_t *coefficients;
} MeshModularSignalInput;
#endif
