/* Signed plumes, non-unit quadrature, finite differences and physical
 * sampling. All host constants and coordinate divisions here are exact
 * dyadics. Expand only the requested tile or the corners of a sample. */
#include "checks.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static const double spacing[3] = {1, 2, 4};

/* Outward rounding after each arithmetic operation on measured endpoints.
 * A scalar multiplier is a degenerate interval, so two corners suffice. */
static MeshInterval add(MeshInterval a, MeshInterval b)
{
    return (MeshInterval){nextafter(a.lower + b.lower, -INFINITY),
                          nextafter(a.upper + b.upper, INFINITY)};
}

static MeshInterval scale(MeshInterval a, double w)
{
    return (MeshInterval){nextafter(w * (w < 0 ? a.upper : a.lower), -INFINITY),
                          nextafter(w * (w < 0 ? a.lower : a.upper), INFINITY)};
}

static bool within(MeshInterval a, double ref)
{
    return isfinite(a.lower) && isfinite(a.upper) && a.lower <= ref && ref <= a.upper &&
           nextafter(a.upper - a.lower, INFINITY) <= 1e-8;
}

static bool verify(Trial *t, MeshInterval a, double ref)
{
    if (!within(a, ref)) {
        fprintf(stderr, "read %zu: [%.17g,%.17g], expected %.17g\n", t->checks, a.lower, a.upper, ref);
        return false;
    }
    ++t->checks;
    return true;
}

static bool plumes(Trial *t, const Case *c, MeshValue **out)
{
    MeshNumberInput coefficients[24];
    size_t p = 0;
    for (size_t r = 0; r < c->terms; ++r)
        for (size_t d = 0; d < 3; ++d)
            for (uint64_t i = 0; i < c->n[d]; ++i) {
                const int dist = (int)(r ? c->n[d] - 1 - i : i);
                const int amplitude = !r && !d ? -2 : 1;
                coefficients[p++] = number(dist < 2 ? amplitude * (2 - dist) : 0, 2);
            }
    const MeshCpInput cp = {t->domain, ids, c->n, 3, c->terms, coefficients, p};
    return ok(t, mesh_value_import(t->ctx, "function.cp@1", &cp, sizeof cp, out), "plumes") &&
           metadata(t, *out, "function.cp@1");
}

static bool bridge(Trial *t, const MeshValue *field, MeshValue **out)
{
    return call(t, "B10.separable.cp.v1", (MeshRequest){"convert.cp", NULL, 0}, field,
                NULL, "function.cp@1", out);
}

static bool read_tile(Trial *t, const MeshValue *cp, size_t dims, const uint64_t *start,
                      const uint64_t *size, MeshInterval *out)
{
    const MeshAttr attrs[] = {
        {"starts", MESH_ATTR_U64_LIST, {.u64_list = {start, dims}}},
        {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {size, dims}}}
    };
    MeshValue *tile = NULL;
    MeshValueInfo info;
    const size_t count = size[0] * size[1] * (dims == 2 ? 1 : size[2]);
    bool pass = call(t, "S49.field.cp.tile.v1", (MeshRequest){"field.materialize_tile", attrs, 2},
                     cp, NULL, "vector.number@1", &tile) &&
                mesh_value_describe(tile, &info) == MESH_OK &&
                info.logical_axis_count_known && info.logical_axis_count == count;
    for (size_t i = 0; pass && i < count; ++i) {
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
        MeshValue *v = NULL;
        pass = call(t, "mesh.vector.entry.v1", (MeshRequest){"vector.entry", &index, 1},
                    tile, NULL, "scalar.interval@1", &v) &&
               ok(t, mesh_value_get_interval(t->ctx, v, &out[i]), "entry");
        mesh_value_release(v);
    }
    mesh_value_release(tile);
    return pass;
}

static bool term_count_ok(size_t terms)
{
    return terms > 0 && terms <= 512;
}

static bool offset_table(const int64_t *s, size_t count)
{
    if (!count || count > 31)
        return false;
    for (size_t i = 0; i < count; ++i) {
        if (s[i] < -2048 || s[i] > 2048)
            return false;
        for (size_t j = 0; j < i; ++j)
            if (s[i] == s[j])
                return false;
    }
    return true;
}

/* A signed x row, a tabulated five-tap blur in y and an identity in z.
 * Distinct offsets may still alias on the four-sample periodic y axis. */
static bool custom(Trial *t, const Case *c, const MeshValue *input, bool initial, const Dense *src)
{
    const int64_t x[] = {-2, 2}, y[] = {-2, -1, 0, 1, 2}, z[] = {0};
    MeshNumberInput wx[] = {number(-1, 1), number(2, 1)}, wy[5], one = number(1, 1);
    const double taps[] = {1, 4, 6, 4, 1};
    for (size_t i = 0; i < 5; ++i) {
        const double w = taps[i] / 16;
        wy[i] = (MeshNumberInput){.interval = {w, w}};
    }
    const MeshGridKernelAxis axes[] = {
        {ids[0], c->n[0], 2, x, wx, one}, {ids[1], c->n[1], 5, y, wy, one},
        {ids[2], c->n[2], 1, z, &one, one}
    };
    for (size_t d = 0; d < 3; ++d)
        if (!offset_table(axes[d].offsets, axes[d].tap_count))
            return false;
    MeshValue *field = NULL, *cp = NULL;
    MeshInterval values[MAX_SAMPLES];
    const uint64_t start[] = {0, 0, 0};
    Dense expected;
    custom_direct(c, src, &expected);
    bool pass = apply_kernel(t, c, axes, input, initial, &field) && bridge(t, field, &cp) &&
                read_tile(t, cp, 3, start, c->n, values);
    for (size_t i = 0; pass && i < MAX_SAMPLES; ++i)
        pass = verify(t, values[i], (double)expected.cell[i] / expected.scale);
    mesh_value_release(cp);
    mesh_value_release(field);
    return pass;
}

/* Every branch reads the same H state. Accumulate only the observed
 * second differences. The direct oracle stores its own exact numerators. */
static bool derivatives(Trial *t, const Case *c, const MeshValue *h, const Dense *src)
{
    const uint64_t start[] = {0, 0, 0};
    MeshInterval lap[MAX_SAMPLES] = {0}, tile[MAX_SAMPLES];
    double expected[MAX_SAMPLES] = {0};
    for (Filter op = DX; op <= DZZ; ++op) {
        const bool second = op >= DXX;
        const size_t axis = op - (second ? DXX : DX);
        const double width = spacing[axis];
        MeshValue *branch = NULL, *cp = NULL;
        bool pass = filter(t, c, op, h, false, &branch) && bridge(t, branch, &cp) &&
                    read_tile(t, cp, 3, start, c->n, tile);
        mesh_value_release(cp);
        mesh_value_release(branch);
        if (!pass)
            return false;
        Dense direct_diff;
        direct(c, src, op, &direct_diff);
        /* Independent h and h² divisors for the physical fixture. */
        const int divisor[] = {1, 2, 4, 1, 4, 16};
        for (size_t i = 0; i < MAX_SAMPLES; ++i) {
            const double ref = (double)direct_diff.cell[i] / (direct_diff.scale * divisor[op-DX]);
            const MeshInterval v = scale(tile[i], 1 / (second ? width*width : width));
            if (!verify(t, v, ref))
                return false;
            if (second) {
                expected[i] += ref;
                lap[i] = add(lap[i], v);
            }
        }
    }
    for (size_t i = 0; i < MAX_SAMPLES; ++i)
        if (!verify(t, lap[i], expected[i]))
            return false;
    return true;
}

/* Physical samples. An omitted zero-exterior corner contributes zero.
 * Stencil indices are tiny in both fixed grids, including exterior hits. */
static bool sample(Trial *t, const Case *c, const MeshValue *cp, const double p[3],
                   const double origin[3], double ref)
{
    double theta[3];
    int lo[3];
    for (size_t d = 0; d < 3; ++d) {
        const double x = (p[d] - origin[d]) / spacing[d];
        lo[d] = (int)floor(x);
        theta[d] = x - lo[d];
    }
    MeshInterval value = {0};
    const uint64_t size[] = {1, 1, 1};
    for (int bit = 0; bit < 8; ++bit) {
        uint64_t start[3];
        double w = 1;
        for (size_t d = 0; d < 3; ++d) {
            const int high = (bit >> d) & 1;
            const int j = lo[d] + high, n = (int)c->n[d];
            w *= high ? theta[d] : 1 - theta[d];
            if (!c->periodic && (j < 0 || j >= n))
                w = 0;
            start[d] = (uint64_t)((j % n + n) % n);
        }
        if (w != 0) {
            MeshInterval corner;
            if (!read_tile(t, cp, 3, start, size, &corner))
                return false;
            value = add(value, scale(corner, w));
        }
    }
    return verify(t, value, ref);
}

/* A physical x of -1 m at origin zero and h_x = 3 m is index -1/3.
 * Euclidean quotient and remainder settle the seam before rounding.
 * Keep the denominator separate through the linear interpolation. */
static bool third_sample(Trial *t, const Case *c, const MeshValue *cp, const Dense *src)
{
    const int position = -1, h = 3;
    int lower = position / h, remainder = position % h;
    if (remainder < 0) {
        --lower;
        remainder += h;
    }
    const uint64_t size[] = {1, 1, 1};
    MeshInterval num = {0};
    for (int next = 0; next <= 1; ++next) {
        const int j = lower + next;
        if (!c->periodic && j < 0)
            continue;
        const uint64_t start[] = {(uint64_t)((j + 3) % 3), 0, 0};
        MeshInterval v;
        if (!read_tile(t, cp, 3, start, size, &v))
            return false;
        num = add(num, scale(v, next ? remainder : h - remainder));
    }
    const MeshInterval lo = scale(num, nextafter(1.0/h, -INFINITY));
    const MeshInterval hi = scale(num, nextafter(1.0/h, INFINITY));
    const MeshInterval result = {fmin(lo.lower, hi.lower), fmax(lo.upper, hi.upper)};
    /* Compare with the exact numerator, rounding the test interval
     * inward after multiplying back by 3. This only tightens the test. */
    const MeshInterval test = {nextafter(3*result.lower, INFINITY), nextafter(3*result.upper, -INFINITY)};
    const int64_t ref = 2*src->cell[0] + (c->periodic ? src->cell[40] : 0);
    return verify(t, test, (double)ref / src->scale);
}

static bool resample(Trial *t, const Case *c, const MeshValue *cp, const Dense *src, bool aligned)
{
    const double origin[] = {-2, 3, -4}, start[] = {-2.25, 4.5, 1};
    const double stride[] = {0.75, 2.5, 9}, coarse[] = {2, 2, 8};
    const int side = aligned ? 2 : 3;
    for (int i = 0; i < side; ++i)
        for (int j = 0; j < side; ++j)
            for (int k = 0; k < side; ++k) {
                const int index[] = {i, j, k};
                double p[3];
                for (size_t d = 0; d < 3; ++d)
                    p[d] = aligned ? origin[d] + index[d]*coarse[d] : start[d] + index[d]*stride[d];
                const int quarter[] = {aligned ? 8*i : 3*i-1, aligned ? 4*j : 5*j+3, aligned ? 8*k : 9*k+5};
                if (!sample(t, c, cp, p, origin, quarter_sample(c, src, quarter)))
                    return false;
            }
    return true;
}

/* Extract non-cubic sections normal to each axis and compare against
 * an independently indexed full field, with the last axis fastest. */
static bool sections(Trial *t, const Case *c, const MeshValue *cp, const Dense *src)
{
    for (size_t d = 0; d < 3; ++d) {
        uint64_t start[3] = {0}, size[] = {c->n[0], c->n[1], c->n[2]};
        size_t p = 0;
        MeshInterval slice[20];
        start[d] = size[d] = 1;
        if (!read_tile(t, cp, 3, start, size, slice))
            return false;
        for (size_t i = 0; i < MAX_SAMPLES; ++i) {
            const size_t index[] = {i/20, i/5%4, i%5};
            if (index[d] == 1 && !verify(t, slice[p++], (double)src->cell[i] / src->scale))
                return false;
        }
    }
    return true;
}

static bool joules(MeshInterval sum, double capacity, bool thermal, bool only_heat,
                   MeshInterval *out)
{
    if (!thermal || !only_heat || !(capacity > 0) || !isfinite(capacity))
        return false;
    *out = scale(scale(sum, spacing[0]*spacing[1]*spacing[2]), capacity);
    return true;
}

static bool regional(Trial *t, const MeshValue *cp, const Dense *src)
{
    const uint64_t start[] = {0, 0, 0}, size[] = {2, 2, 2};
    MeshInterval cells[8], sum = {0}, energy;
    if (!read_tile(t, cp, 3, start, size, cells))
        return false;
    int64_t numerator = 0;
    for (size_t p = 0; p < 8; ++p) {
        size_t i = p / 4, j = p / 2 % 2, k = p % 2;
        const int64_t v = src->cell[20*i + 5*j + k];
        if (!verify(t, cells[p], (double)v / src->scale))
            return false;
        sum = add(sum, cells[p]);
        numerator += v;
    }
    const double ref = (double)numerator / src->scale;
    return ref < 0 && verify(t, sum, ref) && verify(t, scale(sum, spacing[0]*spacing[1]*spacing[2]), 8*ref) &&
           joules(sum, 3, true, true, &energy) && verify(t, energy, 24*ref) &&
           joules(sum, 6, true, true, &energy) && verify(t, energy, 48*ref) &&
           !joules(sum, 0, true, true, &energy) && !joules(sum, -1, true, true, &energy) &&
           !joules(sum, 3, false, true, &energy) && !joules(sum, 3, true, false, &energy);
}

static bool projection(Trial *t, const MeshValue *cp, const Dense *src)
{
    const MeshAttr axis = {"axes", MESH_ATTR_U64_LIST, {.u64_list = {ids + 2, 1}}};
    MeshValue *plane = NULL;
    const uint64_t start[] = {1, 1}, size[] = {2, 3};
    MeshInterval lines[6];
    bool pass = call(t, "S49.field.cp.project.v1", (MeshRequest){"field.project", &axis, 1},
                     cp, NULL, "function.cp@1", &plane) && read_tile(t, plane, 2, start, size, lines);
    mesh_value_release(plane);
    for (size_t p = 0; pass && p < 6; ++p) {
        int64_t v = 0;
        for (size_t k = 0; k < 5; ++k)
            v += src->cell[20*(1+p/3) + 5*(1+p%3) + k];
        const double ref = (double)v / src->scale;
        pass = verify(t, lines[p], ref) && verify(t, scale(lines[p], spacing[2]), 4*ref);
    }
    return pass;
}

static bool clock_label(unsigned steps, const double h[3], double diffusivity,
                        bool only_heat, double *seconds)
{
    if (!only_heat || h[0] != h[1] || h[1] != h[2] || !(diffusivity > 0))
        return false;
    *seconds = steps * h[0] * h[0] / (4 * diffusivity);
    return true;
}

/* At one physical second a doubled diffusivity requires twice as many
 * heat steps. Read a real probe from both H and H² on this cubic job. */
static bool clocks(Trial *t, const Case *c, const MeshValue *h, const Dense *src)
{
    const double cubic[] = {2, 2, 2};
    const uint64_t start[] = {0, 0, 0}, size[] = {1, 1, 1};
    double seconds = 0;
    MeshValue *twice = NULL, *cp = NULL;
    MeshInterval probe;
    Dense next;
    direct(c, src, HEAT, &next);
    bool pass = !clock_label(1, spacing, 1, true, &seconds) &&
                !clock_label(1, cubic, 0, true, &seconds) &&
                !clock_label(1, cubic, 1, false, &seconds) &&
                clock_label(1, cubic, 1, true, &seconds) && seconds == 1 &&
                bridge(t, h, &cp) && read_tile(t, cp, 3, start, size, &probe) &&
                verify(t, probe, (double)src->cell[0] / src->scale) &&
                clock_label(1, cubic, 2, true, &seconds) && seconds == 0.5;
    mesh_value_release(cp);
    cp = NULL;
    pass = pass && clock_label(2, cubic, 2, true, &seconds) && seconds == 1 &&
           filter(t, c, HEAT, h, false, &twice) && bridge(t, twice, &cp) &&
           read_tile(t, cp, 3, start, size, &probe) && verify(t, probe, (double)next.cell[0] / next.scale);
    mesh_value_release(cp);
    mesh_value_release(twice);
    return pass;
}

/* Time zero uses the same CP descriptors, wrapped without evolving.
 * Whole-volume totals remain compact even at entry. */
static bool totals(Trial *t, const MeshValue *field, const Dense *src)
{
    MeshValue *v = NULL;
    MeshInterval sum, energy;
    int64_t num = 0;
    for (size_t p = 0; p < MAX_SAMPLES; ++p)
        num += src->cell[p];
    const double ref = (double)num / src->scale;
    bool pass = call(t, "S48.field.sum.v1", (MeshRequest){"function.sum", NULL, 0},
                     field, NULL, "scalar.interval@1", &v) &&
                ok(t, mesh_value_get_interval(t->ctx, v, &sum), "total") &&
                verify(t, sum, ref) && verify(t, scale(sum, spacing[0]*spacing[1]*spacing[2]), 8*ref) &&
                joules(sum, 3, true, true, &energy) && verify(t, energy, 24*ref);
    mesh_value_release(v);
    return pass;
}

bool physical_case(bool periodic)
{
    const Case c = {periodic ? "physical-wrap" : "physical-zero", {3, 4, 5}, 2, periodic};
    Trial t = {.policy = mesh_policy_default(), .domain = MESH_DOMAIN_INTERVAL};
    t.policy.precision = MESH_PRECISION_ENCLOSED;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.live_bytes = 32u * 1024 * 1024;
    cfg.budget.work_units = (size_t)UINT64_C(1000000000000);
    if (mesh_context_create(&cfg, &t.ctx) != MESH_OK)
        return false;
    const size_t start = mesh_context_usage(t.ctx).live_bytes;
    Dense src, first;
    plume_field(&c, &src);
    direct(&c, &src, HEAT, &first);
    MeshValue *input = NULL, *initial = NULL, *h = NULL, *cp = NULL;
    const int64_t duplicate[] = {0, 0}, invalid[] = {2049};
    bool pass = term_count_ok(c.terms) && term_count_ok(512) && !term_count_ok(513) &&
                !term_count_ok(0) && !offset_table(duplicate, 2) && !offset_table(invalid, 1) &&
                !within((MeshInterval){-1, 1}, 0) && !within((MeshInterval){1e-12, 2e-12}, 0) &&
                within(add(scale((MeshInterval){1, 1}, -1), (MeshInterval){1, 1}), 0) &&
                plumes(&t, &c, &input);
    const MeshSeparableFieldInput wrapper = {input};
    pass = pass && ok(&t, mesh_value_import(t.ctx, "field.separable_discrete@1", &wrapper,
                                          sizeof wrapper, &initial), "wrap") &&
           metadata(&t, initial, "field.separable_discrete@1") && totals(&t, initial, &src) &&
           regional(&t, input, &src) && custom(&t, &c, input, true, &src) &&
           filter(&t, &c, HEAT, input, true, &h);
    mesh_value_release(initial);
    mesh_value_release(input);
    pass = pass && bridge(&t, h, &cp) && totals(&t, h, &first) && regional(&t, cp, &first) &&
           sections(&t, &c, cp, &first) && projection(&t, cp, &first) &&
           derivatives(&t, &c, h, &first) &&
           resample(&t, &c, cp, &first, false) && resample(&t, &c, cp, &first, true) &&
           third_sample(&t, &c, cp, &first) && custom(&t, &c, h, false, &first);
    mesh_value_release(cp);
    mesh_value_release(h);
    /* Replay the validated source in a fresh field for the cubic case.
     * Only the index-space heat kernel is common to both geometries. */
    input = h = NULL;
    pass = pass && plumes(&t, &c, &input) && filter(&t, &c, HEAT, input, true, &h);
    mesh_value_release(input);
    pass = pass && clocks(&t, &c, h, &first);
    mesh_value_release(h);
    const MeshAccounting end = mesh_context_usage(t.ctx);
    pass = mesh_context_destroy(t.ctx) == MESH_OK && pass && start == end.live_bytes;
    printf("%s %s checks=%zu peak=%zu work=%zu output=%zu\n", c.name, pass ? "ok" : "FAIL",
           t.checks, end.peak_bytes, end.charged_work, end.emitted_bytes);
    return pass;
}
