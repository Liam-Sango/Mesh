/* Independent full-grid oracle. Keep one velocity per open bond and one
 * per exposed zero-pressure face. Accumulate signed endpoint fluxes.
 * No tile coordinates, gathered rows, pressure history or common scale. */
#include "experiment.h"

static int other(int i, int a)
{
    const int x = i % WIDTH;
    return a == 1 ? i + 1 - (x == WIDTH - 1 ? WIDTH : 0) : (i + WIDTH) % SITES;
}

static Q impulse(const Scene *s, const Frame *f, int i, int j, Q rho)
{
    return over(mul(s->dt, sub(f->p[i], j < 0 ? num(0) : f->p[j])), mul(s->h, rho));
}

Ledger direct(const Scene *s, Frame *f, int t)
{
    Q flux[SITES] = {0};
    for (int i = 0; i < SITES; ++i) {
        const Site c = s->site[i];
        for (int a = 0; a < 4; ++a) {
            if (c.face[a] != ZERO && (c.face[a] != LINK || !(a % 2)))
                continue;
            const int j = c.face[a] == ZERO ? -1 : other(i, a);
            const Q rho = j < 0 ? c.rho : over(add(c.rho, s->site[j].rho), num(2));
            const Q v = add(f->v[i][a], impulse(s, f, i, j, rho));
            f->v[i][a] = v;
            flux[i] = add(flux[i], v);
            if (j >= 0) {
                flux[j] = sub(flux[j], v);
                f->v[j][a-1] = neg(v);
            }
        }
    }
    Ledger l = {0};
    const Q half = over(sq(s->h), num(2));
    for (int i = 0; i < SITES; ++i) {
        const Site c = s->site[i];
        const Q compliance = over(num(1), mul(c.rho, sq(c.speed)));
        const Q bulk = over(mul(c.damping, s->dt), num(2));
        Q wall = num(0);
        for (int a = 0; a < 4; ++a)
            if (c.face[a] == IMP)
                wall = add(wall, over(s->dt, mul(num(2), mul(c.z, s->h))));
        const Q g = add(wall, bulk);
        /* Independent interval expansion, including both edited periods. */
        const int original[] = {1, 0, -1, 0}, two[] = {1, -1, 1, -1}, four[] = {1, 1, -1, -1};
        const int tone = s->square ? (s->period == 2 ? two[t] : four[t]) : original[t];
        const Q src = add(t ? num(0) : c.mask[0], mul(num(tone), c.mask[1]));
        const Q old = f->p[i];
        const Q net = sub(src, mul(over(s->dt, s->h), flux[i]));
        f->p[i] = over(add(mul(sub(compliance, g), old), net), add(compliance, g));
        const Q sum = add(old, f->p[i]);
        l.work = add(l.work, mul(half, mul(src, sum)));
        l.bulk = add(l.bulk, mul(half, mul(bulk, sq(sum))));
        l.boundary = add(l.boundary, mul(half, mul(wall, sq(sum))));
        l.stored = add(l.stored, mul(half, mul(compliance, sq(f->p[i]))));
    }
    for (int i = 0; i < SITES; ++i) {
        const Site c = s->site[i];
        for (int a = 0; a < 4; ++a) {
            if (c.face[a] != ZERO && (c.face[a] != LINK || !(a % 2)))
                continue;
            const int j = c.face[a] == ZERO ? -1 : other(i, a);
            const Q rho = j < 0 ? c.rho : over(add(c.rho, s->site[j].rho), num(2));
            const Q mid = f->v[i][a];
            const Q preview = add(mid, impulse(s, f, i, j, rho));
            l.stored = add(l.stored, mul(half, mul(rho, mul(mid, preview))));
        }
    }
    return l;
}
