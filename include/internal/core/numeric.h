#ifndef MESH_API_NUMERIC_H
#define MESH_API_NUMERIC_H

/* Numeric cells can own heap storage. Initialize destinations before use, clear each owner once
 * and use mesh_num_copy for independent copies. Domain selects the active arithmetic
 * representation. */

#include "api/value.h"
#include <mesh/formats/arithmetic.h>

typedef struct {
    int sign;
    size_t size, capacity;
    uint32_t small[2];
    uint32_t *heap;
} MeshInteger;

typedef struct {
    MeshInteger numerator, denominator;
    MeshInterval interval;
    bool positive_infinity;
} MeshNum;

/* Tracks an exact u64 LCM when possible, then an upper bound on the binary
 * logarithm of a common denominator. Initialize with .lcm = 1. */
typedef struct {
    uint64_t lcm;
    size_t fallback_log2;
} MeshDenominatorBound;

uint64_t mesh_num_gcd_u64(uint64_t a, uint64_t b);
void mesh_num_denominator_add_u64(MeshDenominatorBound *bound, uint64_t denominator);
void mesh_num_denominator_add(MeshDenominatorBound *bound, const MeshNum *value);
size_t mesh_num_denominator_log2(MeshDenominatorBound bound);

/* Numbers own their limbs. Initialize temporaries with {0}. Operations
 * leave output untouched on failure. Output must be empty and distinct
 * from operand(s). Assignment moves ownership. A zero denominator means 1. */
void mesh_num_clear(MeshContext *ctx, MeshNum *value);
MeshApiStatus mesh_num_import(MeshContext *ctx, MeshDomain domain, const MeshNumberInput *input,
                              MeshNum *out);
MeshApiStatus mesh_num_i64(MeshContext *ctx, MeshDomain domain, int64_t value, MeshNum *out);
MeshApiStatus mesh_num_u64(MeshContext *ctx, MeshDomain domain, uint64_t value, MeshNum *out);
MeshApiStatus mesh_num_copy(MeshContext *ctx, const MeshNum *value, MeshNum *out);
size_t mesh_num_bits(MeshDomain domain, const MeshNum *value);
bool mesh_num_is_zero(MeshDomain domain, const MeshNum *value);
MeshApiStatus mesh_num_get_i64(MeshDomain domain, const MeshNum *value, int64_t *out);
MeshApiStatus mesh_num_add(MeshContext *, MeshDomain, const MeshNum *, const MeshNum *, MeshNum *);
MeshApiStatus mesh_num_sub(MeshContext *, MeshDomain, const MeshNum *, const MeshNum *, MeshNum *);
MeshApiStatus mesh_num_mul(MeshContext *, MeshDomain, const MeshNum *, const MeshNum *, MeshNum *);
MeshApiStatus mesh_num_div(MeshContext *, MeshDomain, const MeshNum *, const MeshNum *, MeshNum *);
MeshApiStatus mesh_num_neg(MeshContext *, MeshDomain, const MeshNum *, MeshNum *);
MeshApiStatus mesh_num_pow(MeshContext *, MeshDomain, const MeshNum *, uint64_t, MeshNum *);
MeshApiStatus mesh_num_compare(MeshContext *, MeshDomain, const MeshNum *, const MeshNum *, int *);
MeshApiStatus mesh_num_shift(MeshContext *, const MeshNum *, uint64_t, MeshNum *);
MeshApiStatus mesh_num_enclose(MeshContext *, const MeshNum *, MeshInterval *);
MeshApiStatus mesh_num_to_f64(MeshContext *, MeshDomain, const MeshNum *, double *);
bool mesh_num_f64_bound(size_t bits, size_t *work, size_t *scratch);
/* A bound on one scalar operation, including reduction for rational division,
 * and on its temporary storage. bits bounds operand and output widths. */
bool mesh_num_bound(MeshDomain domain, size_t bits, size_t *work, size_t *scratch);

/* Heap-owned storage of a canonical coefficient, excluding its MeshNum. */
bool mesh_num_heap_bound(MeshDomain domain, size_t bits, size_t count, size_t *bytes);
size_t mesh_num_heap_bytes(const MeshNum *value);

MeshKind mesh_num_kind(MeshDomain domain);
MeshMetadata mesh_native_scalar_metadata(MeshDomain domain, size_t bits);
MeshApiStatus mesh_native_number(MeshContext *, MeshDomain, const MeshNum *, MeshValue **);
MeshApiStatus mesh_native_read_number(const MeshValue *, MeshNum *); /* borrowed limbs */

#endif
