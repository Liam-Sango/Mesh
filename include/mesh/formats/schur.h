#ifndef MESH_FORMATS_SCHUR_H
#define MESH_FORMATS_SCHUR_H

#include <mesh/formats/arithmetic.h>

/* linear.schur@1. Exact rational block arrow matrix. With b boundary
 * coordinates y and block_count independent interiors x_i of sizes k_i,
 * the equations are B y + sum D_i x_i = g and A_i x_i + C_i y = f_i.
 * Supply row-major B (b*b), then A (k*k), C (k*b), D (b*k) for each
 * interior in sizes order. All counts and sizes must be positive.
 * The Q vector.number@1 RHS has canonical labels and order g, f_0, ...
 * linear.condense returns row-major [S | h] for the reduced system S y = h.
 * linear.schur_solve returns y, or x_i with the zero-based U64 block attribute.
 * Each result is a Q vector.number@1 with labels starting at zero. */
typedef struct {
    size_t boundary, block_count;
    const size_t *sizes;
    const MeshNumberInput *entries;
    size_t entry_count;
} MeshSchurInput;

#endif
