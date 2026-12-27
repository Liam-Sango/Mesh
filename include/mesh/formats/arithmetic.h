#ifndef MESH_FORMATS_ARITHMETIC_H
#define MESH_FORMATS_ARITHMETIC_H

#include <mesh/mesh.h>

/* Little-endian base-2^32 magnitude, with sign -1, 0, or 1.
 * Zero has no limbs. A nonzero magnitude has a nonzero last limb. */
typedef struct {
    int sign;
    size_t limb_count;
    const uint32_t *limbs;
} MeshIntegerInput;

/* Only the field(s) for the format's domain are read. Q uses a positive
 * denominator. Min-plus uses an exact rational or the infinity sentinel.
 * A zero-initialized denominator represents 1 for integer convenience. */
typedef struct {
    MeshIntegerInput numerator, denominator;
    MeshInterval interval;
    bool positive_infinity;
} MeshNumberInput;

/** One nonzero signed coefficient multiplied by two raised to exponent. */
typedef struct {
    uint64_t exponent;
    MeshIntegerInput coefficient;
} MeshDyadicTermInput;

/** count.dyadic_sparse@1 sums the terms in strictly increasing exponent order.
 * An empty sum represents zero. */
typedef struct {
    size_t term_count;
    const MeshDyadicTermInput *terms;
} MeshDyadicCountInput;

/* Used by bit and index vector results and typed vector import. */
typedef struct {
    size_t length;
    const uint64_t *data;
} MeshU64VectorInput;

#endif
