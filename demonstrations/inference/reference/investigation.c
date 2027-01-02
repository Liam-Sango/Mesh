/* Exact investigations on an editable common-cause network.
 * State 1 means unavailable, Y=2 means total failure, -1 means unobserved.
 * Remove B by changing Y to 2*A, retaining the output labels and event. */
#include "check.h"
#include <string.h>

typedef struct {
    unsigned a, b; /* failure rates in quarters, given a working source */
    bool dual;
    int root, y, path_b;
} Model;

static const Model base = {2, 2, true, -1, -1, -1};

typedef struct {
    unsigned z, best, failure, joint[6], left[8], right[12];
    size_t winner;
} Oracle;

static bool accepts(int evidence, unsigned state)
{
    return evidence < 0 || (unsigned)evidence == state;
}

/* No factor descriptors or separator lookups. Visit even impossible
 * tuples in declared order. Joint output order is Y then source. */
static Oracle direct(Model m)
{
    Oracle o = {0};
    size_t code = 0;
    for (unsigned r = 0; r < 2; ++r)
        for (unsigned a = 0; a < 2; ++a)
            for (unsigned b = 0; b < (m.dual ? 2u : 1u); ++b)
                for (unsigned y = 0; y < 3; ++y, ++code) {
                    unsigned w = r ? (a ? 4 : 0) : 3 * (a ? m.a : 4 - m.a);
                    if (m.dual)
                        w *= r ? (b ? 4 : 0) : (b ? m.b : 4 - m.b);
                    if (y != (m.dual ? a + b : 2 * a) || !accepts(m.root, r) ||
                        !accepts(m.y, y) || !accepts(m.path_b, b))
                        w = 0;
                    o.z += w;
                    o.joint[2 * y + r] += w;
                    o.left[4 * r + 2 * a + b] += w;
                    o.right[6 * a + 3 * b + y] += w;
                    if (y == 2)
                        o.failure += w;
                    if (w > o.best) {
                        o.best = w;
                        o.winner = code;
                    }
                }
    return o;
}

/* One mechanism per child, unit mass on every row, parent graph acyclic.
 * Inputs have common denominators and small arities checked by factor(). */
static bool bayesian(void)
{
    const size_t n = job.input.axis_count;
    bool known[4] = {false}, done[4] = {false};
    if (n > 4 || job.input.factor_count != n)
        return false;
    for (size_t i = 0; i < n; ++i) {
        const MeshInferenceFactor *f = &job.factors[i];
        if (!f->axis_count)
            return false;
        size_t child = f->axes[f->axis_count - 1], arity = job.arity[child];
        if (known[child])
            return false;
        known[child] = true;
        for (size_t j = 0; j < f->axis_count; ++j)
            for (size_t k = 0; k < j; ++k)
                if (f->axes[j] == f->axes[k])
                    return false;
        for (size_t j = 0; j < f->entry_count; j += arity) {
            size_t pos = (size_t)(f->entries - job.values) + j;
            uint64_t sum = 0;
            for (size_t k = 0; k < arity; ++k)
                sum += job.num[pos + k];
            if (sum != job.den[pos])
                return false;
        }
    }
    for (size_t count = 0; count < n; ++count) {
        bool found = false;
        for (size_t i = 0; i < n && !found; ++i) {
            const MeshInferenceFactor *f = &job.factors[i];
            size_t child = f->axes[f->axis_count - 1];
            bool ready = !done[child];
            for (size_t j = 0; j + 1 < f->axis_count; ++j)
                ready = ready && done[f->axes[j]];
            if (ready)
                found = done[child] = true;
        }
        if (!found)
            return false;
    }
    return true;
}

static void source(Model m)
{
    factor(0, 1, job.pos, (uint32_t[]){3, 1}, 4);
    factor(0, 2, job.pos, (uint32_t[]){4 - m.a, m.a, 0, 4}, 4);
    if (m.dual)
        factor(0, 2, (size_t[]){0, 2}, (uint32_t[]){4 - m.b, m.b, 0, 4}, 4);
}

static void status_table(bool dual, size_t owner, size_t first)
{
    const uint32_t both[] = {1,0,0, 0,1,0, 0,1,0, 0,0,1};
    const uint32_t single[] = {1,0,0, 0,0,1};
    factor(owner, dual ? 3 : 2, job.pos + first, dual ? both : single, 1);
}

static void source_evidence(Model m)
{
    if (m.root >= 0)
        observe(0, 0, (size_t)m.root);
    if (m.path_b >= 0)
        observe(2, 0, (size_t)m.path_b);
}

static unsigned scale(Model m)
{
    return m.dual ? 64 : 16;
}

/* Every topology receives new arities, bags, scopes and owners. Preserve
 * Y's external ID when its internal position changes from three to two. */
static void build(Model m)
{
    size_t y = m.dual ? 3 : 2;
    start(y + 1, false);
    job.labels[y] = 103;
    job.arity[y] = 3;
    job.input.bag_count = 2;
    job.bags[0] = (MeshInferenceBag){0, y, job.pos};
    job.bags[1] = (MeshInferenceBag){0, y, job.pos + 1};
    source(m);
    status_table(m.dual, 1, 1);
    REQUIRE(bayesian());
    source_evidence(m);
    if (m.y >= 0)
        observe(y, 1, (size_t)m.y);
}

static unsigned solve(Model m, bool failure)
{
    build(m);
    if (failure)
        observe(m.dual ? 3 : 2, 1, 2);
    MeshValue *p = prepare(m.dual ? 12 : 6);
    unsigned w = mass_units(p, scale(m));
    mesh_value_release(p);
    Oracle o = direct(m);
    REQUIRE(w == (failure ? o.failure : o.z));
    return w;
}

/* Keep the original factors and masks, but remove A and B from the
 * residual bags. Both totals and cell numerators travel through R09. */
static unsigned conditioned(void)
{
    job.bags[0] = (MeshInferenceBag){0, 1, job.pos};
    job.bags[1] = (MeshInferenceBag){0, 1, job.pos + 3};
    job.input.cutset_count = 2;
    job.input.cutset = job.pos + 1;
    return cutset(64);
}

/* Temporary masks never overwrite current evidence. Check every row
 * against the direct numerator and the separate two-axis cutset route. */
static void spanning(Model m, bool explain)
{
    Oracle expected = direct(m);
    unsigned z = solve(m, false), sum = 0;
    unsigned cut_mass = 0, cut_sum = 0, normalized = 0;
    if (m.dual) {
        build(m);
        cut_mass = conditioned();
        REQUIRE(cut_mass == expected.z);
    }
    for (size_t y = 0; y < 3; ++y)
        for (size_t r = 0; r < 2; ++r) {
            build(m);
            observe(m.dual ? 3 : 2, 1, y);
            observe(0, 0, r);
            MeshValue *p = prepare(m.dual ? 12 : 6);
            unsigned w = mass_units(p, scale(m));
            mesh_value_release(p);
            REQUIRE(w == expected.joint[2 * y + r]);
            sum += w;
            char cell[64];
            if (m.dual) {
                unsigned numerator = conditioned();
                REQUIRE(numerator == expected.joint[2 * y + r]);
                cut_sum += numerator;
                if (cut_mass) {
                    fraction(cell, numerator, cut_mass);
                    REQUIRE(units(cell, expected.z) == expected.joint[2 * y + r]);
                    ++normalized;
                }
            }
            if (z) {
                fraction(cell, w, z);
                REQUIRE(units(cell, z) == expected.joint[2 * y + r]);
            }
        }
    if (m.dual) {
        REQUIRE(cut_sum == cut_mass && normalized == (expected.z ? 6u : 0u));
        printf("S53 total=%u/64 masked=%u/64 normalized=%u\n", cut_mass, cut_sum, normalized);
    }
    REQUIRE(sum == z && solve(m, false) == z);
    if (explain)
        recover(scale(m), z, expected.best, expected.winner);
}

/* Cache only the two side tables. Updating an incoming message requires
 * a fresh join even if the corresponding local table was a hit. */
typedef struct {
    Model model;
    unsigned side[2][12];
    size_t builds, hits;
    bool live;
} Regions;

static void refresh(Regions *cache, Model m, size_t side)
{
    Model old = cache->model;
    bool same = side ? old.y == m.y :
        old.root == m.root && old.path_b == m.path_b && old.a == m.a && old.b == m.b;
    if (cache->live && same) {
        ++cache->hits;
        return;
    }
    start(3, false);
    job.input.bag_count = 1;
    job.bags[0] = (MeshInferenceBag){0, 3, job.pos};
    if (side) {
        job.arity[2] = 3;
        status_table(true, 0, 0);
        if (m.y >= 0)
            observe(2, 0, (size_t)m.y);
    } else {
        source(m);
        source_evidence(m);
    }
    size_t n = side ? 12 : 8;
    MeshValue *p = prepare(n);
    char data[12][64];
    marginal(p, 0, n, data);
    mesh_value_release(p);
    for (size_t k = 0; k < n; ++k)
        cache->side[side][k] = units(data[k], side ? 1 : 64);
    ++cache->builds;
}

static void regional(Regions *cache, Model m)
{
    REQUIRE(m.dual);
    refresh(cache, m, 0);
    refresh(cache, m, 1);
    cache->live = true;
    cache->model = m;
    /* The two-bit separator is 2*A+B. Keep both private coordinates
     * until their requested bins have been updated. No division at zeros. */
    unsigned left[8] = {0}, right[12] = {0}, joint[6] = {0}, mass = 0;
    for (size_t s = 0; s < 4; ++s)
        for (size_t r = 0; r < 2; ++r)
            for (size_t y = 0; y < 3; ++y) {
                unsigned w = cache->side[0][4 * r + s] * cache->side[1][3 * s + y];
                left[4 * r + s] += w;
                right[3 * s + y] += w;
                joint[2 * y + r] += w;
                mass += w;
            }
    Oracle expected = direct(m);
    REQUIRE(mass == expected.z && !memcmp(joint, expected.joint, sizeof joint));
    REQUIRE(!memcmp(left, expected.left, sizeof left) && !memcmp(right, expected.right, sizeof right));
    build(m);
    MeshValue *p = prepare(12);
    REQUIRE(mass == mass_units(p, 64));
    char rows[12][64];
    for (size_t t = 0; t < 2; ++t) {
        size_t n = t ? 12 : 8;
        marginal(p, t, n, rows);
        for (size_t i = 0; i < n; ++i)
            REQUIRE(units(rows[i], 64) == (t ? right[i] : left[i]));
    }
    mesh_value_release(p);
}

static void updates(void)
{
    Regions cache = {0};
    Model m = base;
    regional(&cache, m);
    regional(&cache, m);
    m.y = 0;
    regional(&cache, m);
    m.root = 1;
    regional(&cache, m);
    spanning(m, true);
    m.root = -1;
    regional(&cache, m);
    m.root = 0;
    m.y = 1;
    regional(&cache, m);
    spanning(m, true);
    m.a = 1;
    regional(&cache, m);
    /* Rehydrate the same accepted model without a physical hit. */
    cache.live = false;
    regional(&cache, m);
    REQUIRE(cache.builds == 10 && cache.hits == 6);
    printf("regional separator=4 states=8 builds=%zu hits=%zu zero+restore ok\n",
           cache.builds, cache.hits);
}

/* Remove and reintroduce the backup. A dangling observation invalidates
 * the transaction before publication. Re-test the unchanged old job. */
static bool commit(Model *live, Model staged)
{
    if ((!staged.dual && staged.path_b >= 0) || staged.a > 4 || staged.b > 4)
        return false;
    spanning(staged, false);
    *live = staged;
    return true;
}

static void topology(void)
{
    Model live = base;
    live.path_b = 1;
    Model single = live;
    single.dual = false;
    unsigned z = solve(live, false);
    REQUIRE(!commit(&live, single) && live.dual && solve(live, false) == z);
    live.y = single.y = 2;
    live.path_b = single.path_b = -1;
    Model both = live;
    REQUIRE(commit(&live, single) && solve(live, false) == 10);
    REQUIRE(commit(&live, both) && solve(live, false) == 28);
    puts("topology dangling=rejected removed=5/8 reconnected=7/16 retained=Y");
}

typedef struct {
    const char *id, *event;
    unsigned a, b, cost;
} Change;

typedef struct {
    const char *id;
    long delta, denominator;
    unsigned cost;
} Result;

typedef enum { VALID, INVALID, UNDEFINED } Status;

/* Evaluate a copy against the same observations and event definition.
 * Invalid and zero-mass rows have no numeric output or rank. */
static Status assess(Model original, unsigned u, unsigned z, Change c, Result *out)
{
    if (strcmp(c.event, "down") || !c.cost || c.cost > 3 || c.a > 4 || c.b > 4)
        return INVALID;
    Model m = original;
    m.a = c.a;
    m.b = c.b;
    unsigned mass = solve(m, false);
    if (!z || !mass)
        return UNDEFINED;
    unsigned failure = solve(m, true);
    long delta = (long)u * mass - (long)failure * z;
    *out = (Result){c.id, delta, (long)z * mass, c.cost};
    return VALID;
}

/* Cost units are positive. Exact signed cross products allow regressions.
 * All fixture masses are at most 64 and costs at most three. */
static bool ahead(Result a, Result b, bool per_cost)
{
    long x = a.delta * b.denominator * (per_cost ? b.cost : 1);
    long y = b.delta * a.denominator * (per_cost ? a.cost : 1);
    return x == y ? strcmp(a.id, b.id) < 0 : x > y;
}

static void rank_results(Result *rows, size_t n, bool per_cost, const char *const *expected)
{
    const Result *sorted[6];
    size_t used = 0;
    while (n) {
        const Result *item = &rows[--n];
        size_t i = used;
        /* Insert in the sorted suffix, scanning from the leading end. */
        for (size_t j = 0; j < used; ++j)
            if (ahead(*item, *sorted[j], per_cost)) {
                i = j;
                break;
            }
        for (size_t j = used; j > i; --j)
            sorted[j] = sorted[j - 1];
        sorted[i] = item;
        ++used;
    }
    for (size_t i = 0; i < used; ++i)
        REQUIRE(!strcmp(sorted[i]->id, expected[i]));
}

static void candidates(void)
{
    const Change options[] = {
        {"B", "down", 2, 1, 1}, {"AB", "down", 1, 1, 3}, {"A", "down", 1, 2, 1},
        {"wrong", "live", 1, 2, 1}, {"free", "down", 2, 1, 0}, {"worse", "down", 3, 2, 1}
    };
    const long expected[] = {6, 9, 6, 0, 0, -6}, per_cost[] = {6, 3, 6, 0, 0, -6};
    Result valid[6], row;
    size_t n = 0, invalid = 0;
    unsigned z = solve(base, false), u = solve(base, true);
    REQUIRE(z == 64 && u == 28);
    char reliability[64], slope[64];
    fraction(reliability, z - u, z);
    REQUIRE(!strcmp(reliability, "9/16"));
    for (size_t i = 0; i < sizeof options / sizeof options[0]; ++i) {
        Change c = options[i];
        Status status = assess(base, u, z, c, &row);
        if (status == INVALID) {
            REQUIRE(i == 3 || i == 4);
            ++invalid;
            continue;
        }
        REQUIRE(status == VALID);
        valid[n++] = row;
        REQUIRE(row.delta * 64 == expected[i] * row.denominator);
        REQUIRE(row.delta * 64 == per_cost[i] * row.denominator * row.cost);
        if (!strcmp(c.id, "A")) {
            /* Both risk and rate decrease. Divide their magnitudes. */
            fraction(slope, (uint64_t)row.delta * 4, (uint64_t)row.denominator * (base.a - c.a));
            REQUIRE(!strcmp(slope, "3/8"));
        }
    }
    REQUIRE(n == 4 && invalid == 2);
    rank_results(valid, n, false, (const char *[]){"AB", "A", "B", "worse"});
    rank_results(valid, n, true, (const char *[]){"A", "B", "AB", "worse"});
    Model observed = base;
    observed.path_b = 0;
    z = solve(observed, false);
    u = solve(observed, true);
    REQUIRE(z == 24 && u == 0);
    /* Observing B up differs from repairing it. With failure rate one,
     * that same observation is impossible. */
    REQUIRE(assess(observed, u, z, (Change){"off", "down", 2, 4, 1}, &row) == UNDEFINED);
    Model off = observed;
    off.b = 4;
    unsigned impossible = solve(off, false);
    REQUIRE(!impossible && assess(off, 0, impossible, options[0], &row) == UNDEFINED);
    observed.path_b = 1;
    z = solve(observed, false);
    u = solve(observed, true);
    REQUIRE(assess(observed, u, z, options[0], &row) == VALID);
    /* With B down, risks 28/40 and 22/28 give a negative change. */
    REQUIRE(z == 40 && u == 28 && 35 * row.delta == -3 * row.denominator);
    REQUIRE(solve(base, false) == 64 && solve(base, true) == 28);
    printf("reliability=%s delta/64=AB:9,A:6,B:6,worse:-6 per-cost=A,B,AB,worse secant=%s\n",
           reliability, slope);
    puts("risk incompatible=invalid cost0=invalid B-up=0 contradictory=undefined B-down=-3/35 base=7/16");
}

/* Score owners are A and B, including deterministic rows. Three channels
 * measure count, signed loss -2*A+B and a local (not upstream) A fault. */
static void losses(bool partial)
{
    Model m = base;
    if (partial)
        m.y = 1;
    build(m);
    job.input.statistic_count = 3;
    for (size_t j = 0; j < job.input.factor_count; ++j) {
        MeshInferenceFactor *f = &job.factors[j];
        int64_t *a = job.scores + 3 * (f->entries - job.values);
        f->statistics = a;
        if (j == 1 || j == 2)
            for (size_t k = 1; k < 4; k += 2) {
                a[3 * k] = 1;
                a[3 * k + 1] = j == 1 ? -2 : 1;
                a[3 * k + 2] = j == 1 && k == 1;
            }
    }
    MeshValue *p = prepare(12);
    if (partial)
        score_vector(p, (const char *[]){"3/8", "3/8", "-3/16", "3/16"},
                     (const char *[]){"1", "-1/2", "1/2"});
    else
        score_vector(p, (const char *[]){"1", "5/4", "-5/8", "3/8"},
                     (const char *[]){"5/4", "-5/8", "3/8"});
    mesh_value_release(p);
    /* Independent event route for the local fault, with the same evidence. */
    build(m);
    observe(0, 0, 0);
    observe(1, 0, 1);
    p = prepare(12);
    total(p, partial ? "3/16" : "3/8");
    mesh_value_release(p);
}

/* General factors. Input order stock (three states), demand (two).
 * Decode and transpose the table to sorted internal order for Mesh. */
static void transpose(void)
{
    const uint32_t prior[] = {1, 2, 3}, row[] = {0, 2, 1, 1, 2, 0};
    uint32_t packed[6];
    for (size_t i = 0; i < 6; ++i)
        packed[3 * (i % 2) + i / 2] = row[i];
    start(2, false);
    job.labels[0] = 101;
    job.labels[1] = 100;
    job.arity[1] = 3;
    job.input.bag_count = 1;
    job.bags[0] = (MeshInferenceBag){0, 2, job.pos};
    factor(0, 1, job.pos + 1, prior, 6);
    factor(0, 2, job.pos, packed, 2);
    MeshValue *p = prepare(6);
    char value[6][64];
    marginal(p, 0, 6, value);
    unsigned sum = 0;
    for (size_t s = 0; s < 3; ++s)
        for (size_t d = 0; d < 2; ++d) {
            unsigned w = units(value[3 * d + s], 12);
            REQUIRE(w == prior[s] * row[2 * s + d]);
            if (d)
                sum += w;
        }
    REQUIRE(sum == 4);
    mesh_value_release(p);
    observe(0, 0, 1);
    p = prepare(6);
    REQUIRE(mass_units(p, 12) == sum);
    marginal(p, 0, 6, value);
    mesh_value_release(p);
    for (size_t s = 0; s < 3; ++s)
        REQUIRE(2 * units(value[3 + s], 12) == (s == 2 ? 0 : sum));
    puts("transpose 2x3 both-orders stock|backorder=1/2,1/2,0");
}

static void negative_cases(void)
{
    const uint32_t row[] = {1, 1, 1, 1};
    start(2, false);
    factor(0, 2, job.pos, row, 2);
    factor(0, 2, (size_t[]){1, 0}, row, 2);
    REQUIRE(!bayesian());
    build(base);
    job.num[1] = 0;
    REQUIRE(!bayesian());
    start(2, false);
    job.input.bag_count = 2;
    job.bags[0] = (MeshInferenceBag){0, 1, job.pos};
    job.bags[1] = (MeshInferenceBag){0, 1, job.pos + 1};
    factor(0, 0, NULL, (uint32_t[]){3}, 2);
    factor(0, 1, job.pos, (uint32_t[]){2, 1}, 1);
    MeshValue *p = prepare(2);
    total(p, "9");
    mesh_value_release(p);
    job.values[0].numerator.sign = -1;
    MeshValue *bad = NULL;
    REQUIRE(mesh_value_import(ctx, "inference.input@1", &job.input, sizeof job.input, &bad)
            == MESH_INVALID && !bad);
    job.values[0].numerator = (MeshIntegerInput){0};
    p = prepare(2);
    REQUIRE(!mass_units(p, 2)); /* Refuse a zero base, even though the reduction succeeded. */
    mesh_value_release(p);
    puts("validation cyclic,row,negative,zero-base rejected scalar+isolated=9");
}

/* Apply the documented two-sweep cost model to the descriptors actually
 * solved. These rational-operation counts exclude validation and copies. */
static void ledger(void)
{
    build(base);
    size_t full = 0, upward = 0, retained = 0, worlds = 1;
    for (size_t i = 0; i < job.input.axis_count; ++i)
        worlds *= job.arity[i];
    for (size_t i = 0; i < job.input.bag_count; ++i) {
        const MeshInferenceBag *b = &job.bags[i], *p = &job.bags[b->parent];
        size_t rows = 1, separator = 1, owners = 0, children = 0;
        for (size_t j = 0; j < b->axis_count; ++j) {
            rows *= job.arity[b->axes[j]];
            if (i)
                for (size_t k = 0; k < p->axis_count; ++k)
                    if (p->axes[k] == b->axes[j])
                        separator *= job.arity[b->axes[j]];
        }
        for (size_t j = 0; j < job.input.factor_count; ++j)
            owners += job.factors[j].owner == i;
        for (size_t j = i + 1; j < job.input.bag_count; ++j)
            children += job.bags[j].parent == i;
        size_t up = rows * (owners + children + 1);
        upward += up;
        full += up + rows * (owners + (i != 0) + 3 * children + (children ? children - 1 : 0));
        retained += rows + 2 * separator;
    }
    size_t stream = worlds * (job.input.factor_count + 1);
    REQUIRE(stream == 120 && full == 136 && upward == 64 && retained == 30 && job.used == 22);
    printf("diamond derived input=%zu cache=%zu arithmetic stream=%zu S52=%zu inward=%zu\n",
           job.used, retained, stream, full, upward);
}

/* T17 at ten axes. Both endpoints of the sole edge belong to the
 * cutset. Its factor and the optional pin have empty residual scope. */
static unsigned cut_axis(int state)
{
    start(10, false);
    job.input.cutset_count = 2;
    job.input.cutset = job.pos;
    job.input.bag_count = 9;
    job.bags[0] = (MeshInferenceBag){0, 0, NULL};
    for (size_t i = 2; i < 10; ++i)
        job.bags[i - 1] = (MeshInferenceBag){0, 1, job.pos + i};
    factor(0, 2, job.pos, (uint32_t[]){1, 1, 1, 0}, 1);
    if (state >= 0)
        observe(0, 0, (size_t)state);
    return cutset(1);
}

static void cut_singleton(void)
{
    unsigned z = cut_axis(-1), first = cut_axis(0), last = cut_axis(1);
    /* Of 00, 01, 10 only 10 has the first bit set. Eight free bits. */
    REQUIRE(z == 3 * 256 && first == 512 && last == 256 && first + last == z);
    char p[64], q[64];
    fraction(p, first, z);
    fraction(q, last, z);
    REQUIRE(!strcmp(p, "2/3") && !strcmp(q, "1/3"));
    printf("S53 cut singleton total=%u posterior=%s,%s\n", z, p, q);
}

void investigations(void)
{
    negative_cases();
    transpose();
    ledger();
    cut_singleton();
    spanning(base, true);
    puts("joint Y,R=6 rows masks=S52 cut=A,B S53 verified");
    updates();
    topology();
    losses(false);
    losses(true);
    puts("S54 count,loss,local=5/4,-5/8,3/8 partial=1,-1/2,1/2");
    candidates();
}
