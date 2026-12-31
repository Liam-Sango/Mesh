/* Fixed plane-source and layered-room witnesses. No job parser, driver
 * state or rendering. Both use the same rectangular S21 row operator. */
#include "strip.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    size_t width, height, depth;
    int steps, denominator;
    bool screen;
} Fixture;

typedef struct {
    int64_t *now, *past, *next;
} Levels;

static int drive(int t, bool room)
{
    /* First difference of a pulse, or of the repeating table 1,0,-1,0. */
    static const int tone[] = {1, -1, -1, 1};
    return room ? tone[t % 4] : (t == 0) - (t == 1);
}

/* Four distinct strip matrices. In 2D these are source, screen below,
 * screen above and free. In 3D the four layers vary with depth. */
static void weights(const Fixture *f, Row row, size_t kind)
{
    const int d = f->denominator;
    for (size_t x = 0; x < f->width; ++x) {
        int64_t *r = row[x];
        memset(r, 0, LANES * sizeof *r);
        r[HISTORY] = -d;
        r[DRIVE] = kind == 0 ? d : 0;
        if (f->depth == 1) {
            r[WEST] = r[EAST] = r[SOUTH] = r[NORTH] = 1;
            if (f->screen && (x < f->width / 2 - 2 || x >= f->width / 2 + 2)) {
                if (kind == 1)
                    r[NORTH] = 0;
                if (kind == 2)
                    r[SOUTH] = 0;
            }
        } else {
            /* D=160. At the matched upper face gamma/m=1/4. */
            static const int lateral[] = {40, 10, 40, 32};
            static const int lower[] = {0, 15, 20, 32}, upper[] = {20, 15, 40, 0};
            r[WEST] = r[EAST] = r[SOUTH] = r[NORTH] = lateral[kind];
            r[BELOW] = lower[kind];
            r[ABOVE] = upper[kind];
            if (kind == 3)
                r[HISTORY] = -96;
        }
        r[CENTER] = d - r[HISTORY];
        for (size_t j = WEST; j <= ABOVE; ++j)
            r[CENTER] -= r[j];
    }
}

static void gather(const Fixture *f, Row row, Levels a, size_t y, size_t z, int64_t input)
{
    const size_t w = f->width, h = f->height, b = w * h;
    for (size_t x = 0; x < w; ++x) {
        const size_t i = z * b + y * w + x;
        int64_t *r = row[x];
        r[CENTER] = a.now[i];
        r[HISTORY] = a.past[i];
        r[WEST] = a.now[i - x + (x + w - 1) % w];
        r[EAST] = a.now[i - x + (x + 1) % w];
        r[SOUTH] = a.now[z * b + ((y + h - 1) % h) * w + x];
        r[NORTH] = a.now[z * b + ((y + 1) % h) * w + x];
        r[BELOW] = z ? a.now[i - b] : 0;
        r[ABOVE] = z + 1 < f->depth ? a.now[i + b] : 0;
        /* Opposed point emitters in the room, a uniform sheet in 2D. */
        r[DRIVE] = f->depth == 1 ? input :
                   (y == 1 ? ((x == 1) - (x == 5)) * input : 0);
    }
}

/* Independent flux form. Form 3D coefficients from density and speed
 * ratios, including the impedance loss, without reading the CSR. */
static int64_t expected(const Fixture *f, Levels a, size_t x, size_t y, size_t z,
                        int t, int64_t scale)
{
    const size_t w = f->width, h = f->height, b = w * h, i = z * b + y * w + x;
    const int64_t u = a.now[i], v = a.past[i];
    const int64_t left = a.now[x ? i - 1 : i + w - 1];
    const int64_t right = a.now[x + 1 == w ? i + 1 - w : i + 1];
    const int64_t down = a.now[y ? i - w : i + b - w];
    const int64_t up = a.now[y + 1 == h ? i + w - b : i + w];
    if (f->depth == 1) {
        const bool open = !f->screen || (x + 2 >= w / 2 && x < w / 2 + 2);
        const int64_t source = y == 0 && t < 2 ? (t == 0 ? scale : -scale) : 0;
        return 16 * (2 * u - v + source) + left + right - 2 * u +
               (open || y != 2 ? down - u : 0) + (open || y != 1 ? up - u : 0);
    }
    const int rho = z == 1 ? 3 : 1, speed = z == 1 ? 1 : 2;
    const int k = 10 * speed * speed;
    int64_t force = k * (left + right + down + up - 4 * u);
    if (z)
        force += (2 * rho * k / (rho + (z == 2 ? 3 : 1))) * (a.now[i - b] - u);
    if (z + 1 < f->depth)
        force += (2 * rho * k / (rho + (z == 0 ? 3 : 1))) * (a.now[i + b] - u);
    if (!z && y == 1 && (x == 1 || x == 5)) {
        static const int samples[] = {1, 0, -1, 0};
        force += (x == 1 ? 160 : -160) * scale * (samples[t % 4] - samples[(t + 3) % 4]);
    }
    const int loss = z == 3 ? 40 : 0;
    const int64_t raw = 320 * u + (loss - 160) * v + force;
    /* On the upper layer every coefficient is divisible by five. */
    return loss ? (raw / 5) * 4 : raw;
}

#ifndef AC_FLAGSHIP
/* Independent SI energy diagnostic for the small room only. Each cell
 * owns the three faces towards increasing coordinates. Top impedance
 * is a boundary loss, so it has no dynamic face velocity. */
typedef struct {
    double velocity[192][3], joules, absorbed;
} Energy;

static bool balance(Energy *e, Levels a, int t, int64_t scale)
{
    const double mass = 1.0 / (320 * 320), volume = 1.0 / 512;
    const double table[] = {1, 0, -1, 0};
    double stored = 0, work = 0, loss = 0;
    for (size_t i = 0; i < 192; ++i) {
        const size_t x = i % 8, y = (i / 8) % 6, z = i / 48;
        const double u = (double)a.now[i] / scale;
        const double p = (double)a.next[i] / (160 * scale);
        stored += (z == 1 ? mass * 4 / 3 : mass) * p * p;
        if (!z && y == 1)
            work += (u + p) * mass * table[t % 4] * ((x == 1) - (x == 5));
        if (z == 3)
            loss += (u + p) * (u + p) * mass / 4;
        const size_t face[] = {x == 7 ? i - 7 : i + 1, y == 5 ? i - 40 : i + 8, i + 48};
        for (size_t k = 0; k < (z == 3 ? 2u : 3u); ++k) {
            const size_t j = face[k];
            const double rho = 1 + (z == 1) + (j / 48 == 1);
            const double v = e->velocity[i][k] + (u - (double)a.now[j] / scale) / (640 * rho);
            const double next = v + (p - (double)a.next[j] / (160 * scale)) / (640 * rho);
            stored += rho * v * next;
            e->velocity[i][k] = v;
        }
    }
    const double residual = (stored - work + loss) * volume / 2 - e->joules;
    e->joules = stored * volume / 2;
    e->absorbed += loss * volume / 2;
    return residual > -1e-19 && residual < 1e-19 && stored > 0;
}
#endif

static bool run(const Fixture *f, int64_t *trace)
{
    const size_t w = f->width, h = f->height, n = w * h * f->depth;
    Scratch *s = calloc(1, sizeof *s);
    int64_t *storage = calloc(3 * n, sizeof *storage);
    MeshConfig cfg = mesh_config_default();
    cfg.budget.live_bytes = 64u * 1024 * 1024;
    cfg.budget.output_bytes = 128u * 1024 * 1024;
    cfg.budget.work_units = (size_t)UINT64_C(1000000000000);
    MeshContext *ctx = NULL;
    if (!s || !storage || mesh_context_create(&cfg, &ctx) != MESH_OK) {
        free(storage);
        free(s);
        return false;
    }
    const size_t initial = mesh_context_usage(ctx).live_bytes;
    Levels a = {storage, storage + n, storage + 2 * n};
    MeshValue *matrix[4] = {NULL};
    bool ok = true;
    for (size_t j = 0; ok && j < 4; ++j) {
        weights(f, s->row, j);
        ok = strip_matrix(ctx, s, w, &matrix[j]);
    }
#ifndef AC_FLAGSHIP
    Energy energy = {0};
#endif
    int64_t scale = 1;
    for (int t = 0; ok && t < f->steps; ++t) {
        for (size_t z = 0; ok && z < f->depth; ++z)
            for (size_t y = 0; ok && y < h; ++y) {
                const size_t j = f->depth > 1 ? z : (y < 3 ? y : 3);
                const size_t base = (z * h + y) * w;
                gather(f, s->row, a, y, z, scale * drive(t, f->depth > 1));
                ok = strip_apply(ctx, s, w, matrix[j], a.next + base);
                for (size_t x = 0; ok && x < w; ++x)
                    ok = a.next[base + x] == expected(f, a, x, y, z, t, scale);
            }
#ifndef AC_FLAGSHIP
        if (ok && f->depth > 1)
            ok = balance(&energy, a, t, scale);
#endif
        if (!ok)
            break;
        /* Rotate only after every row has read the old layers. */
        for (size_t i = 0; i < n; ++i)
            a.now[i] *= f->denominator;
        a = (Levels){a.next, a.now, a.past};
        scale *= f->denominator;
        /* Observe the microphone in the last repeated tile. */
        if (f->depth == 1) {
            const size_t mx = 15 * w + w / 2 + 2, my = 15 * h + 2;
            trace[t] = a.now[(my % h) * w + mx % w];
        } else {
            static const int64_t arrival[] = {0, 0, 0, 1536000, 654336000, INT64_C(78538752000)};
            trace[t] = a.now[3 * w * h + w + 1];
            ok = trace[t] == arrival[t];
            for (size_t i = 0; i < n; i += w)
                ok = ok && !a.now[i + 3] && !a.now[i + 7];
        }
        if (f->depth == 1 && t == 2)
            ok = a.now[2 * w + w / 2] == 16 && trace[t] == (f->screen ? 0 : 16);
        if (f->screen && t == 3)
            ok = ok && trace[t] == 16 && a.now[2 * w] == 0;
    }
#ifndef AC_FLAGSHIP
    if (f->depth > 1) {
        printf("energy stored=%.9e J absorbed=%.9e J\n", energy.joules, energy.absorbed);
        ok = ok && energy.absorbed > 0;
    }
#endif
    if (f->screen)
        ok = ok && trace[7] == 130249344;
    for (size_t j = 0; j < 4; ++j)
        mesh_value_release(matrix[j]);
    const MeshAccounting used = mesh_context_usage(ctx);
    const MeshApiStatus close = mesh_context_destroy(ctx);
    ok = ok && used.live_bytes == initial && close == MESH_OK &&
         used.emitted_bytes == n * f->steps * sizeof(int64_t) && trace[f->steps - 1] != 0;
    printf("%s %s tile=%zux%zux%zu updates=%zu pressure-bytes=%zu peak=%zu work=%zu "
           "export=%zu last=%" PRId64 "/%" PRId64 "\n",
           f->depth > 1 ? "room" : f->screen ? "screen" : "open", ok ? "ok" : "FAIL",
           w, h, f->depth, n * f->steps, 3 * n * sizeof(int64_t), used.peak_bytes,
           used.charged_work, used.emitted_bytes, trace[f->steps - 1], scale);
    free(storage);
    free(s);
    return ok;
}

int main(void)
{
    _Static_assert(SIZE_MAX >= UINT64_C(1000000000000), "wide counters required");
    int64_t mic[8] = {0};
#ifdef AC_FLAGSHIP
    printf("S21.csr.apply.v1 logical=16384x16384 repeats=16x16 steps=8\n");
    return run(&(Fixture){1024, 1024, 1, 8, 16, true}, mic) ? EXIT_SUCCESS : EXIT_FAILURE;
#else
    int64_t control[8] = {0};
    if (!run(&(Fixture){8, 6, 4, 6, 160, false}, mic) ||
        !run(&(Fixture){32, 32, 1, 8, 16, false}, control) ||
        !run(&(Fixture){32, 32, 1, 8, 16, true}, mic))
        return EXIT_FAILURE;
    /* Complex response at one quarter of sample rate, with t=1..8
     * sample phases 1,-i,-1,i. Align dyadic denominators before summing. */
    int64_t re[2] = {0}, im[2] = {0};
    for (size_t i = 0; i < 8; ++i) {
        const int64_t weight = INT64_C(1) << (4 * (7 - i));
        const int sign = i % 4 < 2 ? 1 : -1;
        const int64_t a = sign * weight * control[i], b = sign * weight * mic[i];
        if (i % 2 == 0) {
            re[0] += a;
            re[1] += b;
        } else {
            im[0] -= a;
            im[1] -= b;
        }
    }
    printf("quarter-bin open=(%" PRId64 ",%" PRId64 ") screen=(%" PRId64 ",%" PRId64 ")\n",
           re[0], im[0], re[1], im[1]);
    return re[0] == -530542336 && im[0] == 715204064 &&
           re[1] == -55070464 && im[1] == 107537024 ? EXIT_SUCCESS : EXIT_FAILURE;
#endif
}
