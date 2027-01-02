/* Compare small exact fields against dense.c and check large fields
 * against independent impulse identities. Only installed Mesh APIs. */
#include "checks.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const uint64_t ids[3] = {10, 20, 30};
static const uint32_t limbs[] = {0, 1, 2, 3, 4};

/* Inputs to this helper are limited to the constants in these fixtures. */
MeshNumberInput number(int v, unsigned d)
{
    MeshNumberInput n = {0};
    if (v)
        n.numerator = (MeshIntegerInput){v < 0 ? -1 : 1, 1, &limbs[abs(v)]};
    if (d > 1)
        n.denominator = (MeshIntegerInput){1, 1, &limbs[d]};
    n.interval.lower = n.interval.upper = (double)v / d;
    return n;
}

bool ok(Trial *t, MeshApiStatus s, const char *name)
{
    if (s == MESH_OK)
        return true;
    const MeshDiagnostic d = mesh_context_diagnostic(t->ctx);
    fprintf(stderr, "%s: %s (%s)\n", name, mesh_status_string(s), d.message ? d.message : "");
    return false;
}

bool metadata(Trial *t, const MeshValue *v, const char *format)
{
    MeshValueInfo info;
    return ok(t, mesh_value_describe(v, &info), format) && info.domain == t->domain &&
           info.guarantee == t->policy.precision && strcmp(info.format_id, format) == 0;
}

bool call(Trial *t, const char *pin, MeshRequest req, const MeshValue *a,
          const MeshValue *b, const char *format, MeshValue **out)
{
    const MeshValue *in[] = {a, b};
    MeshPolicy policy = t->policy;
    if (strcmp(format, "vector.number@1") == 0) {
        policy.compact_only = false;
        policy.allow_dense = true;
    }
    MeshApiStatus s = mesh_call_specialist(t->ctx, pin, &req, in, b ? 2 : 1, &policy, out);
    return ok(t, s, pin) && metadata(t, *out, format);
}

static bool source(Trial *t, const Case *c, MeshValue **out)
{
    const size_t size = c->terms * (c->n[0] + c->n[1] + c->n[2]);
    MeshNumberInput *coeff = calloc(size, sizeof *coeff);
    if (!coeff)
        return false;
    size_t p = 0;
    for (size_t r = 0; r < c->terms; ++r)
        for (size_t a = 0; a < 3; ++a)
            for (size_t i = 0; i < c->n[a]; ++i) {
                /* Large fixture has unit impulses at the three diagonal quarter points. */
                const int v = t->domain == MESH_DOMAIN_Q ? factor(c, r, a, i) :
                              (int)(i == (r + 1) * (c->n[a] / 4));
                coeff[p++] = number(v, 1);
            }
    const MeshCpInput cp = {t->domain, ids, c->n, 3, c->terms, coeff, size};
    const MeshApiStatus s = mesh_value_import(t->ctx, "function.cp@1", &cp, sizeof cp, out);
    free(coeff);
    return ok(t, s, "import") && metadata(t, *out, "function.cp@1");
}

bool filter(Trial *t, const Case *c, Filter op, const MeshValue *input,
            bool initial, MeshValue **out)
{
    /* Offsets apply at j-s, hence the first derivative uses the positive
     * weight at offset -1. Unselected derivative axes are identities. */
    const int64_t offsets[] = {-1, 0, 1};
    const MeshNumberInput one = number(1, 1);
    const MeshNumberInput smooth[] = {number(1, 4), number(1, 2), number(1, 4)};
    const MeshNumberInput first[] = {number(1, 2), number(0, 1), number(-1, 2)};
    const MeshNumberInput second[] = {one, number(-2, 1), one};
    const MeshNumberInput half[] = {number(1, 2), number(1, 2)};
    MeshGridKernelAxis axes[3];
    for (size_t d = 0; d < 3; ++d) {
        const bool active = op == HEAT || op == MIDPOINT || op == DX + d || op == DXX + d;
        const MeshNumberInput *w = op == HEAT ? smooth : op == MIDPOINT ? half :
                                   op <= DZ ? first : second;
        axes[d] = (MeshGridKernelAxis){ids[d], c->n[d], active ? (op == MIDPOINT ? 2 : 3) : 1,
                                      offsets + !active, active ? w : &one, one};
    }
    return apply_kernel(t, c, axes, input, initial, out);
}

bool apply_kernel(Trial *t, const Case *c, const MeshGridKernelAxis axes[3],
                  const MeshValue *input, bool initial, MeshValue **out)
{
    const MeshGridKernelInput k = {t->domain, c->periodic ? MESH_BOUNDARY_PERIODIC : MESH_BOUNDARY_ZERO,
                                   3, axes};
    MeshValue *kernel = NULL;
    const bool passed = ok(t, mesh_fields_kernel(t->ctx, &k, &kernel), "kernel") &&
        call(t, initial ? "S48.filter.cp.v1" : "S48.filter.field.v1",
             (MeshRequest){"signal.filter", NULL, 0}, kernel, input, "field.separable_discrete@1", out);
    mesh_value_release(kernel);
    return passed;
}

/* The three unit impulses sum to 3 K at every periodic heat step.
 * Cell width and volumetric heat capacities are powers of two, so
 * scaling these finite endpoints is exact in the reference range. */
static bool energy(Trial *t, MeshInterval sum)
{
    const double h = 1.0 / 128;
    const double capacity[] = {4194304, 8388608};
    const double expected[] = {6, 12}; /* joules above ambient */
    for (size_t i = 0; i < 2; ++i) {
        const double scale = capacity[i] * h * h * h;
        const double lo = scale * sum.lower, hi = scale * sum.upper;
        if (!(lo <= expected[i] && expected[i] <= hi && hi - lo <= 1e-8))
            return false;
        ++t->energy_checks;
    }
    return true;
}

static bool equal(Trial *t, const MeshValue *v, int64_t num, int64_t den, bool total)
{
    if (t->domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval x;
        const double ref = (double)num / (double)den;
        if (!ok(t, mesh_value_get_interval(t->ctx, v, &x), "read") ||
            !(x.lower <= ref && ref <= x.upper && x.upper - x.lower <= 1e-8))
            return false;
        if (total && !energy(t, x))
            return false;
    } else {
        /* All denominators in the dense oracle are powers of two. */
        while (den > 1 && num % 2 == 0) {
            num /= 2;
            den /= 2;
        }
        char ref[64];
        int n = den == 1 ? snprintf(ref, sizeof ref, "%" PRId64, num) :
                snprintf(ref, sizeof ref, "%" PRId64 "/%" PRId64, num, den);
        MeshBlob text = {0};
        if (!ok(t, mesh_value_export(t->ctx, v, "text/canonical", NULL, 0, &text), "read"))
            return false;
        const bool match = n > 0 && (size_t)n == text.size && !memcmp(ref, text.data, text.size);
        if (!match)
            fprintf(stderr, "expected %s, got %.*s\n", ref, (int)text.size, (const char *)text.data);
        mesh_blob_release(t->ctx, &text);
        if (!match)
            return false;
    }
    ++t->checks;
    return true;
}

static bool scalar(Trial *t, const MeshValue *input, bool entry, size_t i, int64_t num, int64_t den)
{
    MeshValue *v = NULL;
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
    const MeshRequest req = entry ? (MeshRequest){"vector.entry", &index, 1} :
                                   (MeshRequest){"function.sum", NULL, 0};
    const bool pass = call(t, entry ? "mesh.vector.entry.v1" : "S48.field.sum.v1", req,
                           input, NULL, t->domain == MESH_DOMAIN_Q ? "scalar.rational@1" :
                           "scalar.interval@1", &v) && equal(t, v, num, den, !entry);
    mesh_value_release(v);
    return pass;
}

/* After one or two steps, three isolated impulses still have disjoint
 * support. Inspect a neighborhood of each, plus a point outside all three.
 * The squared 1-D kernel has numerator [1,4,6,4,1] over 16. */
static bool impulse_patch(Trial *t, const MeshValue *tile, unsigned step, bool project, bool empty)
{
    const int64_t taps[2][3] = {{1, 2, 1}, {4, 6, 4}};
    const int64_t *w = taps[step - 1];
    const int64_t d = step == 1 ? 4 : 16;
    if (empty)
        return scalar(t, tile, true, 0, 0, 1);
    size_t pos = 0;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < (project ? 1 : 3); ++k)
                if (!scalar(t, tile, true, pos++, w[i] * w[j] * (project ? 1 : w[k]),
                            d * d * (project ? 1 : d)))
                    return false;
    return true;
}

static bool window(Trial *t, const Case *c, const MeshValue *cp, const Dense *ref, bool project,
                   unsigned step, size_t patch)
{
    const size_t dims = project ? 2 : 3;
    const uint64_t start = patch ? patch * (c->n[0] / 4) - 1 : 0, side = patch ? 3 : 1;
    const uint64_t starts[] = {start, start, start}, sizes[] = {side, side, side};
    const uint64_t *extent = ref ? c->n : sizes;
    const size_t entries = extent[0] * extent[1] * (project ? 1 : extent[2]);
    const MeshAttr attrs[] = {
        {"starts", MESH_ATTR_U64_LIST, {.u64_list = {starts, dims}}},
        {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {extent, dims}}}
    };
    MeshValue *tile = NULL;
    MeshValueInfo info;
    bool pass = call(t, "S49.field.cp.tile.v1", (MeshRequest){"field.materialize_tile", attrs, 2},
                     cp, NULL, "vector.number@1", &tile) &&
                mesh_value_describe(tile, &info) == MESH_OK &&
                info.logical_axis_count_known && info.logical_axis_count == entries;
    if (pass && !ref)
        pass = impulse_patch(t, tile, step, project, patch == 0);
    if (ref) {
        const size_t depth = project ? c->n[2] : 1;
        for (size_t i = 0; pass && i < entries; ++i) {
            int64_t sum = 0;
            for (size_t k = 0; k < depth; ++k)
                sum += ref->cell[i * depth + k];
            pass = scalar(t, tile, true, i, sum, ref->scale);
        }
    }
    mesh_value_release(tile);
    return pass;
}

static bool observe(Trial *t, const Case *c, const MeshValue *field, const Dense *ref, unsigned step)
{
    MeshValue *cp = NULL, *projection = NULL;
    const MeshAttr axis = {"axes", MESH_ATTR_U64_LIST, {.u64_list = {ids + 2, 1}}};
    int64_t total = ref ? 0 : 3;
    if (ref)
        for (size_t i = 0; i < c->n[0] * c->n[1] * c->n[2]; ++i)
            total += ref->cell[i];
    bool pass = scalar(t, field, false, 0, total, ref ? ref->scale : 1) &&
        call(t, "B10.separable.cp.v1", (MeshRequest){"convert.cp", NULL, 0}, field,
             NULL, "function.cp@1", &cp) &&
        call(t, "S49.field.cp.project.v1", (MeshRequest){"field.project", &axis, 1},
             cp, NULL, "function.cp@1", &projection);
    for (size_t p = 0; pass && p <= (ref ? 0 : c->terms); ++p)
        pass = window(t, c, cp, ref, false, step, p) && window(t, c, projection, ref, true, step, p);
    mesh_value_release(projection);
    mesh_value_release(cp);
    return pass;
}

/* A tiny output allowance must not publish a partial scalar. Run in
 * isolation so a deliberately exhausted budget cannot affect the oracle. */
static bool check_limit(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.output_bytes = 1;
    cfg.budget.live_bytes = 32u * 1024 * 1024;
    MeshContext *ctx = NULL;
    if (mesh_context_create(&cfg, &ctx) != MESH_OK)
        return false;
    const size_t start = mesh_context_usage(ctx).live_bytes;
    const MeshNumberInput q = number(1, 1);
    MeshValue *v = NULL;
    int64_t out = -1;
    const bool refused = mesh_value_import(ctx, "scalar.rational@1", &q, sizeof q, &v) == MESH_OK &&
                         mesh_value_get_i64(ctx, v, &out) == MESH_BUDGET && out == -1;
    mesh_value_release(v);
    const MeshAccounting end = mesh_context_usage(ctx);
    return mesh_context_destroy(ctx) == MESH_OK && refused && end.live_bytes == start && !end.emitted_bytes;
}

/* The 2 x 2 identity slice has no one-product representation. Test the
 * same input at both limits so a general import failure cannot pass. */
static bool check_rank(size_t limit)
{
    const Case c = {"diagonal", {2, 2, 1}, 2, false};
    const MeshNumberInput z = number(0, 1), u = number(1, 1);
    const MeshNumberInput factors[] = {u,z, u,z, u, z,u, z,u, u};
    const MeshCpInput input = {MESH_DOMAIN_Q, ids, c.n, 3, c.terms, factors, 10};
    const Dense expected = {{1, 0, 0, 1}, 1};
    Trial t = {.policy = mesh_policy_default(), .domain = MESH_DOMAIN_Q};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.max_rank = limit;
    cfg.budget.live_bytes = 32u * 1024 * 1024;
    cfg.budget.work_units = (size_t)UINT64_C(1000000000000);
    if (mesh_context_create(&cfg, &t.ctx) != MESH_OK)
        return false;
    const size_t start = mesh_context_usage(t.ctx).live_bytes;
    MeshValue *cp = NULL;
    const MeshApiStatus s = mesh_value_import(t.ctx, "function.cp@1", &input, sizeof input, &cp);
    bool pass = limit == 1 ? s == MESH_BUDGET && !cp :
        s == MESH_OK && metadata(&t, cp, "function.cp@1") &&
        window(&t, &c, cp, &expected, false, 0, 0) && t.checks == 4;
    mesh_value_release(cp);
    const MeshAccounting end = mesh_context_usage(t.ctx);
    pass = mesh_context_destroy(t.ctx) == MESH_OK && pass && end.live_bytes == start &&
           (limit != 1 || !end.emitted_bytes);
    printf("diagonal rank-limit=%zu %s import=%s checks=%zu peak=%zu work=%zu output=%zu\n",
           limit, pass ? "ok" : "FAIL", mesh_status_string(s), t.checks, end.peak_bytes,
           end.charged_work, end.emitted_bytes);
    return pass;
}

static bool run(const Case *c, bool large)
{
    Trial t = {.policy = mesh_policy_default(), .domain = large ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q};
    t.policy.precision = large ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    MeshConfig cfg = mesh_config_default();
    /* Allow admission of the largest projection at the same cap on
     * every large grid. Record actual usage independently below. */
    cfg.budget.live_bytes = (large ? 64u : 32u) * 1024 * 1024;
    cfg.budget.work_units = (size_t)UINT64_C(1000000000000);
    if (mesh_context_create(&cfg, &t.ctx) != MESH_OK)
        return false;
    const MeshAccounting start = mesh_context_usage(t.ctx);
    Dense in, first, ref;
    MeshValue *base = NULL, *state = NULL, *result = NULL;
    bool pass = source(&t, c, &base) && filter(&t, c, HEAT, base, true, &state);
    mesh_value_release(base);
    if (!large) {
        expand(c, &in);
        direct(c, &in, HEAT, &first);
        if (c->terms == 1)
            pass = pass && first.cell[7] == (c->periodic ? 8 : 1);
    }
    pass = pass && observe(&t, c, state, large ? NULL : &first, 1);
    for (Filter op = HEAT; pass && op <= (large ? HEAT : MIDPOINT); ++op) {
        if (!large)
            direct(c, &first, op, &ref);
        pass = filter(&t, c, op, state, false, &result) &&
               observe(&t, c, result, large ? NULL : &ref, 2);
        mesh_value_release(result);
        result = NULL;
    }
    mesh_value_release(state);
    const MeshAccounting end = mesh_context_usage(t.ctx);
    const bool clean = end.live_bytes == start.live_bytes;
    const MeshApiStatus closed = mesh_context_destroy(t.ctx);
    pass = pass && clean && closed == MESH_OK && (!large || t.energy_checks == 4);
    printf("%s %s checks=%zu peak=%zu work=%zu output=%zu\n", c->name, pass ? "ok" : "FAIL",
           t.checks, end.peak_bytes, end.charged_work, end.emitted_bytes);
    return pass;
}

int main(void)
{
    _Static_assert(SIZE_MAX >= UINT64_C(1000000000000), "reference requires wide Mesh work counters");
    const Case cases[] = {
        {"pulse-zero", {2, 2, 2}, 1, false}, {"pulse-wrap", {2, 2, 2}, 1, true},
        {"mixed-zero", {3, 4, 5}, 3, false}, {"mixed-wrap", {3, 4, 5}, 3, true}
    };
    printf("Mesh %s\n", mesh_version());
    if (!check_limit()) {
        fprintf(stderr, "output refusal failed\n");
        return EXIT_FAILURE;
    }
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        if (!run(&cases[i], false))
            return EXIT_FAILURE;
    const Case capacity[] = {
        {"volume-2048", {2048, 2048, 2048}, 3, true},
        {"volume-4096", {4096, 4096, 4096}, 3, true},
        {"volume-8192", {8192, 8192, 8192}, 3, true}
    };
    if (!run(&capacity[0], true) || !check_rank(1) || !check_rank(2))
        return EXIT_FAILURE;
    for (size_t i = 1; i < sizeof capacity / sizeof capacity[0]; ++i)
        if (!run(&capacity[i], true))
            return EXIT_FAILURE;
    puts("thermal ok joules=6,12 steps=1,2 checks-per-volume=4");
    if (!physical_case(false) || !physical_case(true))
        return EXIT_FAILURE;
    if (!exact_energy(&cases[0]) || !exact_energy(&cases[1]))
        return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
