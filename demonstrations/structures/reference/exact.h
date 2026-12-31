#ifndef STRUCTURES_EXACT_H
#define STRUCTURES_EXACT_H

#include "check.h"

/* Fixed small rational fixtures only. Each reduced magnitude is below
 * 10^8. Enforce the limit after every arithmetic operation and read. */
typedef struct {
    int64_t n, d;
} Q;

Q fraction(int64_t n, int64_t d);
Q integer(int n);
Q add(Q x, Q y);
Q mul(Q x, Q y);
Q sub(Q x, Q y);
Q inv_pos(Q x);
Q absq(Q x);
Q maxq(Q x, Q y);
MeshNumberInput input(Q x);
Q read_scalar(MeshValue *v);
int integral(Q x);
void checked_column(MeshValue *x, size_t n, Q *out, const char *const *want);
void read_column(MeshValue *x, size_t n, Q *out);
int axes(const int delta[3], const int reference[3], Q frame[3][3]);

void mechanical(const Q base[3]);

#endif
