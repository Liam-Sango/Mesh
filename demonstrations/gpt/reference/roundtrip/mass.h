/* Binary64 softmax with a sparse second component for positive tails.
 * A visible probability is either high[j] or mantissa * 2^exponent.
 * The latter stays factored until it multiplies a value or an adjoint. */
#ifndef GPT_ROUNDTRIP_MASS_H
#define GPT_ROUNDTRIP_MASS_H
#include "../numeric.h"

typedef struct {
    double mantissa;
    int exponent, column;
} Tail;
typedef struct {
    Tail *data;
    size_t capacity, end[T+1], total;
    int minimum;
} Tails;

void attention_mass(const double *scores, int n, double *high, Tails *);
double weighted(const Tail *, double value);
#endif
