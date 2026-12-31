#include "exact.h"

/* Use the measured hierarchy responses to form exact gains. IDs are in
 * increasing order. Include an unsuccessful and a zero-denominator row. */
typedef struct {
    int stable, gain, denominator, mass, cost;
} Candidate;

static int choose(const Candidate *rows, size_t n, int by, int mass, int cost)
{
    int best = -1, num = 0, den = 1;
    for (size_t i = 0; i < n; i++) {
        const Candidate a = rows[i];
        const int units = by == 1 ? a.mass : by == 2 ? a.cost : 1;
        if (!a.stable || units <= 0 || a.mass > mass || a.cost > cost)
            continue;
        if (a.gain * den > num * a.denominator * units) {
            best = (int)i;
            num = a.gain;
            den = a.denominator * units;
        }
    }
    return best;
}

/* Four identical segments with two levels of elimination. Two leaves
 * meet at each branch, with one more common parent. Each leaf stiffness
 * is derived from its two physical springs. Full equilibrium checks all
 * seven DOFs even when a single leaf changes. */
static void hierarchy(void)
{
    int leaf[4]={0}, branch[2]={0}, old[4]={0};
    int builds=0, parents=0;
    Candidate rows[] = {{1,0,1,1,3}, {1,0,1,2,2}, {0,100,1,1,1}, {1,0,1,0,0}};
    Q baseline = integer(0);
    const int variants[][4]={{2,2,2,2},{6,2,2,2},{6,6,2,2},{2,2,2,2}};
    for (int t=0;t<4;t++) {
        int dirty[2]={0};
        for (int i=0;i<4;i++) {
            int k=variants[t][i];
            if (old[i]!=k) {
                leaf[i]=4*k/(2+k); /* twice the stiffness */
                dirty[i/2]=1;
                old[i]=k;
                ++builds;
            }
        }
        for (int i=0;i<2;i++)
            if (dirty[i]) {
                branch[i]=leaf[2*i]+leaf[2*i+1];
                parents++;
            }
        /* Each parent spring has stiffness 2. Let H = twice the sum
         * of its two child stiffnesses. Its condensed value is 2H/(4+H). */
        Q equivalent = integer(0);
        for (int j = 0; j < 2; ++j)
            equivalent = add(equivalent, fraction(2*branch[j],4+branch[j]));
        Q end = mul(integer(4),inv_pos(equivalent));
        Q reaction = integer(0), sum = integer(0);
        for (int j = 0; j < 2; ++j) {
            Q y = mul(end,fraction(4,4+branch[j])), interior = integer(0);
            Q force = mul(integer(2),sub(end,y));
            sum = add(sum,force);
            for (int i = 2*j; i < 2*j+2; ++i) {
                Q v = mul(y,fraction(2,2+old[i]));
                Q load = mul(integer(old[i]),v);
                Q transferred = mul(integer(2),sub(y,v));
                CHECK(!sub(load,transferred).n);
                reaction = add(reaction,load);
                interior = add(interior,transferred);
            }
            CHECK(!sub(interior,force).n);
        }
        CHECK(!sub(sum,integer(4)).n && !sub(reaction,integer(4)).n);
        const int num[]={2,36,20,2}, den[]={1,19,11,1};
        CHECK(!sub(end,fraction(num[t],den[t])).n);
        if (t == 0)
            baseline = end;
        if (t == 1 || t == 2) {
            Q gain = sub(baseline,end);
            rows[t-1].gain = (int)gain.n;
            rows[t-1].denominator = (int)gain.d;
        }
    }
    CHECK(builds==8 && parents==5);
    /* Exact endpoint fractions 2, 36/19, 20/11 give improvements
     * 2/19 and 2/11. The comparison has a strict margin. */
    CHECK(choose(rows, COUNT(rows), 0, 2, 3) == 1);
    CHECK(choose(rows, COUNT(rows), 1, 2, 3) == 0);
    CHECK(choose(rows, COUNT(rows), 2, 2, 3) == 1);
    CHECK(choose(rows, COUNT(rows), 0, 1, 3) == 0);
    CHECK(choose(rows, COUNT(rows), 0, 1, 2) == -1);
    rows[3].gain = 100;
    CHECK(choose(rows, COUNT(rows), 1, 1, 2) == -1);
    CHECK(choose(rows, COUNT(rows), 2, 1, 2) == -1);
    puts("hierarchy ok blocks=4 child-builds=8 parent-builds=5 best=both per-mass=one per-cost=both limits=checked");
}

static void limits(void)
{
    MeshConfig cfg=mesh_config_default();
    cfg.budget.max_terms=2;
    MeshContext *limited=NULL;
    OK(mesh_context_create(&cfg,&limited));
    MeshNumberInput a[]={ratio(1,1),ratio(2,1),ratio(3,1)};
    MeshNumericVectorInput input={MESH_DOMAIN_Q,3,NULL,a};
    MeshValue *v=NULL;
    CHECK(mesh_value_import(limited,"vector.number@1",&input,sizeof input,&v)==MESH_BUDGET && !v);
    input.length=1;
    OK(mesh_value_import(limited,"vector.number@1",&input,sizeof input,&v));
    mesh_value_release(v);
    OK(mesh_context_destroy(limited));

    const MeshNumberInput one=ratio(1,1);
    const MeshRankOneFamilyInput raw={MESH_DOMAIN_Q,1,1,&one,&one,&one,&one,ratio(0,1)};
    MeshValue *m=import_value("system.rank1_family@1",&raw,sizeof raw);
    MeshRequest req={.operation_id="system.solve_family"};
    v=NULL;
    CHECK(mesh_call_specialist(ctx,"S27.solve.v1",&req,(const MeshValue *[]){m},1,NULL,&v)
          ==MESH_GUARANTEE && !v);
    mesh_value_release(m);
    const MeshNumberInput almost=ratio(1023,1024);
    const MeshRankOneFamilyInput near={MESH_DOMAIN_Q,1,1,&one,&one,&one,&almost,ratio(0,1)};
    MeshValue *r=family(&near);
    v=evaluate(r,(uint64_t[]){0},1,false);
    entries(v,1,(const char *[]){"1024"});
    mesh_value_release(v);
    mesh_value_release(r);
    puts("limits ok budget=refused recovered=yes singular-family=refused near=1024");
}

/* Two orthogonal equal bars of length sqrt(2), EA=1. A unit load
 * gives flexibility sqrt(2). Bound the length between rationals
 * checked by squaring, then enclose the reciprocal system with S27. */
static MeshValue *enclosed(const char *pin, const char *op, MeshValue *a, MeshValue *b,
                           MeshAttr *attr, const char *format)
{
    MeshPolicy p=mesh_policy_default();
    p.precision=MESH_PRECISION_ENCLOSED;
    const MeshRequest q={op,attr,attr ? 1u : 0u};
    MeshValue *v=NULL;
    OK(mesh_call_specialist(ctx,pin,&q,(const MeshValue *[]){a,b},b ? 2 : 1,&p,&v));
    MeshValueInfo info;
    OK(mesh_value_describe(v,&info));
    CHECK(!strcmp(info.format_id,format) && info.domain==MESH_DOMAIN_INTERVAL &&
          info.guarantee==MESH_PRECISION_ENCLOSED);
    return v;
}

/* Round each endpoint away from its interior. All inputs in this
 * binary64 witness are finite and far from underflow and overflow. */
static MeshInterval plus(MeshInterval a, MeshInterval b)
{
    return (MeshInterval){nextafter(a.lower + b.lower, -INFINITY),
                          nextafter(a.upper + b.upper, INFINITY)};
}

static MeshInterval times(MeshInterval a, MeshInterval b)
{
    const double p[] = {a.lower * b.lower, a.lower * b.upper,
                        a.upper * b.lower, a.upper * b.upper};
    double lo = p[0], hi = p[0];
    for (size_t i = 1; i < COUNT(p); i++) {
        lo = fmin(lo, p[i]);
        hi = fmax(hi, p[i]);
    }
    return (MeshInterval){nextafter(lo, -INFINITY), nextafter(hi, INFINITY)};
}

static void contains(MeshInterval a, double value)
{
    CHECK(a.lower <= value && value <= a.upper && a.upper - a.lower < 1e-6);
}

static void irrational(void)
{
    /* Bisect the integer lattice at 1e-9 spacing. At most one tick of
     * rounding in a half-step. A capped coarse pass cannot decide h > .7. */
    int64_t lo = 0, hi = 1000000000;
    int steps = 0;
    while (hi-lo > 1) {
        int64_t mid = lo+(hi-lo)/2, width = hi-lo;
        if (2*mid*mid < INT64_C(1000000000000000000))
            lo = mid;
        else
            hi = mid;
        CHECK(2*(hi-lo) <= width+1);
        if (++steps == 2)
            CHECK(lo <= 700000000 && 700000000 <= hi);
    }
    CHECK(steps <= 30 && lo > 700000000);
    CHECK(2*lo*lo<INT64_C(1000000000000000000) && 2*hi*hi>INT64_C(1000000000000000000));
    const MeshInterval h = {nextafter(lo / 1e9, -INFINITY), nextafter(hi / 1e9, INFINITY)};
    const MeshInterval minus = {-1, -1};
    const MeshInterval term = times(times(h, h), h);
    /* Bar directions (h,h) and (-h,h). The two off-diagonal
     * coefficients cancel algebraically. Each diagonal is 2 h³. */
    contains(plus(term, times(minus, term)), 0);
    const MeshNumberInput stiffness = {.interval = plus(term, term)};
    const MeshNumberInput one={.interval={1,1}}, zero={0};
    const MeshRankOneFamilyInput model={MESH_DOMAIN_INTERVAL,1,1,&stiffness,&one,&one,&zero,zero};
    const MeshNumericVectorInput unit={MESH_DOMAIN_INTERVAL,1,NULL,&one};
    MeshValue *m=NULL,*u=NULL;
    OK(mesh_value_import(ctx,"system.rank1_family@1",&model,sizeof model,&m));
    OK(mesh_value_import(ctx,"vector.number@1",&unit,sizeof unit,&u));
    MeshValue *r=enclosed("S27.solve.v1","system.solve_family",m,NULL,NULL,"system.rank1_response@1");
    MeshValue *p=enclosed("S27.observe.v1","system.observe",r,u,NULL,"function.rank1_observable@1");
    MeshAttr z={.key="configuration",.kind=MESH_ATTR_U64_LIST,.as.u64_list={(uint64_t[]){1},1}};
    MeshValue *v=enclosed("S27.observation.evaluate.v1","function.evaluate",p,NULL,&z,"scalar.interval@1");
    MeshInterval b;
    OK(mesh_value_get_interval(ctx,v,&b));
    CHECK(b.lower>0 && b.lower*b.lower<2 && b.upper*b.upper>2 && b.upper-b.lower<1e-6);
    /* Identical diagonal responses. For load (1,-2), recover signed
     * member stresses from extension / length, then scatter both forces. */
    const MeshInterval y = times((MeshInterval){-2, -2}, b);
    const MeshInterval half = {0.5, 0.5};
    const MeshInterval first = times(half, plus(b, y));
    const MeshInterval second = times(half, plus(times(minus, b), y));
    CHECK(first.upper < 0 && second.upper < first.lower);
    contains(times(h, plus(first, times(minus, second))), 1);
    contains(times(h, plus(first, second)), -2);
    mesh_value_release(v);
    mesh_value_release(p);
    mesh_value_release(r);
    mesh_value_release(u);
    mesh_value_release(m);
    puts("geometry ok irrational length=sqrt(2) contained width<1e-6 stress=balanced");
}

void studies(void)
{
    hierarchy();
    limits();
    irrational();
}
