/* Exact periodic reduction. The host constructs the quotient and reads it
 * back. Mesh performs every driven two-level wave update. */
#include "cases.h"
#include "exact.h"

#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool same(Cell a, Cell b)
{
    return a.loss == b.loss && a.wall == b.wall && a.west == b.west &&
           a.east == b.east && a.south == b.south && a.north == b.north &&
           a.gain == b.gain;
}

/* A common tape drives a static spatial gain. Checking this gain also
 * covers samples after the first nonzero pulse and after a restart. */
static bool admits(const Grid *g, size_t px, size_t py)
{
    if (!g->nx || !g->ny || !px || !py || g->nx % px || g->ny % py)
        return false;
    /* A perfectly repeating but nonreciprocal medium is still invalid.
     * Inspect positive axes at every site, including both seams. */
    for (size_t i = 0; i < g->nx * g->ny; ++i) {
        const Cell c = g->medium[i];
        const size_t east = i % g->nx + 1 == g->nx ? i + 1 - g->nx : i + 1;
        const size_t north = (i + g->nx) % (g->nx * g->ny);
        if (c.loss < 0 || c.loss > 1 || c.wall < 0 || c.wall > 2 ||
            c.west < 0 || c.west > 2 || c.east < 0 || c.east > 2 ||
            c.south < 0 || c.south > 2 || c.north < 0 || c.north > 2 ||
            c.gain < -1 || c.gain > 1 || g->now[i] < -1 || g->now[i] > 1 ||
            g->past[i] < -1 || g->past[i] > 1 ||
            c.east != g->medium[east].west || c.north != g->medium[north].south)
            return false;
    }
    for (size_t i = 0; i < g->nx * g->ny; ++i) {
        const size_t j = (i / g->nx % py) * g->nx + i % g->nx % px;
        if (!same(g->medium[i], g->medium[j]) ||
            g->now[i] != g->now[j] || g->past[i] != g->past[j])
            return false;
    }
    return true;
}

static bool challenges(const Case *c, Grid *g)
{
    if (!c->mixed) {
        const size_t sites = g->nx * g->ny;
        for (size_t j = 0; j < sites; ++j)
            g->medium[j].west = 0;
        if (admits(g, c->x, c->y) || admits(g, g->nx, g->ny))
            return false;
        for (size_t j = 0; j < sites; ++j)
            g->medium[j].west = g->medium[j].east = 3;
        if (admits(g, c->x, c->y) || admits(g, g->nx, g->ny))
            return false;
        for (size_t j = 0; j < sites; ++j)
            g->medium[j].west = g->medium[j].east = 1;
    }
    const size_t i = c->x;
    g->medium[i].gain = 0;
    const bool drive = !admits(g, c->x, c->y);
    g->medium[i].gain = 1;
    ++g->medium[i].wall;
    const bool wall = !admits(g, c->x, c->y);
    --g->medium[i].wall;
    ++g->past[i];
    const bool past = !admits(g, c->x, c->y);
    --g->past[i];
    ++g->now[i];
    const bool now = !admits(g, c->x, c->y);
    --g->now[i];
    return drive && wall && past && now && !admits(g, g->nx - 1, c->y) &&
           admits(g, c->x, c->y) && admits(g, g->nx, g->ny);
}

static MeshNumberInput number(int n)
{
    static const uint32_t limbs[] = {0, 1, 2, 3, 4, 5, 6, 7, 8,
                                    9, 10, 11, 12, 13, 14, 15, 16};
    MeshNumberInput out = {0};
    if (n)
        out.numerator = (MeshIntegerInput){n < 0 ? -1 : 1, 1, &limbs[abs(n)]};
    return out;
}

static bool check(MeshContext *ctx, MeshApiStatus s, const char *name)
{
    if (s == MESH_OK)
        return true;
    const MeshDiagnostic d = mesh_context_diagnostic(ctx);
    fprintf(stderr, "%s: %s (%s)\n", name, mesh_status_string(s), d.message ? d.message : "");
    return false;
}

static bool format(const MeshValue *v, const char *name)
{
    MeshValueInfo info;
    return mesh_value_describe(v, &info) == MESH_OK && info.domain == MESH_DOMAIN_Z &&
           info.guarantee == MESH_PRECISION_EXACT && !strcmp(info.format_id, name);
}

static bool build(MeshContext *ctx, const Case *c, const Grid *g,
                  MeshValue **matrix, MeshValue **state, size_t *nnz)
{
    const size_t nx = c->x, ny = c->y, cells = nx * ny, dim = 2 * cells + TAPE;
    size_t offsets[MAX_DIM + 1] = {0}, columns[8 * MAX_TILE + TAPE];
    MeshNumberInput weights[8 * MAX_TILE + TAPE], entries[MAX_DIM];
    *nnz = 0;
    for (size_t i = 0; i < dim; ++i) {
        /* A short scratch row makes aliases additive on one- and two-cell
         * axes. Scanning left to right produces canonical CSR columns. */
        int row[MAX_DIM] = {0};
        if (i < cells) {
            const size_t x = i % nx, y = i / nx, physical = y * g->nx + x;
            const Cell a = g->medium[physical];
            row[i] = 16 - 2 * a.loss - a.wall - a.west - a.east - a.south - a.north;
            row[y * nx + (x + nx - 1) % nx] += a.west;
            row[y * nx + (x + 1) % nx] += a.east;
            row[((y + ny - 1) % ny) * nx + x] += a.south;
            row[((y + 1) % ny) * nx + x] += a.north;
            row[i + cells] = 2 * a.loss - 8;
            row[2 * cells] = 8 * a.gain;
            entries[i] = number((int)g->now[physical]);
            entries[i + cells] = number((int)g->past[physical]);
        } else if (i < 2 * cells) {
            row[i - cells] = 8;
        } else {
            if (i + 1 < dim)
                row[i + 1] = 8;
            entries[i] = number(c->drive[i - 2 * cells]);
        }
        for (size_t j = 0; j < dim; ++j) {
            if (!row[j])
                continue;
            if (*nnz >= 8 * cells + TAPE - 1 || abs(row[j]) > 16)
                return false;
            columns[*nnz] = j;
            weights[(*nnz)++] = number(row[j]);
        }
        offsets[i + 1] = *nnz;
    }
    const MeshCsrInput csr = {MESH_DOMAIN_Z, dim, dim, *nnz, offsets, columns,
                              dim + 1, *nnz, weights, *nnz};
    const MeshNumericVectorInput v = {MESH_DOMAIN_Z, dim, NULL, entries};
    return check(ctx, mesh_value_import(ctx, "linear.csr@1", &csr, sizeof csr, matrix), "CSR") &&
           format(*matrix, "linear.csr@1") &&
           check(ctx, mesh_value_import(ctx, "vector.number@1", &v, sizeof v, state), "state") &&
           format(*state, "vector.number@1");
}

/* AC2 energy at a small exact prefix. Compare one representative sum
 * against every physical cell with both orientations weighted by half.
 * The previous two unscaled levels also give independent external work. */
typedef struct {
    Q energy, current[MAX_TILE], history[MAX_TILE];
} Calibration;

static bool ledger(Calibration *old, const Case *c, const Grid *g, const int64_t *state,
                   int64_t scale, size_t t)
{
    const size_t w = c->x, h = c->y, b = w*h;
    Q stored = num(0), work = num(0), direct = num(0);
    for (size_t i = 0; i < b; ++i) {
        const size_t x = i % w, y = i / w;
        const Cell a = g->medium[y*g->nx+x];
        const Q u = frac(state[i], scale), v = frac(state[b+i], scale);
        stored = add(stored, add(mul(num(8-a.loss), sq(sub(u,v))), mul(num(a.wall), mul(u,v))));
        const size_t j[] = {y*w+(x+1)%w, ((y+1)%h)*w+x};
        for (int k = 0; k < 2; ++k) {
            const Q p = sub(u, frac(state[j[k]], scale));
            const Q q = sub(v, frac(state[b+j[k]], scale));
            stored = add(stored, mul(num(k ? a.north : a.east), mul(p,q)));
        }
        if (t) {
            if (!eq(v, old->current[i]))
                return false;
            const Q jump = sub(u, old->history[i]);
            const int z = t <= TAPE ? c->drive[t-1] : 0;
            work = add(work, sub(mul(num(INT64_C(8)*a.gain*z), jump), mul(num(a.loss), sq(jump))));
        }
        old->current[i] = u;
        old->history[i] = v;
    }
    const size_t n = g->nx*g->ny;
    for (size_t i = 0; i < n; ++i) {
        const Cell a = g->medium[i];
        const size_t x = i % g->nx;
        const size_t face[] = {x ? i-1 : i+g->nx-1, x+1 == g->nx ? i+1-g->nx : i+1,
                               (i+n-g->nx)%n, (i+g->nx)%n};
        const int coeff[] = {a.west, a.east, a.south, a.north};
        const Q u = frac(g->now[i], scale), v = frac(g->past[i], scale);
        Q force = mul(num(a.wall), v);
        for (int k = 0; k < 4; ++k)
            force = add(force, mul(num(coeff[k]), sub(v, frac(g->past[face[k]], scale))));
        direct = add(direct, add(mul(num(8-a.loss), sq(sub(u,v))), mul(u,force)));
    }
    if (stored.num < 0 || !eq(direct, mul(num((int64_t)(n/b)), stored)) ||
        (t && !eq(sub(stored, old->energy), work)))
        return false;
    old->energy = stored;
    return true;
}
static bool verify(MeshContext *ctx, const MeshPolicy *policy, const MeshValue *state,
                   const Case *c, const Grid *g, size_t t, int64_t scale, Calibration *cal)
{
    const size_t cells = c->x * c->y;
    int64_t tile[MAX_DIM];
    for (size_t i = 0; i < 2 * cells + TAPE; ++i) {
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
        const MeshRequest req = {"vector.entry", &index, 1};
        MeshValue *value = NULL;
        const char *pin = "mesh.vector.entry.v1";
        const MeshApiStatus s = mesh_call_specialist(ctx, pin, &req, &state, 1, policy, &value);
        const bool ok = check(ctx, s, pin) && format(value, "scalar.bigint@1") &&
                        check(ctx, mesh_value_get_i64(ctx, value, &tile[i]), "entry");
        mesh_value_release(value);
        if (!ok)
            return false;
    }
    for (size_t k = 0; k < TAPE; ++k)
        if (tile[2 * cells + k] != (t + k < TAPE ? scale * c->drive[t + k] : 0))
            return false;
    for (size_t y = 0; y < g->ny; ++y)
        for (size_t x = 0; x < g->nx; ++x) {
            const size_t i = y * g->nx + x, j = (y % c->y) * c->x + x % c->x;
            if (g->now[i] != tile[j] || g->past[i] != tile[cells + j]) {
                fprintf(stderr, "state mismatch at step %zu, (%zu,%zu)\n", t, x, y);
                return false;
            }
        }
    if (t <= 4 && !ledger(cal, c, g, tile, scale, t))
        return false;
    if (cells == 1)
        return tile[0] == (int64_t)t * scale;
    if (!c->mixed && t == 1)
        return tile[0] == 8;
    if (!c->mixed && t == 2)
        return tile[0] == 96 && tile[4] == 8 && tile[3] == 0 && g->now[9] == 8;
    return true;
}

static bool update(MeshContext *ctx, const MeshPolicy *policy, const MeshValue *matrix,
                   MeshValue **state)
{
    const MeshRequest req = {"linear.apply", NULL, 0};
    const char *pin = "S21.csr.apply.v1";
    const MeshValue *in[] = {matrix, *state};
    MeshValue *next = NULL;
    const MeshApiStatus s = mesh_call_specialist(ctx, pin, &req, in, 2, policy, &next);
    const bool ok = check(ctx, s, pin) && format(next, "vector.number@1");
    mesh_value_release(*state);
    *state = next;
    return ok;
}

/* With uniform pressure the spatial flux vanishes. A unit impulse gives
 * u(t) = t exactly. Exercise application output beyond signed 64 bits. */
static bool wide(MeshContext *ctx, const MeshPolicy *policy, const MeshValue *state)
{
    static const char expected[] = "944473296573929042739200"; /* 25 * 8^25 */
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest req = {"vector.entry", &index, 1};
    const char *pin = "mesh.vector.entry.v1";
    MeshValue *value = NULL;
    MeshBlob out = {0};
    const MeshApiStatus s = mesh_call_specialist(ctx, pin, &req, &state, 1, policy, &value);
    const bool ok = check(ctx, s, pin) && format(value, "scalar.bigint@1") &&
                    check(ctx, mesh_value_export(ctx, value, "text/canonical", NULL, 0, &out),
                          "wide read") &&
                    out.size == sizeof expected - 1 && !memcmp(out.data, expected, out.size);
    mesh_blob_release(ctx, &out);
    mesh_value_release(value);
    return ok;
}

static bool run(const Case *c)
{
    for (size_t k = 0; k < TAPE; ++k)
        if (c->drive[k] < -1 || c->drive[k] > 1)
            return false;
    Grid g = {0};
    if (!initialize(c, &g))
        return false;
    MeshContext *ctx = NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.live_bytes = 32u * 1024 * 1024;
    cfg.budget.work_units = (size_t)UINT64_C(1000000000000);
    cfg.budget.output_bytes = 1024 * 1024;
    if (mesh_context_create(&cfg, &ctx) != MESH_OK) {
        release_grid(&g);
        return false;
    }
    const size_t initial = mesh_context_usage(ctx).live_bytes;
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_EXACT;
    policy.allow_dense = true;
    policy.compact_only = false;
    MeshValue *matrix = NULL, *state = NULL;
    size_t nnz = 0;
    bool ok = admits(&g, c->x, c->y) && challenges(c, &g) &&
              build(ctx, c, &g, &matrix, &state, &nnz);
    int64_t scale = 1;
    Calibration cal = {0};
    for (size_t t = 0; ok && t <= STEPS; ++t) {
        ok = verify(ctx, &policy, state, c, &g, t, scale, &cal);
        if (!ok || t == STEPS)
            break;
        advance_dense(&g, t < TAPE ? scale * c->drive[t] : 0);
        scale *= 8;
        ok = update(ctx, &policy, matrix, &state);
    }
    if (c->x == 1 && c->y == 1) {
        for (size_t t = STEPS; ok && t < 25; ++t)
            ok = update(ctx, &policy, matrix, &state);
        ok = ok && wide(ctx, &policy, state);
    }
    mesh_value_release(state);
    mesh_value_release(matrix);
    const MeshAccounting end = mesh_context_usage(ctx);
    const MeshApiStatus closed = mesh_context_destroy(ctx);
    ok = ok && end.live_bytes == initial && closed == MESH_OK;
    printf("%s %s grid=%zux%zu tile=%zux%zu nnz=%zu levels=%zu peak=%zu work=%zu output=%zu\n",
           c->name, ok ? "ok" : "FAIL", g.nx, g.ny, c->x, c->y, nnz,
           ok ? 2 * g.nx * g.ny * (STEPS + 1) : 0, end.peak_bytes,
           end.charged_work, end.emitted_bytes);
    release_grid(&g);
    return ok;
}

int main(void)
{
    _Static_assert(SIZE_MAX >= UINT64_C(1000000000000), "reference needs wide work counters");
    const Case cases[] = {
        {"pulse", 5, 5, 2, 2, {1, 0, 0}, false, false},
        {"aliases", 1, 2, 4, 3, {0, 1, -1}, true, false},
        {"channel", 4, 5, 3, 1, {1, -1, 1}, true, true},
        {"array", 8, 8, 16, 16, {1, -1, 0}, true, false},
        {"wide-25", 1, 1, 4, 2, {1, 0, 0}, false, false}
    };
    printf("Mesh %s S21.csr.apply.v1 mesh.vector.entry.v1 dense-steps=%d\n", mesh_version(), STEPS);
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        if (!run(&cases[i]))
            return EXIT_FAILURE;
    puts("AC2 energy and work exact at steps 0..4, five fixtures");
    puts("AC2 rejected repeating nonreciprocal and out-of-range reciprocal faces");
    return EXIT_SUCCESS;
}
