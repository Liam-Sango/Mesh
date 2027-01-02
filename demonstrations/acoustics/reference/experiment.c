/* Small parameter-to-observation regression. The complete input is
 * validated before projecting. A changed job always builds fresh rows. */
#include "experiment.h"
#include <string.h>

typedef struct {
    Q m, bulk, wall, rho[4], row[LANES];
} Law;
typedef struct {
    int64_t now[SITES], past[SITES], scale;
    Q velocity[SITES][4];
    Window prefix;
    Q stored, work, bulk, wall;
    int time;
} Checkpoint;

static int neighbor(int i, int w, int a)
{
    const int x = i % w, y = i / w;
    const int dx[] = {-1, 1, 0, 0}, dy[] = {0, 0, -1, 1};
    return (x + dx[a] + w) % w + w * ((y + dy[a] + HEIGHT) % HEIGHT);
}

static Scene scene(int width, int pitch, int barrier)
{
    Scene s = {.dt = {1, 2}, .h = {1, 1}, .pulse = {1, 1}, .period = 4, .phase = 1,
               .table = {{0}, {1, 1}, {0}, {-1, 1}}};
    for (int i = 0; i < SITES; ++i) {
        Site *c = s.site + i;
        const int x = i % WIDTH, y = i / WIDTH;
        c->rho = num(y == 1 ? 3 : 1);
        c->speed = num(1);
        c->damping = num(!y);
        c->z = num(1);
        c->mask[0] = frac(!y, 2);
        c->mask[1] = frac(!y && x % TILE == 1, 4);
        if (!y)
            c->face[2] = ZERO;
        if (y == HEIGHT - 1)
            c->face[3] = IMP;
        const int r = x % pitch - (pitch - width) / 2;
        if (r < 0 || r >= width) {
            if (y == barrier)
                c->face[3] = RIGID;
            if (y == barrier + 1)
                c->face[2] = RIGID;
        }
    }
    return s;
}

static bool certify(const Scene *s, int w)
{
    if (w <= 0 || WIDTH % w || s->dt.num <= 0 || s->h.num <= 0 ||
        s->period <= 0 || s->period > STEPS || s->phase < 0 || s->phase >= s->period)
        return false;
    for (int i = 0; i < SITES; ++i) {
        const Site a = s->site[i], b = s->site[i - i % WIDTH + i % w];
        if (a.rho.num <= 0 || a.speed.num <= 0 || a.damping.num < 0 ||
            !eq(a.rho, b.rho) || !eq(a.speed, b.speed) || !eq(a.damping, b.damping) ||
            !eq(a.mask[0], b.mask[0]) || !eq(a.mask[1], b.mask[1]))
            return false;
        for (int j = 0; j < 4; ++j) {
            const Site other = s->site[neighbor(i, WIDTH, j)];
            if (a.face[j] != b.face[j] ||
                (a.face[j] == LINK) != (other.face[j ^ 1] == LINK) ||
                (a.face[j] == IMP && (a.z.num <= 0 || !eq(a.z, b.z))))
                return false;
        }
    }
    return true;
}

static bool derive(const Scene *s, int w, Law *laws, int64_t *d, int64_t *k)
{
    const Q lambda = over(s->dt, s->h);
    *d = *k = 1;
    for (int i = 0; i < w * HEIGHT; ++i) {
        const int q = i / w * WIDTH + i % w;
        const Site c = s->site[q];
        Law l = {0};
        l.m = over(num(1), mul(c.rho, sq(c.speed)));
        l.bulk = mul(frac(1, 2), mul(s->dt, c.damping));
        Q taps = num(0), ghost = num(0);
        for (int a = 0; a < 4; ++a) {
            if (c.face[a] == LINK) {
                const Q other = s->site[neighbor(q, WIDTH, a)].rho;
                l.rho[a] = mul(frac(1, 2), add(c.rho, other));
                l.row[WEST + a] = over(sq(lambda), l.rho[a]);
                taps = add(taps, l.row[WEST + a]);
            } else if (c.face[a] == ZERO) {
                l.rho[a] = c.rho;
                ghost = add(ghost, over(sq(lambda), c.rho));
            } else if (c.face[a] == IMP)
                l.wall = add(l.wall, over(lambda, mul(num(2), c.z)));
        }
        if (sub(mul(num(4), l.m), add(ghost, mul(num(2), taps))).num <= 0)
            return false;
        const Q g = add(l.bulk, l.wall), m = add(l.m, g);
        l.row[CENTER] = sub(mul(num(2), l.m), add(ghost, taps));
        l.row[HISTORY] = sub(g, l.m);
        for (int j = CENTER; j < DRIVE; ++j) {
            l.row[j] = over(l.row[j], m);
            *d = lcm64(*d, den(l.row[j]));
        }
        /* M09 clears each reduced weighted sample, including the finite
         * pulse. A table can both cancel and introduce denominator factors. */
        *k = lcm64(*k, den(over(mul(c.mask[0], s->pulse), m)));
        for (int j = 0; j < s->period; ++j)
            *k = lcm64(*k, den(over(mul(c.mask[1], s->table[j]), m)));
        l.row[DRIVE] = num(c.mask[0].num || c.mask[1].num);
        Q absum = num(0);
        for (int j = 0; j < LANES; ++j)
            absum = add(absum, l.row[j].num < 0 ? neg(l.row[j]) : l.row[j]);
        if (sub(absum, num(4)).num > 0)
            return false;
        laws[i] = l;
    }
    return true;
}

static bool square_drive(Scene *s, int h, int *k)
{
    if (h <= 0 || h > STEPS || h % 2 || STEPS % h)
        return false;
    s->phase = 0;
    s->period = h;
    for (int i = 0; i < h; ++i)
        s->table[i] = num(i < h / 2 ? 1 : -1);
    *k = STEPS / h;
    return true;
}

/* One unweighted channel lookup serves injection and the selected
 * frequency reference. Interval zero always follows silence. */
static Q channel(const Scene *s, int t)
{
    return t < 0 ? num(0) : s->table[(t + s->phase) % s->period];
}

static Q source(const Scene *s, Site c, int t)
{
    if (t < 0)
        return num(0);
    return add(mul(c.mask[0], t ? num(0) : s->pulse), mul(c.mask[1], channel(s, t)));
}

/* Both outward velocities are advanced. Half each open-face energy
 * prevents double counting. Ghost faces have only one endpoint. */
static bool account(const Scene *s, const Law *law, int w, Checkpoint *b,
                    const int64_t *next, int64_t scale, Ledger expected)
{
    Q stored = num(0), work = num(0), bulk = num(0), wall = num(0);
    for (int i = 0; i < w * HEIGHT; ++i) {
        const Site c = s->site[i / w * WIDTH + i % w];
        const Law l = law[i];
        const Q u = frac(b->now[i], b->scale), y = frac(next[i], scale);
        const Q sum = add(u, y);
        stored = add(stored, mul(l.m, sq(y)));
        work = add(work, mul(source(s, c, b->time), sum));
        bulk = add(bulk, mul(l.bulk, sq(sum)));
        wall = add(wall, mul(l.wall, sq(sum)));
        for (int a = 0; a < 4; ++a) {
            if (!l.rho[a].num)
                continue;
            const int j = neighbor(i, w, a);
            const bool link = c.face[a] == LINK;
            const Q gain = over(over(s->dt, s->h), l.rho[a]);
            const Q dv = mul(gain, sub(u, link ? frac(b->now[j], b->scale) : num(0)));
            const Q v = add(b->velocity[i][a], dv);
            b->velocity[i][a] = v;
            const Q preview = add(v, mul(gain, sub(y, link ? frac(next[j], scale) : num(0))));
            stored = add(stored, mul(mul(l.rho[a], mul(v, preview)), frac(1, link ? 2 : 1)));
        }
    }
    const Q factor = mul(sq(s->h), frac(WIDTH / w, 2));
    stored = mul(factor, stored);
    work = mul(factor, work);
    bulk = mul(factor, bulk);
    wall = mul(factor, wall);
    if (!eq(stored, expected.stored) || !eq(work, expected.work) ||
        !eq(bulk, expected.bulk) || !eq(wall, expected.boundary) || stored.num < 0 ||
        !eq(sub(stored, b->stored), sub(work, add(bulk, wall))))
        return false;
    b->stored = stored;
    b->work = add(b->work, work);
    b->bulk = add(b->bulk, bulk);
    b->wall = add(b->wall, wall);
    return true;
}

/* Quantize with floor for negative pressure. Check against the defining
 * inequalities, including both saturation branches. */
static bool pixel(Q p)
{
    const Q raw = add(num(128), mul(num(256), p));
    const int64_t n = raw.num / den(raw) - (raw.num % den(raw) < 0);
    const int64_t level = n < 0 ? 0 : n > 255 ? 255 : n;
    return (!level || sub(raw, num(level)).num >= 0) &&
           (level == 255 || sub(raw, num(level + 1)).num < 0);
}

static bool solve_case(const char *label, const Scene *s, int w, Window *out,
                       const Q tone[STEPS], int expected_k, Window *oracle)
{
    Law law[SITES];
    int64_t d, k;
    if (!certify(s, w) || !derive(s, w, law, &d, &k) || (expected_k && k != expected_k))
        return false;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.live_bytes = 64u * 1024 * 1024;
    cfg.budget.output_bytes = 128u * 1024 * 1024;
    cfg.budget.work_units = (size_t)UINT64_C(1000000000000);
    MeshContext *ctx = NULL;
    Scratch *scratch = calloc(1, sizeof *scratch);
    if (!scratch || mesh_context_create(&cfg, &ctx) != MESH_OK) {
        free(scratch);
        return false;
    }
    const size_t initial = mesh_context_usage(ctx).live_bytes;
    int64_t bound = k;
    MeshValue *mat[HEIGHT] = {0};
    bool ok = true;
    for (int y = 0; ok && y < HEIGHT; ++y) {
        for (int x = 0; x < w; ++x)
            for (int a = 0; a < LANES; ++a)
                scratch->row[x][a] = scaled(law[y * w + x].row[a], d);
        ok = strip_matrix(ctx, scratch, w, &mat[y]);
    }
    Frame full = {0};
    Checkpoint b = {.scale = k};
    b.prefix.dt = s->dt;
    for (int t = 0; ok && t < STEPS; ++t) {
        int64_t next[SITES];
        const int64_t scale = product(b.scale, d);
        bound = product(bound, product(4, d));
        const Frame prior = full;
        const Ledger expected = direct(s, &full, t, tone[t]);
        for (int y = 0; ok && y < HEIGHT; ++y) {
            for (int x = 0; x < w; ++x) {
                const int i = y * w + x;
                const Site c = s->site[y * WIDTH + x];
                const Law l = law[i];
                int64_t *r = scratch->row[x];
                memset(r, 0, LANES * sizeof *r);
                r[CENTER] = b.now[i];
                r[HISTORY] = b.past[i];
                for (int a = 0; a < 4; ++a)
                    if (c.face[a] == LINK)
                        r[WEST + a] = b.now[neighbor(i, w, a)];
                const Q delta = sub(source(s, c, b.time), source(s, c, b.time - 1));
                if (magnitude(scaled(over(delta, add(l.m, add(l.bulk, l.wall))), k)) > k)
                    ok = false;
                r[DRIVE] = scaled(over(delta, add(l.m, add(l.bulk, l.wall))), b.scale);
            }
            ok = ok && strip_apply(ctx, scratch, w, mat[y], next + y * w);
        }
        ok = ok && account(s, law, w, &b, next, scale, expected);
        if (!ok)
            break;
        for (int i = 0; i < w * HEIGHT; ++i) {
            if (magnitude(next[i]) > bound)
                ok = false;
            b.past[i] = product(b.now[i], d);
            b.now[i] = next[i];
        }
        ++b.time;
        b.scale = scale;
        for (int i = 0; ok && i < SITES; ++i) {
            const int j = i / WIDTH * w + i % w;
            const Q decoded = frac(b.now[j], scale);
            ok = eq(full.p[i], decoded) && eq(prior.p[i], frac(b.past[j], scale)) &&
                 pixel(decoded);
            for (int a = 0; ok && a < 4; ++a)
                ok = eq(full.v[i][a], b.velocity[j][a]);
        }
        b.prefix.pressure[t] = frac(b.now[2 * w + TILE % w], scale);
        b.prefix.input[t] = channel(s, b.time - 1);
        ok = ok && eq(b.prefix.input[t], tone[t]);
        if (oracle) {
            oracle->dt = s->dt;
            oracle->pressure[t] = full.p[2 * WIDTH + TILE];
            oracle->input[t] = tone[t];
        }
        if (t == 1) {
            const Checkpoint saved = b;
            memset(&b, 0, sizeof b);
            b = saved;
        }
    }
    *out = b.prefix;
    for (int i = 0; i < HEIGHT; ++i)
        mesh_value_release(mat[i]);
    const MeshAccounting used = mesh_context_usage(ctx);
    const MeshApiStatus close = mesh_context_destroy(ctx);
    free(scratch);
    ok = ok && used.live_bytes == initial && close == MESH_OK &&
         (!strcmp(label, "lossless") ? (!b.bulk.num && !b.wall.num && b.stored.num > 0) :
          !strcmp(label, "silent") ? !b.stored.num : b.bulk.num > 0) &&
         eq(b.stored, sub(b.work, add(b.bulk, b.wall))) &&
         used.emitted_bytes == w * HEIGHT * STEPS * sizeof(int64_t);
    printf("%s %s full=%d compact=%d D=%" PRId64 " K=%" PRId64 " E=" QFMT " W=" QFMT
           " bulk=" QFMT " wall=" QFMT " residual=0 peak=%zu export=%zu\n",
           label, ok ? "ok" : "FAIL", SITES * STEPS, w * HEIGHT * STEPS, d, k,
           QARG(b.stored), QARG(b.work), QARG(b.bulk), QARG(b.wall),
           used.peak_bytes, used.emitted_bytes);
    return ok;
}

static bool solve(const char *label, const Scene *s, int w, Window *out)
{
    const Q original[] = {{1,1}, {0}, {-1,1}, {0}};
    const Q two[] = {{1,1}, {-1,1}, {1,1}, {-1,1}};
    const Q four[] = {{1,1}, {1,1}, {-1,1}, {-1,1}};
    const Q *tone = s->phase ? original : s->period == 2 ? two : four;
    return solve_case(label, s, w, out, tone, 0, NULL);
}

static bool weighted(const Scene *screen, const char *label, Q amplitude, int k)
{
    Scene edit = *screen;
    edit.pulse = num(0);
    edit.table[1] = amplitude;
    edit.table[3] = neg(amplitude);
    const Q tone[] = {amplitude, {0}, neg(amplitude), {0}};
    Window actual, oracle;
    return solve_case(label, &edit, TILE, &actual, tone, k, &oracle) &&
           weighted_bin(&actual, &oracle);
}

int main(void)
{
    const Scene open = scene(4, 4, 1), screen = scene(2, 4, 1), moved = scene(1, 2, 2);
    Scene edit = screen;
    Window a, b, c;
    if (!solve("open", &open, TILE, &a) || !solve("slit", &screen, TILE, &b) ||
        !solve("moved", &moved, TILE, &c) || !a.pressure[2].num || b.pressure[2].num ||
        !b.pressure[3].num || !eq(c.pressure[2], a.pressure[2]))
        return EXIT_FAILURE;
    for (int i = 0; i < SITES; ++i) {
        edit.site[i].damping = num(0);
        edit.site[i].mask[1] = num(0);
        if (i >= SITES - WIDTH)
            edit.site[i].face[3] = RIGID;
    }
    if (!solve("lossless", &edit, TILE, &c))
        return EXIT_FAILURE;
    for (int i = 0; i < SITES; ++i)
        edit.site[i].mask[0] = num(0);
    if (!solve("silent", &edit, TILE, &c) || !spectra(&b, &a, &c))
        return EXIT_FAILURE;
    edit = screen;
    int k = 0;
    if (square_drive(&edit, 3, &k) || square_drive(&edit, 6, &k) || edit.phase != 1 ||
        !square_drive(&edit, 2, &k) || edit.phase || k != 2 ||
        !solve("square2", &edit, TILE, &c) || !square_bin(&c, k) ||
        !square_drive(&edit, 4, &k) || edit.phase || k != 1 ||
        !solve("square4", &edit, TILE, &c) || !square_bin(&c, k))
        return EXIT_FAILURE;
    edit = screen;
    edit.site[SITES - 3].z = num(2);
    if (certify(&edit, TILE) || !solve("changed-Z", &edit, WIDTH, &c))
        return EXIT_FAILURE;
    edit = screen;
    edit.site[0].mask[1] = frac(1, 8);
    if (certify(&edit, TILE) || !solve("isolated", &edit, WIDTH, &c))
        return EXIT_FAILURE;
    edit = screen;
    edit.site[WIDTH].face[3] = LINK;
    if (certify(&edit, WIDTH))
        return EXIT_FAILURE;
    edit.site[2 * WIDTH].face[2] = LINK;
    if (certify(&edit, TILE) || !solve("one-slit", &edit, WIDTH, &c))
        return EXIT_FAILURE;
    edit = screen;
    edit.site[0].rho = num(3);
    if (certify(&edit, TILE))
        return EXIT_FAILURE;
    edit = screen;
    edit.dt = num(2);
    Law law[SITES];
    int64_t d, scale;
    if (derive(&edit, TILE, law, &d, &scale) || !pixel(num(-1)) || !pixel(num(1)) ||
        !pixel(frac(-1, 3)))
        return EXIT_FAILURE;
    puts("rejected period: impedance, mask, slit, density; rejected unpaired link and unstable dt");
    if (!weighted(&screen, "cancel", num(5), 1) ||
        !weighted(&screen, "third", frac(1, 3), 15))
        return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
