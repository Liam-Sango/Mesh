/* Exact pricing, sensitivities and grouped observations. See specification/scenarios.md. */
#include <mesh/formats/expression.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/polynomial.h>
#include <mesh/formats/process.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int64_t units, cost;
    uint64_t weight, copies;
    unsigned mask;
    bool complete;
} Sale;

static const Sale sales[] = {
    {4, 10, 1, 2, 0, true}, {8, 14, 2, 1, 1, true},
    {0, 99, 1, 1, 2, false}, /* missing units */
    {12, 12, 2, 2, 3, true}
};
enum { N = sizeof sales / sizeof sales[0], GRID = 4, STEPS = 1000 };
typedef struct { int64_t q, c; } Totals;
static MeshContext *ctx;

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "scenarios line %d: %s\n", \
    __LINE__, #test); exit(EXIT_FAILURE); } } while (0)
static void ok(MeshApiStatus status, const char *where)
{
    if (status != MESH_OK) {
        fprintf(stderr, "%s: %s\n", where, mesh_status_string(status));
        exit(EXIT_FAILURE);
    }
}

static MeshNumberInput number(int64_t z, uint32_t *limb)
{
    CHECK(z >= -(int64_t)UINT32_MAX && z <= UINT32_MAX);
    *limb = (uint32_t)(z < 0 ? -z : z);
    return (MeshNumberInput){.numerator = {(z > 0) - (z < 0), z != 0, z ? limb : NULL}};
}

static MeshValue *load(const char *name, const void *input, size_t len)
{
    MeshValue *v = NULL;
    ok(mesh_value_import(ctx, name, input, len, &v), name);
    return v;
}

static MeshValue *vector(size_t n, const int64_t *z)
{
    MeshNumberInput entries[GRID];
    uint32_t limbs[GRID];
    CHECK(n <= GRID);
    for (size_t i = 0; i < n; ++i)
        entries[i] = number(z[i], &limbs[i]);
    MeshNumericVectorInput src = {MESH_DOMAIN_Q, n, NULL, entries};
    return load("vector.number@1", &src, sizeof src);
}

static MeshValue *pin(const char *id, const char *op, MeshValue *a, MeshValue *b, MeshValue *c)
{
    MeshRequest req = {.operation_id = op};
    MeshValue *out = NULL;
    const MeshValue *args[] = {a, b, c};
    ok(mesh_call_specialist(ctx, id, &req, args, c ? 3 : b ? 2 : 1, NULL, &out), id);
    MeshValueInfo info;
    ok(mesh_value_describe(out, &info), "describe");
    CHECK(info.guarantee == MESH_PRECISION_EXACT);
    return out;
}

static MeshValue *part(MeshValue *v, size_t i)
{
    MeshValue *x = NULL;
    ok(mesh_tuple_get(ctx, v, i, &x), "tuple");
    return x;
}

static int64_t read_scalar(MeshValue *v)
{
    int64_t z;
    ok(mesh_value_get_i64(ctx, v, &z), "scalar");
    mesh_value_release(v);
    return z;
}

static void read_vector(MeshValue *v, size_t n, int64_t *out)
{
    MeshBlob buf = {0};
    ok(mesh_value_export(ctx, v, "array/row-major-i64", NULL, 0, &buf), "vector");
    CHECK(buf.size == n * sizeof *out);
    memcpy(out, buf.data, buf.size);
    mesh_blob_release(ctx, &buf);
    mesh_value_release(v);
}

static Totals compile_sales(void)
{
    Totals t = {0};
    for (size_t i = 0; i < N; ++i) {
        Sale s = sales[i];
        if (!s.complete)
            continue;
        CHECK(s.weight && s.copies && s.weight <= 2 && s.copies <= 2);
        CHECK(s.units >= 0 && s.units <= 16 && s.cost >= 0 && s.cost <= 16 && s.mask < 4);
        int64_t m = (int64_t)(s.weight * s.copies);
        t.q += m * s.units;
        t.c += m * s.cost;
    }
    return t;
}

/* Expanded record scan. The derivative oracle uses the exact central difference. */
static int64_t direct(int64_t p, bool affine)
{
    int64_t sum = 0;
    for (size_t i = 0; i < N; ++i)
        if (sales[i].complete)
            for (uint64_t j = 0; j < sales[i].copies; ++j)
                sum += (int64_t)sales[i].weight *
                    (sales[i].units * p * (affine ? 1 : p + 1) - sales[i].cost);
    return sum;
}

static MeshValue *polynomial(Totals t)
{
    uint32_t limbs[3];
    MeshPolynomialTermInput terms[3];
    size_t n = 0;
    for (size_t i = 0; i < 3; ++i) {
        int64_t z = i ? t.q : -t.c;
        if (z)
            terms[n++] = (MeshPolynomialTermInput){i, number(z, &limbs[i])};
    }
    MeshUnivariateInput f = {MESH_DOMAIN_Q, n, terms};
    return load("polynomial.univariate@1", &f, sizeof f);
}

static MeshValue *expression(Totals t)
{
    uint32_t q, c;
    MeshExpressionNode nodes[] = {
        {.op=MESH_EXPR_INPUT}, {.op=MESH_EXPR_CONSTANT, .constant=number(t.q, &q)},
        {.op=MESH_EXPR_MULTIPLY, .left=1, .right=0},
        {.op=MESH_EXPR_MULTIPLY, .left=2, .right=0},
        {.op=MESH_EXPR_ADD, .left=3, .right=2},
        {.op=MESH_EXPR_CONSTANT, .constant=number(t.c, &c)},
        {.op=MESH_EXPR_SUBTRACT, .left=4, .right=5}
    };
    MeshExpressionInput e = {MESH_DOMAIN_Q, 1, 7, 6, NULL, nodes};
    return load("expression.dag@1", &e, sizeof e);
}

typedef enum { FIXED, ROUNDED, RANKED, PREDICATE, VARIABLE_MEMBERS } Rule;
typedef enum { ALLOWED, LINE_ROUNDING, DISCRETE, NEW_COHORT } Decision;

/* Select this route only for the fixed polynomial and unchanged cohort.
 * Refusals must not expose a plausible but meaningless tangent. */
static Decision differentiate(Rule rule, MeshValue *dag, MeshValue *point,
                              MeshValue *dir, MeshValue **pair)
{
    *pair=NULL;
    if (rule==ROUNDED)
        return LINE_ROUNDING;
    if (rule==RANKED || rule==PREDICATE)
        return DISCRETE;
    if (rule!=FIXED)
        return NEW_COHORT;
    *pair=pin("S45.expression.forward.v1", "calculus.directional_derivative",
              dag, point, dir);
    return ALLOWED;
}

static void pricing(Totals t)
{
    int64_t one = 1, total = 0, sensitivity = 0;
    MeshValue *dag = expression(t), *dir = vector(1, &one);
    MeshValue *poly = polynomial(t);
    MeshValue *dp = pin("S25.poly.derivative.v1", "calculus.partial", poly, NULL, NULL);
    for (int64_t p = 0; p < STEPS; ++p) {
        MeshValue *point = vector(1, &p);
        MeshValue *pair=NULL;
        if (!p) {
            CHECK(differentiate(ROUNDED,dag,point,dir,&pair)==LINE_ROUNDING && !pair);
            CHECK(differentiate(RANKED,dag,point,dir,&pair)==DISCRETE && !pair);
            CHECK(differentiate(PREDICATE,dag,point,dir,&pair)==DISCRETE && !pair);
            CHECK(differentiate(VARIABLE_MEMBERS,dag,point,dir,&pair)==NEW_COHORT && !pair);
            puts("SC2 derivative_refusals=rounded,rank,predicate,membership no_output=yes");
        }
        CHECK(differentiate(FIXED,dag,point,dir,&pair)==ALLOWED && pair);
        int64_t y = read_scalar(part(pair, 0)), dy = read_scalar(part(pair, 1));
        mesh_value_release(pair);
        CHECK(y == direct(p, false));
        CHECK(2 * dy == direct(p+1, false) - direct(p-1, false));
        CHECK(y == read_scalar(pin("S45.expression.evaluate.v1", "expression.evaluate",
                                   dag, point, NULL)));
        mesh_value_release(point);
        uint32_t limb;
        MeshNumberInput x = number(p, &limb);
        MeshValue *scalar = load("scalar.rational@1", &x, sizeof x);
        CHECK(y == read_scalar(pin("S25.poly.evaluate.v1", "polynomial.evaluate", poly, scalar, NULL)));
        CHECK(dy == read_scalar(pin("S25.poly.evaluate.v1", "polynomial.evaluate", dp, scalar, NULL)));
        mesh_value_release(scalar);
        total += y;
        sensitivity += dy;
    }
    mesh_value_release(dp);
    mesh_value_release(poly);
    mesh_value_release(dir);
    mesh_value_release(dag);
    printf("SC1-2 q=%" PRId64 " cost=%" PRId64 " settings=%d sum=%" PRId64
           " derivative_sum=%" PRId64 "\n", t.q, t.c, STEPS, total, sensitivity);
}

static void grid(Totals t)
{
    int64_t prices[GRID] = {3, 0, 7, 3}, out[GRID];
    MeshValue *points = vector(GRID, prices);
    MeshValue *tree = pin("S76.tree.build.v1", "polynomial.tree_build", points, NULL, NULL);
    mesh_value_release(points);
    MeshValue *coeffs = vector(3, (int64_t[]){-t.c, t.q, t.q});
    read_vector(pin("S76.tree.evaluate.v1", "polynomial.tree_evaluate", tree, coeffs, NULL), GRID, out);
    mesh_value_release(coeffs);
    mesh_value_release(tree);
    for (size_t i = 0; i < GRID; ++i)
        CHECK(out[i] == direct(prices[i], false));
    puts("SC3 four tree evaluations including repeated price passed");
}

static bool target(Totals t, bool rounded, int64_t goal, int64_t *price)
{
    if (rounded || !t.q || (goal + t.c) % t.q)
        return false;
    *price = (goal + t.c) / t.q;
    return true;
}

static void decisions(Totals t)
{
    int64_t price;
    CHECK(target(t, false, 264, &price) && price == 5 && direct(price, true) == 264);
    CHECK(!target(t, true, 264, &price));
    CHECK(!target((Totals){0, t.c}, false, -t.c, &price));
    CHECK(!target(t, false, 265, &price));
    CHECK(4/10 + 4/10 + 4/10 != (4+4+4)/10);
    puts("SC4 price=5 rounded/flat/fractional refused, line truncation 0 vs batch 1");
}

static MeshValue *partition(size_t lo, size_t hi)
{
    int64_t rows[2*N];
    uint64_t weights[N], repeats[N];
    size_t k = 0;
    for (size_t i = lo; i < hi; ++i) {
        Sale s = sales[i];
        if (!s.complete)
            continue;
        rows[2*k] = s.units;
        rows[2*k+1] = s.cost;
        weights[k] = s.weight;
        repeats[k++] = s.copies;
    }
    if (!k)
        return NULL;
    MeshStatsInput input = {2, k, rows, weights, repeats};
    MeshValue *v = load("stats.weighted_summary@1", &input, sizeof input);
    MeshValue *summary = pin("S39.stats.summarize.v1", "stats.summarize", v, NULL, NULL);
    mesh_value_release(v);
    return summary;
}

static MeshValue *combine(MeshValue *x, MeshValue *y)
{
    if (!x || !y)
        return x ? x : y;
    MeshValue *v = pin("S39.stats.merge.v1", "stats.merge", x, y, NULL);
    mesh_value_release(x);
    mesh_value_release(y);
    return v;
}

static void statistics(void)
{
    CHECK(!combine(partition(0, 0), partition(2, 3)));
    MeshValue *s = combine(partition(0, 2), partition(2, 3));
    s = combine(s, partition(3, N));
    MeshValue *pair = pin("S39.stats.moments12.v1", "distribution.moments12", s, NULL, NULL);
    mesh_value_release(s);
    int64_t mu[2], cov[4], sums[2] = {0}, centered[4] = {0}, mass = 0;
    read_vector(part(pair, 0), 2, mu);
    read_vector(part(pair, 1), 4, cov);
    mesh_value_release(pair);
    for (size_t pass = 0; pass < 2; ++pass)
        for (size_t i = 0; i < N; ++i) {
            Sale r = sales[i];
            if (!r.complete)
                continue;
            int64_t x[] = {r.units, r.cost};
            for (uint64_t k = 0; k < r.copies * r.weight; ++k) {
                if (!pass) {
                    ++mass;
                    sums[0] += x[0];
                    sums[1] += x[1];
                } else {
                    for (size_t j = 0; j < 4; ++j)
                        centered[j] += (mass*x[j/2]-sums[j/2]) * (mass*x[j%2]-sums[j%2]);
                }
            }
        }
    CHECK(mass > 0);
    for (size_t i = 0; i < 2; ++i)
        CHECK(mu[i]*mass == sums[i]);
    for (size_t j = 0; j < 4; ++j)
        CHECK(cov[j]*mass*mass*mass == centered[j]);
    printf("SC5 mass=%" PRId64 " means=%" PRId64 ",%" PRId64 " covariance=%" PRId64
           ",%" PRId64 ",%" PRId64 ",%" PRId64 " empty=NULL\n",
           mass, mu[0], mu[1], cov[0], cov[1], cov[2], cov[3]);
}

/* Keep nonintegral moments exact. Multiplication by W or W² before
 * exporting lets the caller retain the common positive denominator. */
static void fractional(void)
{
    int64_t xs[]={1,3,2,2}, out[4];
    uint64_t weights[]={1,1};
    MeshStatsInput input = {2, 2, xs, weights, weights};
    MeshValue *s=load("stats.weighted_summary@1", &input, sizeof input);
    MeshValue *pair=pin("S39.stats.moments12.v1", "distribution.moments12", s, NULL, NULL);
    mesh_value_release(s);
    for (size_t j=0; j<2; ++j) {
        size_t n=j ? 4:2, offsets[]={0,1,2,3,4};
        uint32_t limbs[4];
        MeshNumberInput diagonal[4];
        for (size_t i=0; i<n; ++i)
            diagonal[i]=number((int64_t)n,&limbs[i]);
        MeshCsrInput d={MESH_DOMAIN_Q,n,n,n,offsets,offsets,n+1,n,diagonal,n};
        MeshValue *m=load("linear.csr@1",&d,sizeof d), *v=part(pair,j);
        read_vector(pin("S21.csr.apply.v1","linear.apply",m,v,NULL),n,out);
        mesh_value_release(m);
        mesh_value_release(v);
        for (size_t i=0; i<n; ++i) {
            int64_t a=xs[i/2]-xs[2+i/2], b=xs[i%2]-xs[2+i%2];
            CHECK(out[i]==(j ? a*b:xs[i]+xs[2+i]));
        }
    }
    mesh_value_release(pair);
    puts("SC5b means=(3,5)/2 covariance=(1,-1,-1,1)/4");
}

static void rollups(void)
{
    int64_t cells[4] = {0}, totals[4];
    for (size_t i = 0; i < N; ++i)
        if (sales[i].complete)
            cells[sales[i].mask] += (int64_t)(sales[i].weight * sales[i].copies);
    MeshValue *v = vector(4, cells);
    read_vector(pin("S94.subset.zeta.v1", "subset.zeta", v, NULL, NULL), 4, totals);
    mesh_value_release(v);
    for (unsigned a = 0; a < 4; ++a) {
        int64_t expected = 0;
        for (size_t i = 0; i < N; ++i)
            if (sales[i].complete && (sales[i].mask & a) == sales[i].mask)
                for (uint64_t j = 0; j < sales[i].copies; ++j)
                    expected += (int64_t)sales[i].weight;
        CHECK(totals[a] == expected);
    }
    puts("SC6 all four subset totals passed");
}

static void report(const char *stage)
{
    static size_t work, emitted;
    MeshAccounting a = mesh_context_usage(ctx);
    printf("%s Mesh charged_work=%zu emitted_bytes=%zu cumulative_peak_bytes=%zu\n",
           stage, a.charged_work-work, a.emitted_bytes-emitted, a.peak_bytes);
    work = a.charged_work;
    emitted = a.emitted_bytes;
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = UINT64_C(12000000000);
    ok(mesh_context_create(&cfg, &ctx), "context");
    size_t baseline=mesh_context_usage(ctx).live_bytes;
    Totals t = compile_sales();
    pricing(t);
    report("SC1-2");
    grid(t);
    report("SC3");
    decisions(t);
    statistics();
    fractional();
    report("SC5");
    rollups();
    report("SC6");
    MeshAccounting a = mesh_context_usage(ctx);
    printf("scenarios Mesh peak_bytes=%zu charged_work=%zu emitted_bytes=%zu\n",
           a.peak_bytes, a.charged_work, a.emitted_bytes);
    CHECK(a.live_bytes==baseline);
    ok(mesh_context_destroy(ctx), "destroy");
    return EXIT_SUCCESS;
}
