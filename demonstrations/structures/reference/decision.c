/* ST-T22. Two axial bars in series with a prescribed left translation.
 * Positive x points right. Compression has negative signed stress.
 * Each immutable recipe is sufficient to rebuild the study from scratch. */
#include "exact.h"

enum { COMPLIANCE, TRANSLATION, STRESS, OBJECTIVES };
enum { RAW, MASS, COST, BASES };
enum { JOINT, TIP };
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
    int probe;
    Q stations[2];
    unsigned revision, observation_revision;
    int objective, basis;
    unsigned cursor;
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
    Snapshot source;
    Field base;
    Row rows[CAPACITY];
    size_t builds;
} Study;

typedef struct {
    Edit edit;
    Q gain, rate;
} Score;

typedef struct {
    Snapshot source;
    bool valid;
    Score items[CAPACITY];
    size_t n;
} Order;

static bool same_q(Q a, Q b)
{
    return a.n == b.n && a.d == b.d;
}

static void equal(Q a, Q b)
{
    CHECK(same_q(a,b));
}

static bool same_bar(Bar a, Bar b)
{
    return a.modulus == b.modulus && a.area == b.area &&
           a.density == b.density && same_q(a.nu,b.nu);
}

/* Compare canonical fields, including every nonwinning alternative.
 * Saving advances only the cursor. Reordering scores over the same
 * observations may reuse the fields, but invalidates the old order. */
static bool same_study(const Snapshot *a, const Snapshot *b)
{
    const Model *x = &a->model, *y = &b->model;
    if (a->revision != b->revision || a->observation_revision != b->observation_revision ||
        a->probe != b->probe || a->mass_cap != b->mass_cap || a->cost_cap != b->cost_cap ||
        !same_bar(x->left,y->left) || !same_bar(x->right,y->right) ||
        x->length != y->length || x->support != y->support ||
        x->acceleration != y->acceleration || x->end_load != y->end_load ||
        !same_q(x->gravity_weight,y->gravity_weight) || !same_q(x->end_weight,y->end_weight))
        return false;
    for (size_t i = 0; i < COUNT(a->stations); ++i)
        if (!same_q(a->stations[i],b->stations[i]))
            return false;
    for (size_t i = 0; i < CAPACITY; ++i) {
        const Edit *p = &a->edits[i], *q = &b->edits[i];
        if (p->id != q->id || p->cost != q->cost || !same_bar(p->first,q->first))
            return false;
    }
    return true;
}

static bool same_order(const Snapshot *a, const Snapshot *b)
{
    return same_study(a,b) && a->objective == b->objective && a->basis == b->basis;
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
    .mass_cap = 2, .cost_cap = 3, .probe = TIP, .stations = {{0,1},{1,1}},
    .revision = 7, .observation_revision = 1, .objective = COMPLIANCE, .basis = MASS,
    .cursor = 4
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

/* Independent section cuts for gravity weight g and tip load -6.
 * The first force is -(6+gm) kN, the second -6. Recover compliance as rigid work
 * plus force times extension in each bar. No matrix or lift is used. */
static void oracle(Model m, int probe, Element left, Element right, Field f)
{
    Bar b = m.left;
    Q mass = fraction(b.area * b.density, 40);
    Q share = mul(m.gravity_weight,mass);
    Q thrust = add(integer(6), share);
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
          add(sub(integer(3), mul(integer(2), share)), mul(thrust, shortening)));
    equal(f.objective[TRANSLATION], probe == TIP ? add(fraction(1,2), shortening)
                                                 : absq(sub(integer(1),shortening)));
    Q left_peak = mul(thrust, fraction(1, b.area));
    equal(f.objective[STRESS], 20 * left_peak.n < 3 * left_peak.d ? fraction(3,20) : left_peak);
}

/* R03–05. Each fresh job gets its own pattern and factor. Gravity is
 * reassembled before the combination, and the lift is included once. */
static Field evaluate_model(Model m, int probe)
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
    f.objective[TRANSLATION] = absq(probe == TIP ? f.tip : f.joint);
    f.objective[STRESS] = maxq(absq(f.stress[0]), absq(f.stress[1]));
    oracle(m, probe, a, b, f);
    return f;
}

static Study rebuild(const Snapshot *s)
{
    Study study = {.source = *s, .base = evaluate_model(s->model,s->probe), .builds = 1};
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
            r->field = evaluate_model(next,s->probe);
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
static Order rank_rows(const Snapshot *s, const Study *study)
{
    if (!same_study(s,&study->source))
        return (Order){0};
    Order order = {.source = *s, .valid = true};
    int objective = s->objective, basis = s->basis;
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
            Snapshot request = *s;
            request.objective = obj;
            request.basis = basis;
            Order o = rank_rows(&request,study);
            CHECK(o.valid && o.n == strlen(expected[obj][basis]));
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
            if (same_order(s,&request))
                selected = o;
        }
        if (display)
            puts(" tie=A,B");
    }
    return selected;
}

/* IDs in this fixture are nonzero ASCII letters. Search the screened
 * order, not the input recipes. Only the automatic choice needs a gain. */
enum { BEST = 0 };

static int accept_choice(Snapshot *s, const Order *order, char id, Field *fresh)
{
    if (!order->valid || !same_order(s,&order->source) || !order->n)
        return 0;
    size_t index = 0;
    if (id == BEST) {
        if (order->items[0].gain.n <= 0)
            return 0;
    } else {
        while (index < order->n && order->items[index].edit.id != id)
            ++index;
        if (index == order->n)
            return 0;
    }
    Model next = s->model;
    next.left = order->items[index].edit.first;
    *fresh = evaluate_model(next,s->probe);
    s->model = next;
    ++s->revision;
    ++s->cursor;
    return 1;
}

static void reject(Snapshot *s, const Order *order, char id)
{
    Snapshot before = *s;
    Field untouched = {.mass = integer(-1)};
    const MeshAccounting initial = mesh_context_usage(ctx);
    CHECK(!accept_choice(s,order,id,&untouched));
    CHECK(mesh_context_usage(ctx).charged_work == initial.charged_work);
    CHECK(s->cursor == before.cursor && same_order(s,&before));
    equal(untouched.mass,integer(-1));
}

/* The caller mutates only one dependency at a time, keeping both
 * revisions fixed where possible. A stale study cannot be relabelled
 * with the new request to manufacture a current order. */
static void stale(Snapshot *s, const Study *study, const Order *order)
{
    CHECK(s->revision == order->source.revision);
    CHECK(!rank_rows(s,study).valid);
    reject(s,order,BEST);
    reject(s,order,order->items[0].edit.id);
}

/* Branch before saving. B ties A but has a different material.
 * W worsens compliance and remains eligible for a deliberate choice. */
static void named_requests(Snapshot s, const Order *order)
{
    const char excluded[] = {'X','I','U','H','K','N'};
    for (size_t i = 0; i < COUNT(excluded); ++i)
        reject(&s,order,excluded[i]);
    Field fresh;
    Snapshot b = s;
    CHECK(accept_choice(&b,order,'B',&fresh));
    CHECK(b.revision == 8 && b.cursor == 5 && same_bar(b.model.left,s.edits[1].first));
    equal(b.model.left.nu,fraction(1,4));
    equal(fresh.objective[COMPLIANCE],integer(15));
    equal(fresh.tip,fraction(-5,2));
    reject(&b,order,'B');
    CHECK(accept_choice(&s,order,'W',&fresh));
    CHECK(s.revision == 8 && s.cursor == 5 && same_bar(s.model.left,s.edits[3].first));
    equal(fresh.objective[COMPLIANCE],integer(63));
    equal(fresh.tip,fraction(-17,2));
}

static void changed_requests(const Snapshot *live, const Study *study, const Order *order)
{
    CHECK(order->valid && order->n && order->items[0].edit.id == 'A');
    named_requests(*live,order);
    Snapshot s = *live;
    s.mass_cap = 0;
    stale(&s,study,order);
    reject(&s,order,'B');
    s.cost_cap = 1;
    stale(&s,study,order);
    s = *live;
    s.cost_cap = 0;
    stale(&s,study,order);
    s = *live;
    s.probe = JOINT;
    stale(&s,study,order);
    s = *live;
    s.stations[1] = fraction(1,2);
    stale(&s,study,order);
    s = *live;
    ++s.observation_revision;
    stale(&s,study,order);
    s = *live;
    ++s.model.left.modulus;
    stale(&s,study,order);
    s = *live;
    s.model.end_weight = integer(1);
    stale(&s,study,order);
    s = *live;
    s.edits[0].cost = 3;
    stale(&s,study,order);
    s = *live;
    s.edits[0].first.area = 40;
    stale(&s,study,order);
    s = *live;
    s.edits[0].id = 'X';
    stale(&s,study,order);
    s = *live;
    s.edits[0] = live->edits[1];
    s.edits[1] = live->edits[0];
    stale(&s,study,order);
    s = *live;
    s.objective = STRESS;
    CHECK(rank_rows(&s,study).valid);
    reject(&s,order,BEST);
    reject(&s,order,'B');
    s = *live;
    s.basis = RAW;
    CHECK(rank_rows(&s,study).valid);
    reject(&s,order,BEST);
    reject(&s,order,'B');

    /* N alone qualifies. A no longer fits and N cannot improve compliance. */
    s.mass_cap = 0;
    s.cost_cap = 1;
    Study tight = rebuild(&s);
    Order neutral = rank_rows(&s,&tight);
    CHECK(neutral.valid && neutral.n == 1 && neutral.items[0].edit.id == 'N');
    equal(neutral.items[0].gain,integer(0));
    reject(&s,&neutral,BEST);
    reject(&s,&neutral,'A');
    Snapshot n = s;
    Field fresh;
    CHECK(accept_choice(&n,&neutral,'N',&fresh));
    CHECK(n.revision == 8 && n.cursor == 5 && same_bar(n.model.left,s.edits[2].first));
    equal(fresh.objective[COMPLIANCE],fraction(51,2));
    equal(fresh.objective[STRESS],fraction(7,40));
    puts("named=B nu=1/4 W=negative N=zero missing,ineligible,stale=rejected");

    /* At revision 7 the massless L removes all weight. Turning off
     * gravity erases this advantage without changing any stiffness. */
    s.cost_cap = 2;
    s.edits[0].cost = 3;
    Study weighted = rebuild(&s);
    Order winner = rank_rows(&s,&weighted);
    CHECK(winner.valid && winner.n == 2 && winner.items[0].edit.id == 'L');
    CHECK(winner.items[1].edit.id == 'N');
    equal(winner.items[0].gain,fraction(9,2));
    s.model.gravity_weight = integer(0);
    stale(&s,&weighted,&winner);
    Study unloaded = rebuild(&s);
    Order tied = rank_rows(&s,&unloaded);
    equal(unloaded.base.objective[COMPLIANCE],integer(21));
    CHECK(tied.valid && tied.n == 2 && tied.items[0].edit.id == 'L' &&
          tied.items[1].edit.id == 'N');
    equal(tied.items[0].gain,integer(0));
    equal(tied.items[1].gain,integer(0));
    reject(&s,&tied,BEST);
    puts("revision=7 stale-study=rejected caps,recipe,probe,stations,rank=rejected");
    puts("gravity=1->0 L=9/2->0 stale=rejected rebuilt=LN neutral=rejected");
}

static void apply_and_check(Snapshot *s, const Order *order)
{
    Field fresh;
    CHECK(accept_choice(s,order,BEST,&fresh));
    equal(fresh.mass,integer(2));
    equal(fresh.joint,integer(-1));
    equal(fresh.tip,fraction(-5,2));
    equal(fresh.objective[COMPLIANCE], integer(15));
    equal(fresh.objective[STRESS],fraction(1,5));
    equal(order->items[0].gain,fraction(21,2));
    Snapshot revised = order->source;
    revised.revision = s->revision;
    reject(&revised,order,BEST);
    reject(s,order,BEST);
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
        changed_requests(&live,&study,&order);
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
