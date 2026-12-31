/* ST-T22. Two axial bars in series with a prescribed left translation.
 * Positive x points right. Compression has negative signed stress.
 * Each immutable recipe is sufficient to rebuild the study from scratch. */
#include "exact.h"

enum { COMPLIANCE, TRANSLATION, STRESS, OBJECTIVES };
enum { RAW, MASS, COST, BASES };
enum { CAPACITY = 12 };
typedef struct {
    int modulus, area, density; /* kN/mm², mm², units of 1/80000 kg/mm³ */
    Q nu;
} Bar;

typedef struct {
    char id;
    Bar first;
    int cost;
} Edit;

typedef struct {
    Bar left, right;
    int length, support, acceleration, end_load;
    Q gravity_weight, end_weight;
} Model;

typedef struct {
    Model model;
    Edit edits[CAPACITY];
    int mass_cap, cost_cap;
    unsigned revision, cursor;
} Snapshot;

typedef struct {
    Q volume, mass, shear, k, gravity;
} Element;

typedef struct {
    Q mass, joint, tip, stress[2], objective[OBJECTIVES];
} Field;

typedef enum { SOLVED, INVALID, MECHANISM } Status;
typedef struct {
    Edit edit;
    Status status;
    Field field;
    Q added;
} Row;

typedef struct {
    unsigned revision;
    Field base;
    Row rows[CAPACITY];
    size_t builds;
} Study;

typedef struct {
    Edit edit;
    Q gain, rate;
} Score;

typedef struct {
    unsigned revision;
    Score items[CAPACITY];
    size_t n;
} Order;

static void equal(Q a, Q b)
{
    CHECK(a.n == b.n && a.d == b.d);
}

static const Snapshot recipe = {
    .model = {{200,20,2,{3,10}}, {200,40,0,{3,10}}, 2000, 1, -2000000, -4, {1,1}, {3,2}},
    .edits = {
        {'D', {400,20,2,{3,10}}, 2}, {'B', {200,40,2,{1,4}}, 1},
        {'N', {100,40,1,{3,10}}, 1}, {'W', {100,20,4,{3,10}}, 1},
        {'T', {250,40,3,{3,10}}, 2}, {'C', {200,60,2,{3,10}}, 3},
        {'A', {200,40,2,{3,10}}, 1}, {'L', {200,20,0,{3,10}}, 2},
        {'H', {200,80,2,{3,10}}, 1}, {'K', {400,40,2,{3,10}}, 5},
        {'I', {200,40,2,{1,2}}, 1}, {'U', {0,0,0,{0,1}}, 1}
    },
    .mass_cap = 2, .cost_cap = 3, .revision = 7, .cursor = 4
};

static int valid(Bar b)
{
    return b.modulus > 0 && b.area > 0 && b.density >= 0 &&
           add(integer(1), b.nu).n > 0 && sub(fraction(1,2), b.nu).n > 0;
}

/* Construct the distributed weight first. The 10^6 divisor converts
 * kg mm/s² to kN. A truss assigns half the resultant to each end. */
static Element element(Bar b, int length, int acceleration)
{
    CHECK(valid(b) && length > 0);
    Q E = integer(b.modulus), A = integer(b.area), rho = fraction(b.density, 80000);
    Q volume = mul(A, integer(length));
    Q shear = mul(E, inv_pos(mul(integer(2), add(integer(1), b.nu))));
    Q line = mul(mul(rho, A), fraction(acceleration, 1000000));
    Element e = {volume, mul(rho, volume), shear, mul(mul(E,A), fraction(1,length)),
                 mul(line, fraction(length,2))};
    return e;
}

/* Independent section cuts for this fixed loading. The first force
 * is -(6+m) kN, the second -6. Recover compliance as the rigid work
 * plus force times extension in each bar. No matrix or lift is used. */
static void oracle(Model m, Element left, Element right, Field f)
{
    Bar b = m.left;
    Q mass = fraction(b.area * b.density, 40);
    Q thrust = add(integer(6), mass);
    Q shortening = mul(thrust, fraction(2000, b.modulus * b.area));
    equal(left.volume, integer(2000 * b.area));
    equal(right.volume, integer(80000));
    equal(left.shear, fraction(b.modulus * b.nu.d, 2 * (b.nu.d + b.nu.n)));
    equal(right.shear, fraction(1000,13));
    equal(left.mass, mass);
    equal(right.mass, integer(0));
    equal(left.gravity, mul(integer(-1), mass));
    equal(right.gravity, integer(0));
    equal(f.mass, mass);
    equal(f.joint, sub(integer(1), shortening));
    equal(f.tip, sub(fraction(-1,2), shortening));
    equal(f.stress[0], mul(thrust, fraction(-1, b.area)));
    equal(f.stress[1], fraction(-3,20));
    equal(f.objective[COMPLIANCE],
          add(sub(integer(3), mul(integer(2), mass)), mul(thrust, shortening)));
    equal(f.objective[TRANSLATION], add(fraction(1,2), shortening));
    /* All left stresses in the allowed study are at least 3/20 in
     * magnitude except the over-budget H, where the right bar governs. */
    Q left_peak = mul(thrust, fraction(1, b.area));
    equal(f.objective[STRESS], 20 * left_peak.n < 3 * left_peak.d ? fraction(3,20) : left_peak);
}

/* R03–05. Each fresh job gets its own pattern and factor. Gravity is
 * reassembled before the combination, and the lift is included once. */
static Field evaluate_model(Model m)
{
    Element a = element(m.left, m.length, m.acceleration);
    Element b = element(m.right, m.length, m.acceleration);
    Q weight[] = {a.gravity, add(a.gravity,b.gravity), b.gravity};
    Q point[] = {integer(0), integer(0), integer(m.end_load)}, force[3];
    for (size_t i = 0; i < 3; ++i)
        force[i] = add(mul(m.gravity_weight,weight[i]), mul(m.end_weight,point[i]));
    Q d = integer(m.support);
    int k = integral(a.k), h = integral(b.k);
    int matrix[] = {k+h, -h, -h, h};
    int rhs[] = {integral(add(force[1], mul(a.k,d))), integral(force[2])};
    MeshValue *mat = csr(matrix,2), *pattern = NULL, *factor = ldlt(mat,2,&pattern);
    MeshValue *load = vector(rhs,2), *x = solve(factor,load);
    Q u[2];
    read_column(x, 2, u);
    mesh_value_release(x);
    mesh_value_release(load);
    mesh_value_release(factor);
    mesh_value_release(pattern);
    mesh_value_release(mat);

    Field f = {.mass = add(a.mass,b.mass), .joint = u[0], .tip = u[1]};
    Q dl = sub(f.joint,d), dr = sub(f.tip,f.joint);
    Q left = mul(a.k,dl), right = mul(b.k,dr);
    equal(sub(left,right), force[1]);
    equal(right, force[2]);
    f.stress[0] = mul(left, fraction(1,m.left.area));
    f.stress[1] = mul(right, fraction(1,m.right.area));
    /* Include the applied load at the moving support in compliance. */
    f.objective[COMPLIANCE] = add(mul(force[0],d),
                                  add(mul(force[1],f.joint), mul(force[2],f.tip)));
    f.objective[TRANSLATION] = absq(f.tip);
    f.objective[STRESS] = maxq(absq(f.stress[0]), absq(f.stress[1]));
    oracle(m, a, b, f);
    return f;
}

static Study rebuild(const Snapshot *s)
{
    Study study = {.revision = s->revision, .base = evaluate_model(s->model), .builds = 1};
    for (size_t i = 0; i < CAPACITY; ++i) {
        Row *r = &study.rows[i];
        r->edit = s->edits[i];
        Model next = s->model;
        next.left = r->edit.first;
        if (r->edit.id == 'U') {
            /* Removal leaves only the right bar. Unit translation of
             * both free joints has zero extension and is unrestrained. */
            CHECK(next.right.area > 0 && !next.left.area);
            r->status = MECHANISM;
        } else if (!valid(next.left)) {
            r->status = INVALID;
        } else {
            r->field = evaluate_model(next);
            r->added = sub(r->field.mass, study.base.mass);
            r->status = SOLVED;
            ++study.builds;
        }
    }
    CHECK(study.builds == 11 && study.rows[10].status == INVALID &&
          study.rows[11].status == MECHANISM);
    return study;
}

/* Traverse in reverse, inserting into the sorted suffix. A zero or
 * negative benefit stays visible. Only the selected divisor must be
 * positive. Costs, caps and mass changes use the same units per study. */
static Order rank_rows(const Snapshot *s, const Study *study, int objective, int basis)
{
    Order order = {.revision = study->revision};
    for (size_t i = CAPACITY; i-- > 0;) {
        const Row *r = &study->rows[i];
        if (r->status != SOLVED || r->edit.cost > s->cost_cap ||
            sub(r->added,integer(s->mass_cap)).n > 0)
            continue;
        Q divisor = basis == MASS ? r->added : integer(basis == COST ? r->edit.cost : 1);
        if (divisor.n <= 0)
            continue;
        Q gain = sub(study->base.objective[objective], r->field.objective[objective]);
        Score item = {r->edit, gain, mul(gain, inv_pos(divisor))};
        size_t j = 0;
        while (j < order.n) {
            const Score *other = &order.items[j];
            Q diff = sub(item.rate, other->rate);
            if (diff.n > 0 || (!diff.n && item.edit.id < other->edit.id))
                break;
            ++j;
        }
        for (size_t k = order.n; k > j; --k)
            order.items[k] = order.items[k-1];
        order.items[j] = item;
        ++order.n;
    }
    return order;
}

static Order check_orders(const Snapshot *s, const Study *study, int display)
{
    const char *expected[OBJECTIVES][BASES] = {
        {"CTDABLNW", "ABCTW", "ABTDCLNW"},
        {"CDTABLNW", "ABCTW", "ABDTCLNW"},
        {"CNABTLDW", "ABCTW", "NABCTLDW"}
    };
    const char *names[] = {"compliance", "translation", "stress"};
    Order selected = {0};
    for (int obj = 0; obj < OBJECTIVES; ++obj) {
        if (display)
            printf("%s raw,mass,cost", names[obj]);
        for (int basis = 0; basis < BASES; ++basis) {
            Order o = rank_rows(s,study,obj,basis);
            CHECK(o.n == strlen(expected[obj][basis]));
            size_t ties = 0;
            for (size_t i = 0; i < o.n; ++i) {
                CHECK(o.items[i].edit.id == expected[obj][basis][i]);
                if (i && !sub(o.items[i].rate, o.items[i-1].rate).n) {
                    CHECK(o.items[i-1].edit.id == 'A' && o.items[i].edit.id == 'B');
                    ++ties;
                }
            }
            CHECK(ties == 1 && o.items[o.n-1].gain.n < 0);
            if (display) {
                putchar(' ');
                for (size_t i = 0; i < o.n; ++i)
                    putchar(o.items[i].edit.id);
            }
            if (basis == MASS && obj == COMPLIANCE)
                selected = o;
        }
        if (display)
            puts(" tie=A,B");
    }
    return selected;
}

static int accept_best(Snapshot *s, const Order *order, Field *fresh)
{
    if (order->revision != s->revision || !order->n || order->items[0].gain.n <= 0)
        return 0;
    Model next = s->model;
    next.left = order->items[0].edit.first;
    *fresh = evaluate_model(next);
    s->model = next;
    ++s->revision;
    ++s->cursor;
    return 1;
}

static void apply_and_check(Snapshot *s, const Order *order)
{
    Field fresh;
    CHECK(accept_best(s, order, &fresh));
    equal(fresh.mass,integer(2));
    equal(fresh.joint,integer(-1));
    equal(fresh.tip,fraction(-5,2));
    equal(fresh.objective[COMPLIANCE], integer(15));
    equal(fresh.objective[STRESS],fraction(1,5));
    equal(order->items[0].gain,fraction(21,2));
    CHECK(!accept_best(s,order,&fresh));
    CHECK(s->revision == 8 && s->cursor == 6 && s->model.left.area == 40);
    equal(s->model.left.nu, fraction(3,10));
}

int main(void)
{
    begin();
    Snapshot live = recipe;
    Snapshot saved;
    {
        Study study = rebuild(&live);
        Order order = check_orders(&live,&study,1);
        equal(study.base.mass, integer(1));
        equal(study.base.objective[COMPLIANCE], fraction(51,2));
        /* With no mass increase allowed and a unit cost ceiling,
         * N is eligible at zero gain. A positive winner is required. */
        Snapshot tight = live;
        tight.mass_cap = 0;
        tight.cost_cap = 1;
        Order neutral = rank_rows(&tight,&study,COMPLIANCE,RAW);
        Field unused;
        CHECK(neutral.n == 1 && !neutral.items[0].gain.n && !accept_best(&tight,&neutral,&unused));
        CHECK(tight.revision == live.revision && tight.cursor == live.cursor);
        /* The checkpoint stores canonical records and the fixed T22
         * recipe. All factors and ranking arrays stay outside it. */
        ++live.cursor;
        saved = live;
        apply_and_check(&live,&order);
    }
    Snapshot resumed = saved;
    Study replay = rebuild(&resumed);
    Order rebuilt = check_orders(&resumed,&replay,0);
    apply_and_check(&resumed,&rebuilt);
    CHECK(live.revision == resumed.revision && live.cursor == resumed.cursor);
    puts("T22 G=1000/13 mass=1->2 gravity-share=-1->-2 compliance=51/2->15");
    puts("accepted=A neutral=rejected stale=rejected resume=11-rebuilds revision=8 cursor=6");
    finish();
    return 0;
}
