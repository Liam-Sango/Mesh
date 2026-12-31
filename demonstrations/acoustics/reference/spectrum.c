/* Exact ascending coefficients in Q[x]/(x^(W/2)+1), x = exp(-2pi i/W).
 * Compare against a direct quadrature and ordinary complex division at W=4. */
#include "experiment.h"

enum { MAX_HALF = 4 };
typedef struct { Q c[MAX_HALF]; } Poly;
typedef struct { Poly n, d; bool defined, phase; } Ratio;

static void term(Poly *p, int w, int exponent, Q x)
{
    const int e = exponent % w, j = e % (w / 2);
    p->c[j] = add(p->c[j], e < w / 2 ? x : neg(x));
}

static Poly spectrum(const Q *v, int w, int k)
{
    Poly p = {0};
    for (int i = 0; i < w; ++i)
        term(&p, w, k * i, v[i]);
    return p;
}

static Poly norm(Poly p, int w)
{
    Poly q = {0};
    for (int i = 0; i < w / 2; ++i)
        for (int j = 0; j < w / 2; ++j)
            term(&q, w, w + i - j, mul(p.c[i], p.c[j]));
    return q;
}

static bool zero(Poly p, int w)
{
    for (int i = 0; i < w / 2; ++i)
        if (p.c[i].num)
            return false;
    return true;
}

static Ratio ratio(Poly n, Poly d, int w)
{
    const bool valid = !zero(d, w);
    return (Ratio){n, d, valid, valid && !zero(n, w)};
}

static bool quadrature(Poly y, const Q *v, int k)
{
    const Q even = k == 1 ? sub(v[0], v[2]) : add(v[0], v[2]);
    const Q odd = k == 1 ? sub(v[1], v[3]) : add(v[1], v[3]);
    return eq(y.c[0], k == 1 ? even : k ? sub(even, odd) : add(even, odd)) &&
           eq(y.c[1], k == 1 ? odd : num(0));
}

/* Exact rational preview at a quarter bin, including the conjugate
 * denominator. Check (re + i im)*denominator = numerator independently. */
static bool divide(Ratio r, Q *re, Q *im)
{
    const Q a = r.n.c[0], b = r.n.c[1], c = r.d.c[0], d = r.d.c[1];
    const Q scale = add(sq(c), sq(d));
    if (!r.defined || !scale.num)
        return false;
    *re = over(add(mul(a, c), mul(b, d)), scale);
    *im = over(sub(mul(a, d), mul(b, c)), scale);
    return eq(add(mul(*re, c), mul(*im, d)), a) && eq(sub(mul(*im, c), mul(*re, d)), neg(b));
}

/* Positive root for cos(pi/4) = sin(pi/4). Isolate by exact comparisons. */
static bool eighth(void)
{
    const Q v[] = {{1,1}, {1,1}, {0}, {0}, {0}, {0}, {0}, {0}};
    const Poly p = norm(spectrum(v, 8, 1), 8);
    if (!eq(p.c[0], num(2)) || !eq(p.c[1], num(1)) || p.c[2].num || !eq(p.c[3], num(-1)))
        return false;
    Q lo = num(0), hi = num(1);
    for (int n = 0; n < 22; ++n) {
        const Q mid = mul(frac(1, 2), add(lo, hi));
        if (sub(sq(mid), frac(1, 2)).num <= 0)
            lo = mid;
        else
            hi = mid;
    }
    /* 2 + 2*cos(pi/4). Verify the enclosure against (value-2)^2=2. */
    const Q weight = sub(p.c[1], p.c[3]);
    const Q a = add(p.c[0], mul(weight, lo)), b = add(p.c[0], mul(weight, hi));
    return sub(sub(b, a), frac(1, 1000000)).num <= 0 &&
           sub(sq(sub(a, num(2))), num(2)).num <= 0 &&
           sub(sq(sub(b, num(2))), num(2)).num >= 0;
}

bool spectra(const Q screen[STEPS], const Q open[STEPS], const Q quiet[STEPS])
{
    const Q tone[] = {{1,1}, {0}, {-1,1}, {0}};
    for (int k = 0; k <= STEPS / 2; ++k) {
        const Poly silent = spectrum(quiet, STEPS, k);
        const Poly src = spectrum(tone, STEPS, k), a = spectrum(screen, STEPS, k);
        const Poly b = spectrum(open, STEPS, k);
        if (!quadrature(a, screen, k) || !quadrature(b, open, k) || !quadrature(src, tone, k))
            return false;
        const Ratio h = ratio(a, src, STEPS), r = ratio(a, b, STEPS);
        const Ratio noPhase = ratio(silent, b, STEPS);
        if (h.defined != (k == 1) || ratio(a, silent, STEPS).defined ||
            !noPhase.defined || noPhase.phase || !r.phase)
            return false;
        Q re, im;
        if (!divide(r, &re, &im))
            return false;
        const Poly n = norm(r.n, STEPS), d = norm(r.d, STEPS);
        if (n.c[1].num || d.c[1].num || !eq(over(n.c[0], d.c[0]), add(sq(re), sq(im))))
            return false;
        if (k == 1) {
            Q hr, hi;
            if (!divide(h, &hr, &hi) || hr.num || !eq(hi, frac(9, 2560)) ||
                !eq(re, frac(2115, 21481)) || !eq(im, frac(-600, 21481)) ||
                !eq(over(n.c[0], d.c[0]), frac(225, 21481)))
                return false;
            const Q hz = over(num(k), mul(num(STEPS), frac(1, 2)));
            printf("bin=" QFMT "Hz H=(" QFMT "," QFMT ") R=(" QFMT "," QFMT ") |R|^2=" QFMT "\n",
                   QARG(hz), QARG(hr), QARG(hi), QARG(re), QARG(im), QARG(over(n.c[0], d.c[0])));
        }
    }
    puts("W=4 all bins, unexcited DC/Nyquist, zero open and phase, W=8 norm enclosure");
    return eighth();
}
