/* Exact ascending coefficients in Q[x]/(x^(W/2)+1), x = exp(-2pi i/W).
 * Compare against a direct quadrature and ordinary complex division at W=4. */
#include "experiment.h"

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

/* Recursively halve the degree. P(x)P(-x) has only even powers and
 * reduces to U(y) for y=x^2. Lift U's inverse and multiply by P(-x). */
static Poly convolution(Poly p, Poly q, int n)
{
    Poly c = {0};
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
            term(&c, 2*n, i+j, mul(p.c[i], q.c[j]));
    return c;
}

static bool inverse(Poly p, int n, Poly *out)
{
    if (n == 1) {
        if (!p.c[0].num)
            return false;
        out->c[0] = over(num(1), p.c[0]);
        return true;
    }
    Poly alt = p, folded = {0}, lower = {0}, lift = {0};
    for (int i = 1; i < n; i += 2)
        alt.c[i] = neg(p.c[i]);
    const Poly paired = convolution(p, alt, n);
    for (int i = 0; i < n / 2; ++i) {
        if (paired.c[2*i + 1].num)
            return false;
        folded.c[i] = paired.c[2*i];
    }
    if (!inverse(folded, n/2, &lower))
        return false;
    for (int i = 0; i < n / 2; ++i)
        lift.c[2*i] = lower.c[i];
    *out = convolution(alt, lift, n);
    return true;
}

/* Check the unreduced identity P Q = 1 + (1+x^n) M. The high half
 * supplies M. Never infer silence from a failed inverse construction. */
static bool witness(Poly p, Poly q, int n)
{
    Q raw[2 * MAX_HALF] = {0};
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
            raw[i+j] = add(raw[i+j], mul(p.c[i], q.c[j]));
    for (int j = 0; j < n; ++j)
        if (!eq(raw[j], add(num(j == 0), raw[n+j])))
            return false;
    return true;
}

static bool checked(Poly p, int w)
{
    Poly q = {0};
    return zero(p, w) || (inverse(p, w/2, &q) && witness(p, q, w/2));
}

static Ratio ratio(Poly n, Poly d, int w)
{
    if (!checked(n, w) || !checked(d, w))
        abort();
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

static bool eighth(void)
{
    const Q v[] = {{1,1}, {1,1}, {0}, {0}, {0}, {0}, {0}, {0}};
    const Poly y = spectrum(v, 8, 1), p = norm(y, 8);
    Poly q = {0};
    if (!eq(p.c[0], num(2)) || !eq(p.c[1], num(1)) || p.c[2].num || !eq(p.c[3], num(-1)) ||
        !inverse(y, 4, &q) || !witness(y, q, 4) || !checked(p, 8))
        return false;
    q.c[1] = num(0);
    return !witness(y, q, 4) && preview_edges(y, p);
}

bool square_bin(const Window *w, int k)
{
    const Poly x = spectrum(w->input, STEPS, k);
    const Poly y = spectrum(w->pressure, STEPS, k);
    const Ratio h = ratio(y, x, STEPS);
    Q re, im;
    if (!quadrature(y, w->pressure, k) || !eq(x.c[0], num(k == 1 ? 2 : 4)) ||
        !eq(x.c[1], num(k == 1 ? 2 : 0)) ||
        !zero(spectrum(w->input, STEPS, 0), STEPS) || !divide(h, &re, &im) ||
        !preview_check(y, x, STEPS, re, im))
        return false;
    printf("square phase=0 fundamental=%d X=(" QFMT "," QFMT ") H=(" QFMT "," QFMT ")\n",
           k, QARG(x.c[0]), QARG(neg(x.c[1])), QARG(re), QARG(im));
    return true;
}

/* Compare the actual retained input and pressure windows with independent
 * first-order quadratures. Only the fourth pressure is nonzero here. */
bool weighted_bin(const Window *w, const Window *oracle)
{
    const Poly x = spectrum(w->input, STEPS, 1), y = spectrum(w->pressure, STEPS, 1);
    Q re, im;
    if (!quadrature(x, oracle->input, 1) || !quadrature(y, oracle->pressure, 1) ||
        !divide(ratio(y, x, STEPS), &re, &im) || re.num || !eq(im, frac(3, 2560)) ||
        !eq(im, over(sub(oracle->pressure[3], oracle->pressure[1]),
                     sub(oracle->input[0], oracle->input[2]))) ||
        !preview_check(y, x, STEPS, re, im))
        return false;
    printf("weighted bin=1/2Hz X=" QFMT " Y=i*" QFMT " H=i*" QFMT "\n",
           QARG(x.c[0]), QARG(neg(y.c[1])), QARG(im));
    return true;
}

bool spectra(const Window *screen, const Window *open, const Window *quiet)
{
    for (int k = 0; k <= STEPS / 2; ++k) {
        const Poly silent = spectrum(quiet->pressure, STEPS, k);
        const Poly src = spectrum(screen->input, STEPS, k);
        const Poly a = spectrum(screen->pressure, STEPS, k);
        const Poly b = spectrum(open->pressure, STEPS, k);
        if (!quadrature(a, screen->pressure, k) || !quadrature(b, open->pressure, k) ||
            !quadrature(src, screen->input, k))
            return false;
        const Ratio h = ratio(a, src, STEPS), r = ratio(a, b, STEPS);
        const Ratio noPhase = ratio(silent, b, STEPS);
        if (h.defined != (k == 1) || ratio(a, silent, STEPS).defined ||
            !noPhase.defined || noPhase.phase || !r.phase)
            return false;
        Q re, im;
        if (!divide(r, &re, &im) || !preview_check(a, b, STEPS, re, im))
            return false;
        const Poly n = norm(r.n, STEPS), d = norm(r.d, STEPS);
        if (n.c[1].num || d.c[1].num || !eq(over(n.c[0], d.c[0]), add(sq(re), sq(im))))
            return false;
        if (k == 1) {
            Q hr, hi;
            if (!divide(h, &hr, &hi) || hr.num || !eq(hi, frac(9, 2560)) ||
                !eq(re, frac(2115, 21481)) || !eq(im, frac(-600, 21481)) ||
                !eq(over(n.c[0], d.c[0]), frac(225, 21481)) ||
                !preview_check(a, src, STEPS, hr, hi))
                return false;
            const Q hz = over(num(k), mul(num(STEPS), screen->dt));
            printf("bin=" QFMT "Hz H=(" QFMT "," QFMT ") R=(" QFMT "," QFMT ") |R|^2=" QFMT "\n",
                   QARG(hz), QARG(hr), QARG(hi), QARG(re), QARG(im), QARG(over(n.c[0], d.c[0])));
        }
    }
    puts("W=4 all bins, unexcited DC/Nyquist, zero open and phase, W=8 norm enclosure");
    return eighth();
}
