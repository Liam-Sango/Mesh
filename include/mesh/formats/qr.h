#ifndef MESH_FORMATS_QR_H
#define MESH_FORMATS_QR_H
#include <mesh/formats/arithmetic.h>

/* linear.qr_schedule@1. For 0 < columns <= rows, order is a permutation
 * of the original columns. Both offset arrays have columns+1 entries,
 * from zero to the corresponding index count. Each slice is strictly
 * increasing. At step j, list the physical rows of its front, and the
 * prior steps i < j contributing to that front. Include every earlier
 * front touching the original column order[j]. Include all rows of that
 * column and all rows of every listed prior front. Supersets are allowed.
 *
 * linear.qr_factor(linear.csr@1 over Q, schedule) returns linear.qr@1
 * with A[:,order] = U R, R unit upper triangular and U^T U = D positive
 * diagonal. A zero pivot returns MESH_GUARANTEE. Standard thin QR is
 * (U D^(-1/2)) (D^(1/2) R). Storing D avoids irrational normalization.
 * linear.qr_norms(factor) returns diag(D). linear.qr_apply(factor,x)
 * returns U x and linear.qr_transpose(factor,b) returns U^T b, all in
 * step order for column coordinates. linear.qr_solve(factor,b) returns
 * the least-squares solution in original column order. All vectors are
 * vector.number@1 over Q with consecutive labels starting at zero.
 *
 * For A = {{1,1},{1,0},{0,1}}, supply rows=3, columns=2, order={0,1},
 * row_offsets={0,2,5}, row_indices={0,1,0,1,2}, prior_offsets={0,0,1},
 * prior_indices={0}, row_count=5, prior_count=1. The squared norms are
 * (2,3/2), and solving for b=(3,1,2) gives (1,2). */
typedef struct {
    size_t rows, columns;
    const size_t *order, *row_offsets, *row_indices, *prior_offsets, *prior_indices;
    size_t row_count, prior_count;
} MeshQrScheduleInput;
#endif
