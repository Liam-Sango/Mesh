#ifndef ACOUSTICS_REFERENCE_EXACT_H
#define ACOUSTICS_REFERENCE_EXACT_H

#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

/* Small bounded witnesses only. A zero-filled slot denotes 0/1.
 * Cross-cancel before products, fail the check before signed overflow. */
typedef struct { int64_t num, den; } Q;

static inline int64_t magnitude(int64_t x)
{
    if (x == INT64_MIN)
        abort();
    return x < 0 ? -x : x;
}

static inline int64_t gcd64(int64_t x, int64_t y)
{
    while (y) {
        const int64_t r = x % y;
        x = y;
        y = r;
    }
    return x;
}

static inline int64_t product(int64_t x, int64_t y)
{
    if (x && magnitude(y) > INT64_MAX / magnitude(x))
        abort();
    return x * y;
}

static inline int64_t lcm64(int64_t x, int64_t y)
{
    return product(x / gcd64(x, y), y);
}

static inline Q frac(int64_t n, int64_t d)
{
    if (d <= 0)
        abort();
    const int64_t g = gcd64(magnitude(n), d);
    return n ? (Q){n / g, d / g} : (Q){0};
}

static inline int64_t den(Q x) { return x.num ? x.den : 1; }
static inline Q num(int64_t n) { return frac(n, 1); }
static inline Q neg(Q a) { return frac(-a.num, den(a)); }
static inline bool eq(Q a, Q b) { return a.num == b.num && den(a) == den(b); }

static inline Q add(Q a, Q b)
{
    const int64_t d = lcm64(den(a), den(b));
    const int64_t x = product(a.num, d / den(a)), y = product(b.num, d / den(b));
    if ((y > 0 && x > INT64_MAX - y) || (y < 0 && x < -INT64_MAX - y))
        abort();
    return frac(x + y, d);
}

static inline Q sub(Q a, Q b) { return add(a, neg(b)); }

static inline Q mul(Q a, Q b)
{
    const int64_t g = gcd64(magnitude(a.num), den(b)), h = gcd64(magnitude(b.num), den(a));
    return frac(product(a.num / g, b.num / h), product(den(a) / h, den(b) / g));
}

static inline Q sq(Q a) { return mul(a, a); }

static inline Q over(Q a, Q b)
{
    return mul(a, frac(b.num < 0 ? -den(b) : den(b), magnitude(b.num)));
}

static inline int64_t scaled(Q a, int64_t scale)
{
    if (scale % den(a))
        abort();
    return product(a.num, scale / den(a));
}

#define QFMT "%" PRId64 "/%" PRId64
#define QARG(a) (a).num, den(a)

#endif
