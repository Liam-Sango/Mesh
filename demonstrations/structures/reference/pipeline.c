/* ST-T21. Carry exact public results into the next operator.
 * The host arithmetic below is deliberately limited to these small cases. */
#include "check.h"
#include <errno.h>

typedef struct {
    int64_t n, d;
} Q;

enum { LIMIT = 100000000 };

static Q fraction(int64_t n, int64_t d)
{
    /* Two cross-products of reduced operands fit in int64_t. */
    CHECK(d > 0 && n != INT64_MIN);
    int64_t a = n < 0 ? -n : n, b = d;
    while (b) {
        int64_t r = a % b;
        a = b;
        b = r;
    }
    Q x = {n/a, d/a};
    CHECK(-LIMIT < x.n && x.n < LIMIT && x.d < LIMIT);
    return x;
}

static Q integer(int n) { return fraction(n, 1); }
static Q add(Q x, Q y) { return fraction(x.n*y.d + y.n*x.d, x.d*y.d); }
static Q mul(Q x, Q y) { return fraction(x.n*y.n, x.d*y.d); }
static Q sub(Q x, Q y) { return add(x, (Q){-y.n, y.d}); }
static Q inv_pos(Q x) { return fraction(x.d, x.n); }
static Q absq(Q x) { return x.n < 0 ? (Q){-x.n, x.d} : x; }
static Q maxq(Q x, Q y) { return sub(x,y).n > 0 ? x : y; }
static MeshNumberInput input(Q x) { return ratio((int)x.n, (unsigned)x.d); }

static Q read_scalar(MeshValue *v)
{
    char text[64], *end;
    MeshBlob blob = {0};
    OK(mesh_value_export(ctx, v, "text/canonical", NULL, 0, &blob));
    CHECK(blob.size && blob.size < sizeof text);
    memcpy(text, blob.data, blob.size);
    size_t length = blob.size;
    mesh_blob_release(ctx, &blob);
    text[length] = '\0';
    errno = 0;
    int64_t n = strtoll(text, &end, 10), d = 1;
    CHECK(!errno && end != text && n > -LIMIT && n < LIMIT);
    if (*end == '/') {
        char *den = end + 1;
        d = strtoll(den, &end, 10);
        CHECK(!errno && end != den && d > 0 && d < LIMIT);
    }
    CHECK(end == text + length);
    return fraction(n, d);
}

static void read_column(MeshValue *x, size_t n, Q *out)
{
    for (size_t i = 0; i < n; ++i) {
        MeshAttr index = {.key="index", .kind=MESH_ATTR_U64, .as.u64=i};
        MeshValue *v = run("mesh.vector.entry.v1", "vector.entry", x, NULL,
                           &index, "scalar.rational@1");
        out[i] = read_scalar(v);
        mesh_value_release(v);
    }
}

static void column(MeshValue *factor, const int *rhs, size_t n, Q *out)
{
    MeshValue *load = vector(rhs, n);
    MeshValue *v = solve(factor, load);
    read_column(v, n, out);
    mesh_value_release(v);
    mesh_value_release(load);
}

static void port(void)
{
    const int row[][3] = {{0,1,0}, {1,-1,0}, {0,0,1}, {1,0,-1}};
    const int area[] = {20,20,20,10}, length[] = {2000,2000,2000,1000};
    int k[9] = {0};
    for (size_t e = 0; e < COUNT(row); ++e) {
        CHECK(200*area[e] % length[e] == 0);
        int stiffness = 200*area[e]/length[e];
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                k[3*i+j] += stiffness*row[e][i]*row[e][j];
    }
    MeshValue *a = csr(k, 3), *pattern = NULL;
    MeshValue *factor = ldlt(a, 3, &pattern);
    Q w[3];
    column(factor, row[0], 3, w);
    Q h = w[1];
    MeshNumberInput stiffness = input(inv_pos(h)), one = ratio(1,1), weights[12];
    for (int i = 0; i < 12; ++i)
        weights[i] = ratio(1 << i, 4096);
    const MeshRankOneFamilyInput model = {
        MESH_DOMAIN_Q, 1, 12, &stiffness, &one, &one, weights, ratio(0,1)
    };
    MeshValue *response = family(&model);
    MeshValue *unit = vector((int[]){1}, 1);
    MeshValue *probe = observe(response, unit);
    for (int code = 0; code < 4096; ++code) {
        uint64_t z[12];
        for (int j = 0; j < 12; ++j)
            z[j] = (code >> j) & 1;
        MeshValue *value = evaluate(probe, z, 12, true);
        Q scale = mul(read_scalar(value), inv_pos(h));
        mesh_value_release(value);
        Q end = mul(w[0],scale), upper = mul(w[1],scale), lower = mul(w[2],scale);

        /* Independent member equilibrium at all joints. Both paths have
         * positive stiffness, so these three equations fix the field. */
        Q changed = add(integer(2), fraction(2*code-4095,4096));
        Q u = mul(integer(2), sub(end,upper)), l = mul(integer(2), sub(end,lower));
        CHECK(changed.n > 0 && add(u,l).n == 0);
        CHECK(sub(sub(mul(changed,upper),u),integer(1)).n == 0);
        CHECK(sub(mul(integer(2),lower),l).n == 0);
    }
    mesh_value_release(probe);
    mesh_value_release(unit);
    mesh_value_release(response);
    mesh_value_release(factor);
    mesh_value_release(pattern);
    mesh_value_release(a);
    puts("port ok S66+S67->S27 physical-equilibrium=12288 cases=4096");
}

/* Two unit spans. The first carries self-weight proportional to area.
 * Its left end moves by +1 with zero slope. The tip carries +6. */
static void assemble(int first, int k[16], int f[4])
{
    const int local[4][4] = {
        {12,6,-12,6}, {6,4,-6,2}, {-12,-6,12,-6}, {6,2,-6,4}
    };
    int full[6][6] = {{0}}, load[6] = {0,0,0,0,6,0};
    for (int span = 0; span < 2; ++span) {
        int ei = span ? 1 : first, q = span ? 0 : 12*first;
        int line[4] = {q/2, q/12, q/2, -q/12};
        for (int i = 0; i < 4; ++i) {
            int r = 2*span+i;
            load[r] += line[i];
            for (int j = 0; j < 4; ++j)
                full[r][2*span+j] += ei*local[i][j];
        }
    }
    for (int i = 0; i < 4; ++i) {
        f[i] = load[i+2] - full[i+2][0];
        for (int j = 0; j < 4; ++j)
            k[4*i+j] = full[i+2][j+2];
    }
}

static void coupled(void)
{
    int base[16], edited[16], old[4], load[4];
    assemble(1, base, old);
    assemble(2, edited, load);
    CHECK(load[0] != old[0] && load[1] != old[1]);
    MeshValue *matrix = csr(base, 4), *pattern = NULL;
    MeshValue *factor = ldlt(matrix, 4, &pattern);
    Q x[4], direction[2][4], change[2][2];
    column(factor, load, 4, x);
    column(factor, (int[]){1,0,0,0}, 4, direction[0]);
    column(factor, (int[]){0,1,0,0}, 4, direction[1]);
    MeshNumberInput a[16], u[8], c[4], f[4], w[8], initial[4];
    for (int i = 0; i < 4; ++i) {
        f[i] = ratio(load[i],1);
        initial[i] = input(x[i]);
        for (int j = 0; j < 4; ++j) {
            a[4*i+j] = ratio(base[4*i+j],1);
            int delta = edited[4*i+j] - base[4*i+j];
            if (i < 2 && j < 2) {
                change[i][j] = integer(delta);
                c[2*i+j] = input(change[i][j]);
            } else {
                CHECK(!delta);
            }
        }
        for (int j = 0; j < 2; ++j) {
            u[2*i+j] = ratio(i == j,1);
            w[2*i+j] = input(direction[j][i]);
        }
    }
    CHECK(change[0][1].n != 0);
    const MeshWoodburyInput raw = {MESH_DOMAIN_Q,4,2,a,u,u,c,f,w,initial};
    MeshValue *m = import_value("system.woodbury@1",&raw,sizeof raw);
    MeshValue *v = run("S28.solve.v1","system.solve_updated",m,NULL,NULL,"vector.number@1");
    Q result[4];
    read_column(v, 4, result);

    /* Construct the reduced equations again, independently of S28.
     * U and V select the first two coordinates in global free order. */
    MeshNumberInput small[4], rhs[2];
    for (int i = 0; i < 2; ++i) {
        Q r = integer(0);
        for (int k = 0; k < 2; ++k)
            r = add(r, mul(change[i][k], x[k]));
        rhs[i] = input(r);
        for (int j = 0; j < 2; ++j) {
            Q t = integer(i == j);
            for (int k = 0; k < 2; ++k)
                t = add(t, mul(change[i][k], direction[j][k]));
            small[2*i+j] = input(t);
        }
    }
    const MeshBareissInput info = {2,small,4};
    const MeshNumericVectorInput right = {MESH_DOMAIN_Q,2,NULL,rhs};
    MeshValue *op = import_value("linear.bareiss@1",&info,sizeof info);
    MeshValue *b = import_value("vector.number@1",&right,sizeof right);
    MeshValue *solution = run("S71.bareiss.solve.v1","linear.solve",op,b,NULL,"vector.number@1");
    Q z[2];
    read_column(solution, 2, z);
    /* Unit-span cantilever formulas with Q=18, M=4, EI=2 at the joint.
     * The second span adds tip increments 2 and 3 to rigid transport. */
    const Q analytic[] = {{5,1},{13,2},{27,2},{19,2}};
    for (int i = 0; i < 4; ++i) {
        Q lift = x[i], residual = integer(-load[i]);
        for (int j = 0; j < 2; ++j)
            lift = sub(lift, mul(direction[j][i], z[j]));
        for (int j = 0; j < 4; ++j)
            residual = add(residual, mul(integer(edited[4*i+j]), result[j]));
        CHECK(!residual.n && !sub(result[i], lift).n && !sub(lift, analytic[i]).n);
    }
    mesh_value_release(solution);
    mesh_value_release(b);
    mesh_value_release(op);
    mesh_value_release(v);
    mesh_value_release(m);
    mesh_value_release(factor);
    mesh_value_release(pattern);
    mesh_value_release(matrix);
    puts("beam ok S67->S28=S71+lift rank=2 new-load=yes clamp=1 residual=0");
}

/* Exact LDLᵀ certificate on a small permutation-free host fixture.
 * Recompose before interpreting a pivot sign. */
static int positive(const int a[4])
{
    if (a[0] <= 0 || a[1] != a[2])
        return 0;
    Q d = integer(a[0]), l = fraction(a[2], a[0]);
    Q corner = mul(mul(l,d),l), tail = sub(integer(a[3]),corner);
    CHECK(!sub(mul(d,l),integer(a[1])).n);
    CHECK(!sub(add(corner,tail),integer(a[3])).n);
    return tail.n > 0;
}

static int certify(const int a[4], const int f[2], const Q t[2], const Q m[2], Q *radius)
{
    Q norm = integer(0), gap = integer(0);
    for (int i = 0; i < 2; ++i) {
        Q r = integer(f[i]), row = integer(0);
        for (int j = 0; j < 2; ++j) {
            Q k = integer(a[2*i+j]);
            r = sub(r, mul(k,t[j]));
            row = add(row, absq(sub(integer(i == j),mul(m[i],k))));
        }
        norm = maxq(norm, row);
        gap = maxq(gap, absq(mul(m[i],r)));
    }
    Q margin = sub(integer(1),norm);
    if (margin.n <= 0)
        return 0;
    *radius = mul(gap, inv_pos(margin));
    return 1;
}

static void enclosure(void)
{
    const int a[4] = {4,-1,-1,3}, f[2] = {1,2};
    const Q t[2] = {{45,100},{82,100}}, m[2] = {{1,4},{1,3}};
    CHECK(positive(a) && !positive((int[]){1,-1,-1,1}));
    MeshValue *matrix = csr(a, 2), *pattern = NULL;
    MeshValue *factor = ldlt(matrix, 2, &pattern);
    Q solution[2], radius;
    column(factor, f, 2, solution);
    CHECK(!certify(a,f,t,(Q[]){{1,1},{1,1}},&radius));
    CHECK(certify(a,f,t,m,&radius) && !sub(radius,fraction(3,400)).n);
    for (int i = 0; i < 2; ++i) {
        CHECK(sub(absq(sub(solution[i],t[i])),radius).n <= 0);
        Q r = integer(-f[i]);
        for (int j = 0; j < 2; ++j)
            r = add(r, mul(integer(a[2*i+j]),solution[j]));
        CHECK(!r.n);
    }
    /* A separated comparison is decidable. At a threshold inside the
     * first interval the same rule must withhold the decision. */
    CHECK(sub(add(t[0],radius),sub(t[1],radius)).n < 0);
    Q threshold = fraction(9,20);
    CHECK(sub(sub(t[0],radius),threshold).n < 0 && sub(add(t[0],radius),threshold).n > 0);
    mesh_value_release(factor);
    mesh_value_release(pattern);
    mesh_value_release(matrix);
    puts("certificate ok LDLt zero-pivot=refused contraction=1/3 radius=3/400 overlap=unresolved");
}

/* Construct the rotation used in T07 from an endpoint difference and
 * a non-orthogonal reference. The square roots here are exact integers. */
static int direction(const Q in[3], Q out[3])
{
    Q square = integer(0);
    for (int i = 0; i < 3; ++i)
        square = add(square, mul(in[i],in[i]));
    if (!square.n)
        return 0;
    int length = 1;
    while (length < 16 && sub(integer(length*length),square).n < 0)
        ++length;
    CHECK(!sub(integer(length*length),square).n);
    for (int i = 0; i < 3; ++i)
        out[i] = mul(in[i],fraction(1,length));
    return 1;
}

static int axes(const int delta[3], const int reference[3], Q frame[3][3])
{
    Q d[3], off[3], projection = integer(0);
    for (int i = 0; i < 3; ++i)
        d[i] = integer(delta[i]);
    if (!direction(d,frame[0]))
        return 0;
    for (int i = 0; i < 3; ++i)
        projection = add(projection,mul(frame[0][i],integer(reference[i])));
    for (int i = 0; i < 3; ++i)
        off[i] = sub(integer(reference[i]),mul(projection,frame[0][i]));
    if (!direction(off,frame[1]))
        return 0;
    for (int i = 0; i < 3; ++i) {
        int j = (i+1)%3, k = (i+2)%3;
        frame[2][i] = sub(mul(frame[0][j],frame[1][k]),mul(frame[0][k],frame[1][j]));
    }
    return 1;
}

static void orientation(void)
{
    const int delta[] = {1,2,2}, ref[] = {3,3,0};
    const int expected[3][3] = {{1,2,2},{2,1,-2},{-2,2,-1}};
    Q frame[3][3];
    CHECK(!axes((int[]){0,0,0}, ref, frame) && !axes(delta, delta, frame));
    CHECK(axes(delta, ref, frame));
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            CHECK(!sub(frame[i][j], fraction(expected[i][j],3)).n);
            Q dot = integer(0);
            for (int k = 0; k < 3; ++k)
                dot = add(dot, mul(frame[i][k],frame[j][k]));
            CHECK(!sub(dot,integer(i == j)).n);
        }
    puts("axes ok projected=orthonormal length=3 zero=refused parallel=refused");
}

/* A certified two-row interval elimination. Last diagonal is in [3,3.1],
 * first pivot 4, off-diagonal -1. All interval endpoints are exact. */
static void pivot_interval(void)
{
    Q l = fraction(-1,4), low = sub(integer(3),mul(l,integer(-1)));
    Q high = sub(fraction(31,10),mul(l,integer(-1)));
    Q rhs = sub(integer(2),l);
    CHECK(low.n > 0 && rhs.n > 0);
    Q y0 = mul(rhs,inv_pos(high)), y1 = mul(rhs,inv_pos(low));
    Q x0 = mul(add(integer(1),y0),fraction(1,4));
    Q x1 = mul(add(integer(1),y1),fraction(1,4));
    /* Cramer's rule at either endpoint, with the second system
     * multiplied throughout by ten to keep the input integral. */
    CHECK(!sub(y0,fraction(900,1140)).n && !sub(y1,fraction(9,11)).n);
    CHECK(!sub(x0,fraction(510,1140)).n && !sub(x1,fraction(5,11)).n);
    CHECK(!sub(mul(integer(-1),y1),fraction(-9,11)).n);
    puts("interval ok pivots=positive x=17/38..5/11 y=15/19..9/11");
}

int main(void)
{
    begin();
    orientation();
    pivot_interval();
    port();
    coupled();
    enclosure();
    finish();
    return 0;
}
