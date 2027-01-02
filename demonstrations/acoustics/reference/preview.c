/* Rational outward rounding to units of 2^-bits. Every bound is a
 * signed integer. The two passes use 16 and 32 bits in this fixture. */
#include "experiment.h"

typedef struct { int64_t l, h; } Interval;
typedef struct { Interval re, im; } Box;
typedef enum { READY, UNSAFE, WIDE } Status;

static int64_t rounded(uint64_t q, bool tail, bool negative, bool upper)
{
    if (q >= INT64_MAX)
        abort();
    const int64_t m = (int64_t)q + (tail && (upper != negative));
    return negative ? -m : m;
}

/* Split each operand at the binary point before forming the product.
 * The only unsigned low-limb product is strictly smaller than 2^64. */
static int64_t scaled_product(int64_t x, int64_t y, int bits, bool upper)
{
    const int64_t a = magnitude(x), b = magnitude(y), s = INT64_C(1) << bits;
    const uint64_t low = (uint64_t)(a % s) * (uint64_t)(b % s);
    const uint64_t high = (uint64_t)product(a / s, b) + (uint64_t)product(a % s, b / s);
    if (high > INT64_MAX)
        abort();
    return rounded(high + (low >> bits), low % s != 0, (x < 0) != (y < 0), upper);
}

/* Long division avoids left-shifting a full numerator. */
static int64_t scaled_divide(int64_t x, int64_t y, int bits, bool upper)
{
    if (y <= 0)
        abort();
    const uint64_t a = (uint64_t)magnitude(x), b = (uint64_t)y;
    uint64_t q = a / b, r = a % b;
    for (int j = 0; j < bits; ++j) {
        if (q > INT64_MAX / 2)
            abort();
        r *= 2;
        q = 2*q + (r >= b);
        if (r >= b)
            r -= b;
    }
    return rounded(q, r != 0, x < 0, upper);
}

static Interval exact(Q x, int bits)
{
    return (Interval){scaled_divide(x.num, den(x), bits, false),
                      scaled_divide(x.num, den(x), bits, true)};
}

static Interval minus(Interval a)
{
    return (Interval){-a.h, -a.l};
}

static Interval plus(Interval a, Interval b)
{
    return (Interval){add(num(a.l), num(b.l)).num, add(num(a.h), num(b.h)).num};
}

static Interval corners(Interval a, Interval b, int bits, bool divide)
{
    const int64_t x[] = {a.l, a.h}, y[] = {b.l, b.h};
    Interval r = {INT64_MAX, -INT64_MAX};
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 2; ++j) {
            const int64_t l = divide ? scaled_divide(x[i], y[j], bits, false)
                                     : scaled_product(x[i], y[j], bits, false);
            const int64_t h = divide ? scaled_divide(x[i], y[j], bits, true)
                                     : scaled_product(x[i], y[j], bits, true);
            if (l < r.l)
                r.l = l;
            if (h > r.h)
                r.h = h;
        }
    return r;
}

static Box multiply(Box x, Box y, int bits)
{
    const Interval ac = corners(x.re, y.re, bits, false);
    const Interval bd = corners(x.im, y.im, bits, false);
    const Interval ad = corners(x.re, y.im, bits, false);
    const Interval bc = corners(x.im, y.re, bits, false);
    return (Box){plus(ac, minus(bd)), plus(ad, bc)};
}

static Box horner(Poly p, int n, Box z, int bits)
{
    Box acc = {0};
    for (int j = n - 1; j >= 0; --j) {
        acc = multiply(acc, z, bits);
        acc.re = plus(acc.re, exact(p.c[j], bits));
    }
    return acc;
}

/* The upper-rounded square is <= the grid threshold exactly when
 * the true square is. Each bisection halves the current bracket. */
static int64_t root(int64_t t, int bits, bool upper)
{
    const int64_t s = INT64_C(1) << bits;
    if (!t || t == s)
        return t;
    int64_t lo = 0, hi = s;
    while (hi - lo > 1) {
        const int64_t mid = (lo + hi) / 2;
        if (scaled_product(mid, mid, bits, true) <= t)
            lo = mid;
        else
            hi = mid;
    }
    return upper ? hi : lo;
}

static Interval half_root(Interval c, int bits)
{
    const int64_t s = INT64_C(1) << bits;
    return (Interval){root((s+c.l)/2, bits, false), root((s+c.h+1)/2, bits, true)};
}

static Status attempt(Poly n, Poly d, int w, int bits, Box *out)
{
    const int64_t s = INT64_C(1) << bits;
    Box z = {{-s,-s}, {0,0}};
    for (int j = 2; j < w; j *= 2) {
        const Interval c = z.re;
        z = (Box){half_root(c, bits), minus(half_root(minus(c), bits))};
    }
    const Box a = horner(n, w / 2, z, bits), b = horner(d, w / 2, z, bits);
    const Box top = multiply(a, (Box){b.re, minus(b.im)}, bits);
    const Interval scale = plus(corners(b.re, b.re, bits, false),
                                corners(b.im, b.im, bits, false));
    if (scale.l <= 0)
        return UNSAFE;
    const Box r = {corners(top.re, scale, bits, true), corners(top.im, scale, bits, true)};
    if (r.re.h - r.re.l > s / 1000000 || r.im.h - r.im.l > s / 1000000)
        return WIDE;
    *out = r;
    return READY;
}

static int preview(Poly n, Poly d, int w, int limit, Box *out)
{
    for (int bits = 16; bits <= limit; bits *= 2)
        if (attempt(n, d, w, bits, out) == READY)
            return bits;
    return 0;
}

static bool covers(Interval interval, int bits, Q x)
{
    const int64_t s = INT64_C(1) << bits;
    return sub(x, frac(interval.l, s)).num >= 0 && sub(frac(interval.h, s), x).num >= 0;
}

bool preview_check(Poly n, Poly d, int w, Q re, Q im)
{
    Box b;
    const int bits = preview(n, d, w, 32, &b);
    return bits && covers(b.re, bits, re) && covers(b.im, bits, im);
}

bool preview_edges(Poly p, Poly norm)
{
    const Poly unit = {.c = {{1,1}}}, small = {.c = {{1,1024}}};
    Box b = {0};
    if (attempt(norm, unit, 8, 16, &b) != WIDE || preview(norm, unit, 8, 16, &b) ||
        attempt(small, small, 8, 16, &b) != UNSAFE || preview(small, small, 8, 16, &b) ||
        !preview_check(small, small, 8, num(1), num(0)) || !preview_check(p, p, 8, num(1), num(0)))
        return false;
    const int bits = preview(norm, unit, 8, 32, &b);
    if (bits != 32 || !covers(b.im, bits, num(0)))
        return false;
    /* Independent consecutive Pell approximants bracket sqrt(2). */
    Q lo = frac(22619537, 15994428), hi = frac(54608393, 38613965);
    if (sub(sq(lo), num(2)).num > 0) {
        const Q tmp = lo;
        lo = hi;
        hi = tmp;
    }
    if (sub(sq(lo), num(2)).num >= 0 || sub(sq(hi), num(2)).num <= 0 ||
        !covers(b.re, bits, add(num(2), lo)) || !covers(b.re, bits, add(num(2), hi)))
        return false;
    printf("W=8 inverse checked, corrupt witness rejected, unsafe/wide at 16, "
           "retry 32 norm=[%" PRId64 ",%" PRId64 "]/2^32, capped unresolved\n", b.re.l, b.re.h);
    return true;
}
