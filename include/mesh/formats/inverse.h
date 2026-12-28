#ifndef MESH_FORMATS_INVERSE_H
#define MESH_FORMATS_INVERSE_H

#include <mesh/formats/matrix.h>

/* linear.inverse@1 stores a nonempty square rational system A and an
 * equally sized approximate left inverse M. linear.certify_inverse
 * takes this pair, a right-hand side b and a candidate x, with labels
 * 0..n-1. The rational report contains x followed by ||b-Ax||_inf,
 * q = ||I-MA||_inf and ||M(b-Ax)||_inf / (1-q). Requires q < 1. */
typedef struct {
    MeshCsrInput a, m;
} MeshInverseInput;

/* linear.cg(A,b) accepts symmetric rational CSR with positive strict
 * diagonal dominance and a canonical rational load. Required U64 attributes
 * are iterations (1..n) and jacobi (0 identity, 1 diagonal scaling).
 * Report entries are x, ||b-Ax||_inf, minimum dominance margin and
 * residual norm divided by that margin.
 *
 * linear.gmres(pair,b) requires U64 restart (1..n), cycles (positive)
 * and reorthogonalize (0 one pass, 1 two passes). M verifies the final
 * proposal using linear.certify_inverse and the same report layout.
 *
 * Both start at zero. Optional positive U64 bits (default 64) limits
 * rational widths during iteration. Exceeding it returns MESH_BUDGET.
 * Reports are exact Q vectors. Test the last entry against your error
 * tolerance before using an iterate as an approximate solution. */
#endif
