#ifndef MESH_FORMATS_BLOCKS_H
#define MESH_FORMATS_BLOCKS_H
#include <mesh/formats/arithmetic.h>

/* linear.bareiss@1 prepares a nonempty square rational matrix for
 * linear.determinant and linear.solve. All matrices in these records
 * are row-major, each with matrix_count = dimension squared. Vector
 * arguments use vector.number@1 over Q with labels 0,...,dimension-1. */
typedef struct {
    size_t dimension;
    const MeshNumberInput *a;
    size_t matrix_count;
} MeshBareissInput;

/* linear.blocks@1 checks VU = I and derives the blocks of VAU.
 * Strictly increasing offsets include both 0 and dimension. In addition
 * to determinant and solve, supports linear.block_apply and linear.block_trace.
 * Both formats admit singular matrices for all operations except solve. */
typedef struct {
    size_t dimension;
    const MeshNumberInput *a, *u, *v;
    size_t matrix_count;
    const size_t *offsets;
    size_t offset_count;
} MeshBlocksInput;
#endif
