/* A live, non-normalized factor graph. State order belongs to the
 * current model. A retained likelihood belongs to the named state. */
#include "check.h"
#include <string.h>

enum { STATES = 3, SCALE = 6 };
typedef struct {
    uint64_t axis;
    size_t arity;
    const char *labels[STATES];
    uint32_t weight[STATES]; /* thirds */
} Stock;

typedef struct {
    Stock model;
    uint32_t soft[STATES]; /* halves */
    unsigned base, revision;
    MeshValue *messages;
} Session;

/* These one-bag models have separate base, evidence and event jobs.
 * All mass exports clear to integer sixths without rounding. */
static MeshValue *solve(const Stock *s, const uint32_t *soft, const uint32_t *mask)
{
    start(1, false);
    job.labels[0] = s->axis;
    job.arity[0] = s->arity;
    job.input.bag_count = 1;
    job.bags[0] = (MeshInferenceBag){0, 1, job.pos};
    factor(0, 1, job.pos, s->weight, 3);
    if (soft)
        factor(0, 1, job.pos, soft, 2);
    if (mask)
        factor(0, 1, job.pos, mask, 1);
    return prepare(STATES);
}

static bool prepare_session(Session *s)
{
    MeshValue *base = solve(&s->model, NULL, NULL);
    s->base = mass_units(base, SCALE);
    mesh_value_release(base);
    if (!s->base)
        return false;
    s->messages = solve(&s->model, s->soft, NULL);
    return true;
}

/* Match external names before staging new messages. With equal arity,
 * consuming each source index at most once also guarantees completeness. */
static bool edit(Session *live, Stock model)
{
    if (model.axis != live->model.axis || model.arity != live->model.arity)
        return false;
    Session next = {.model = model, .revision = live->revision + 1};
    bool used[STATES] = {false};
    for (size_t i = 0; i < model.arity; ++i) {
        size_t j = 0;
        while (j < live->model.arity && strcmp(model.labels[i], live->model.labels[j]))
            ++j;
        if (j == live->model.arity || used[j])
            return false;
        used[j] = true;
        next.soft[i] = live->soft[j];
    }
    if (!prepare_session(&next))
        return false;
    mesh_value_release(live->messages);
    *live = next;
    return true;
}

static void reject_change(Session *live, Stock bad)
{
    const Session before = *live;
    const size_t bytes = mesh_context_usage(ctx).live_bytes;
    REQUIRE(!edit(live, bad));
    REQUIRE(live->messages == before.messages && live->revision == before.revision);
    REQUIRE(live->base == before.base && live->model.axis == before.model.axis);
    REQUIRE(live->model.arity == before.model.arity && mesh_context_usage(ctx).live_bytes == bytes);
    for (size_t i = 0; i < STATES; ++i) {
        REQUIRE(!strcmp(live->model.labels[i], before.model.labels[i]));
        REQUIRE(live->model.weight[i] == before.model.weight[i] && live->soft[i] == before.soft[i]);
    }
}

static void report(const Session *s, const char *step, const unsigned expected[STATES])
{
    const unsigned evidence = mass_units(s->messages, SCALE);
    char rows[STATES][64], base[64], mass[64], ratio[64], probability[64];
    fraction(base, s->base, SCALE);
    fraction(mass, evidence, SCALE);
    fraction(ratio, evidence, s->base);
    REQUIRE(!strcmp(base, "10/3") && !strcmp(mass, "29/6") && !strcmp(ratio, "29/20"));

    /* R07 is unnormalized. Check every slot against the independently
     * multiplied vector in the expected order, then solve an allowed set. */
    marginal(s->messages, 0, STATES, rows);
    uint32_t mask[STATES];
    for (size_t i = 0; i < STATES; ++i) {
        REQUIRE(units(rows[i], SCALE) == expected[i]);
        mask[i] = !strcmp(s->model.labels[i], "low") || !strcmp(s->model.labels[i], "high");
    }
    MeshValue *test = solve(&s->model, s->soft, mask);
    const unsigned event = mass_units(test, SCALE);
    mesh_value_release(test);
    REQUIRE(event == 17 && evidence > 0);
    fraction(probability, event, evidence);
    REQUIRE(!strcmp(probability, "17/29") && mass_units(s->messages, SCALE) == evidence);
    printf("%s revision=%u base=%s live=%s ratio=%s rows=%s,%s,%s low-or-high=%s\n",
           step, s->revision, base, mass, ratio, rows[0], rows[1], rows[2], probability);
}

void migration_cases(void)
{
    Session live = {.model = {701, STATES, {"low", "ok", "high"}, {2, 3, 5}},
                    .soft = {1, 4, 3}};
    REQUIRE(prepare_session(&live));
    report(&live, "initial", (unsigned[]){2, 12, 15});
    const Stock revised = {701, STATES, {"high", "low", "ok"}, {5, 2, 3}};
    const unsigned ordered[] = {15, 2, 12};
    REQUIRE(edit(&live, revised));
    REQUIRE(live.soft[0] == 3 && live.soft[1] == 1 && live.soft[2] == 4);
    report(&live, "reordered", ordered);

    /* No invalid change may replace the last committed handle or cursor.
     * The final rejection occurs after a real R06 base-mass calculation. */
    Stock bad = revised;
    bad.labels[2] = "missing";
    reject_change(&live, bad);
    bad.labels[2] = "high";
    reject_change(&live, bad);
    bad = revised;
    bad.arity = 2;
    reject_change(&live, bad);
    bad = revised;
    bad.axis = 702;
    reject_change(&live, bad);
    bad = revised;
    memset(bad.weight, 0, sizeof bad.weight);
    reject_change(&live, bad);
    REQUIRE(live.revision == 1);
    report(&live, "rollback", ordered);

    /* A zero likelihood gives a valid ratio of zero, with no posterior. */
    MeshValue *impossible = solve(&live.model, (uint32_t[]){0, 0, 0}, NULL);
    char ratio[64];
    const unsigned zero = mass_units(impossible, SCALE);
    fraction(ratio, zero, live.base);
    REQUIRE(zero == 0 && !strcmp(ratio, "0"));
    mesh_value_release(impossible);
    mesh_value_release(live.messages);
    printf("rejected=missing,duplicate,arity,axis,zero-base impossible-ratio=%s\n", ratio);
}
