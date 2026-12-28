#include <mesh/formats/lumping.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QUOTIENT "S62.lumping.quotient.v1"
#define REWARDS "S62.lumping.rewards.v1"

static const MeshRequest quotient = {.operation_id = "distribution.quotient"};
static const uint64_t initial[] = {3, 2, 1, 0}, den[] = {6, 6, 6, 6};
static const uint64_t transition[] = {1, 1, 3, 1, 0, 3, 1, 2, 4, 0, 0, 2, 1, 5, 0, 0};
static const uint64_t td[] = {6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6};
static const size_t block[] = {1, 0, 1, 0};
static const MeshLumpingInput model = {{4, initial, den, transition, td}, 2, block};
static const uint64_t num[] = {6, 5, 3, 10}, rd[] = {4, 3, 2, 6}, neg[] = {1, 0, 1, 0};
#define LIST(key, array, n) {key, MESH_ATTR_U64_LIST, {.u64_list = {array, n}}}
static const MeshAttr reward_attrs[] = {LIST("numerators", num, 4), LIST("denominators", rd, 4),
                                        LIST("negative", neg, 4)};
static const MeshRequest rewards = {"distribution.lump_rewards", reward_attrs, 3};

static MeshValue *call(MeshContext *ctx, const MeshValue *in, const char *pin, const MeshRequest *req)
{
    MeshValue *v = NULL;
    MeshApiStatus s = pin ? mesh_call_specialist(ctx, pin, req, &in, 1, NULL, &v)
                          : mesh_call(ctx, req, &in, 1, NULL, &v);
    if (s != MESH_OK)
        fprintf(stderr, "%s %s %s\n", req->operation_id, mesh_status_string(s), mesh_context_diagnostic(ctx).message);
    assert(s == MESH_OK && v);
    return v;
}

static MeshValue *partition(MeshContext *ctx, const MeshLumpingInput *x)
{
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "markov.partition@1", x, sizeof *x, &v) == MESH_OK);
    return v;
}

static void fraction(MeshContext *ctx, MeshValue *value, int64_t a, int64_t b)
{
    int64_t x = a < 0 ? -a : a, y = b;
    while (y) {
        int64_t r = x % y;
        x = y;
        y = r;
    }
    char expected[64];
    if (x == b)
        snprintf(expected, sizeof expected, "%" PRId64, a / x);
    else
        snprintf(expected, sizeof expected, "%" PRId64 "/%" PRId64, a / x, b / x);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(!strcmp(blob.data, expected));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(value);
}

static void entry(MeshContext *ctx, MeshValue *v, size_t i, int64_t a, int64_t b)
{
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
    const MeshRequest request = {"vector.entry", &index, 1};
    fraction(ctx, call(ctx, v, NULL, &request), a, b);
}

static void compare(MeshContext *ctx)
{
    uint64_t table[16];
    size_t labels[4];
    memcpy(table, transition, sizeof table);
    memcpy(labels, block, sizeof labels);
    MeshLumpingInput x = model;
    x.chain.transition_numerators = table;
    x.block = labels;
    MeshValue *input = partition(ctx, &x), *full = NULL;
    assert(mesh_value_import(ctx, "distribution.markov@1", &x.chain, sizeof x.chain, &full) == MESH_OK);
    memset(table, 0, sizeof table);
    memset(labels, 0, sizeof labels);
    const char *pins[] = {QUOTIENT, "S62", NULL};
    for (size_t mode = 0; mode < 3; ++mode) {
        MeshValue *q = call(ctx, input, pins[mode], &quotient);
        MeshValue *r = call(ctx, input, mode ? pins[mode] : REWARDS, &rewards);
        MeshValueInfo info;
        assert(mesh_value_describe(q, &info) == MESH_OK && !strcmp(info.format_id, "distribution.markov@1") &&
               info.domain == MESH_DOMAIN_Q && info.terms_upper == 6);
        assert(mesh_value_describe(r, &info) == MESH_OK && info.domain == MESH_DOMAIN_Q &&
               info.logical_axis_count == 2);
        entry(ctx, r, 0, 5, 3);
        entry(ctx, r, 1, -3, 2);
        mesh_value_release(r);

        /* Integer path weights with common denominator 6^(steps+1). */
        int64_t mass[] = {3, 2, 1, 0}, scale = 6;
        for (size_t t = 0; t <= 12; ++t) {
            if (t < 4 || t == 12) {
                const MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = t}};
                const MeshRequest evolve = {"distribution.evolve", &steps, 1};
                MeshValue *a = call(ctx, full, NULL, &evolve), *b = call(ctx, q, NULL, &evolve);
                for (size_t i = 0; i < 4; ++i)
                    entry(ctx, a, i, mass[i], scale);
                const int64_t low = mass[1] + mass[3], high = mass[0] + mass[2];
                entry(ctx, b, 0, low, scale);
                entry(ctx, b, 1, high, scale);
                mesh_value_release(a);
                mesh_value_release(b);
                const uint64_t qn[] = {5, 3}, qd[] = {3, 2}, qs[] = {0, 1};
                const MeshAttr fa[] = {steps, reward_attrs[0], reward_attrs[1], reward_attrs[2]};
                const MeshAttr qa[] = {steps, LIST("numerators", qn, 2), LIST("denominators", qd, 2),
                                       LIST("negative", qs, 2)};
                const MeshRequest ef = {"distribution.expectation", fa, 4};
                const MeshRequest eq = {"distribution.expectation", qa, 4};
                fraction(ctx, call(ctx, full, NULL, &ef), 10 * low - 9 * high, 6 * scale);
                fraction(ctx, call(ctx, q, NULL, &eq), 10 * low - 9 * high, 6 * scale);
            }
            int64_t next[4] = {0};
            for (size_t i = 0; i < 4; ++i)
                for (size_t j = 0; j < 4; ++j)
                    next[j] += mass[i] * (int64_t)transition[4 * i + j];
            memcpy(mass, next, sizeof next);
            scale *= 6;
        }
        mesh_value_release(q);
    }
    mesh_value_release(full);
    mesh_value_release(input);
    printf("registration_oracle " QUOTIENT " inputs=4 domain=4 case=full-row-evolution checks=10\n");
    printf("registration_oracle " REWARDS " inputs=4 domain=4 case=signed-block-rewards checks=2\n");
}

static void reject(MeshContext *ctx, MeshValue *input, const char *pin, const MeshRequest *req)
{
    MeshValue *out = input;
    const MeshValue *in = input;
    MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_call_specialist(ctx, pin, req, &in, 1, NULL, &out) == MESH_INVALID);
    assert(out == input && mesh_context_usage(ctx).live_bytes == before.live_bytes &&
           mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
}

static void invalid(MeshContext *ctx)
{
    MeshValue *good = partition(ctx, &model);
    uint64_t table[16];
    memcpy(table, transition, sizeof table);
    table[12] = 2;
    table[13] = 4;
    MeshLumpingInput x = model;
    x.chain.transition_numerators = table;
    MeshValue *bad = partition(ctx, &x);
    reject(ctx, bad, QUOTIENT, &quotient);
    reject(ctx, bad, REWARDS, &rewards);
    uint64_t signs[] = {1, 0, 0, 0};
    MeshAttr attrs[] = {reward_attrs[0], reward_attrs[1], LIST("negative", signs, 4)};
    MeshRequest r = {"distribution.lump_rewards", attrs, 3};
    reject(ctx, good, REWARDS, &r);
    signs[2] = 2;
    reject(ctx, good, REWARDS, &r);
    r.attr_count = 2;
    attrs[1].as.u64_list.data = signs;
    reject(ctx, good, REWARDS, &r);
    attrs[1].as.u64_list.length = 3;
    reject(ctx, good, REWARDS, &r);

    /* Recheck the matrix at execution, even on a matching plan signature. */
    MeshGraph *graph = NULL;
    MeshNodeId node, chain, state;
    MeshPlan *plan = NULL;
    const MeshValue *arg = good;
    const MeshAttr step = {"steps", MESH_ATTR_U64, {.u64 = 1}};
    const MeshRequest evolve = {"distribution.evolve", &step, 1};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &node) == MESH_OK);
    assert(mesh_graph_add(graph, &quotient, &node, 1, &chain) == MESH_OK);
    assert(mesh_graph_add(graph, &evolve, &chain, 1, &state) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &state, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, &arg, 1, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);
    MeshValue *out = NULL;
    assert(mesh_plan_run(ctx, plan, &arg, 1, &out, 1) == MESH_OK);
    entry(ctx, out, 0, 18, 36);
    mesh_value_release(out);
    out = good;
    arg = bad;
    const size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_plan_run(ctx, plan, &arg, 1, &out, 1) == MESH_INVALID);
    assert(out == good && mesh_context_usage(ctx).live_bytes == live);
    mesh_plan_release(plan);
    mesh_value_release(bad);

    /* A difference below binary64 precision must still fail, even if
     * the offending state is unreachable from the initial distribution. */
    const uint64_t d = UINT64_C(1) << 60, h = d / 2;
    const uint64_t at[] = {h, h, 0, h, h, 0, h + 1, h - 1, 0};
    const uint64_t dt[] = {d, d, d, d, d, d, d, d, d};
    const uint64_t start[] = {1, 0, 0}, unit[] = {1, 1, 1};
    const size_t labels[] = {0, 1, 0};
    const MeshLumpingInput near = {{3, start, unit, at, dt}, 2, labels};
    MeshValue *nearby = partition(ctx, &near);
    reject(ctx, nearby, QUOTIENT, &quotient);
    mesh_value_release(nearby);

    table[13] = 5;
    for (size_t i = 0; i < 5; ++i) {
        if (i == 1) { x = model; x.blocks = 0; }
        if (i == 2) x.blocks = 3;
        if (i == 3) x.blocks = 1;
        if (i == 4) x.chain.states = SIZE_MAX;
        const size_t before = mesh_context_usage(ctx).live_bytes;
        assert(mesh_value_import(ctx, "markov.partition@1", &x, sizeof x, &out) ==
               (i == 4 ? MESH_RANGE : MESH_INVALID));
        assert(out == good && mesh_context_usage(ctx).live_bytes == before);
    }
    mesh_value_release(good);
}

typedef struct { size_t calls, fail; } Fault;
static void *resize(void *user, void *p, size_t bytes)
{
    Fault *f = user;
    return ++f->calls == f->fail ? NULL : realloc(p, bytes);
}
static void *allocate(void *user, size_t bytes) { return resize(user, NULL, bytes); }
static void release(void *user, void *p) { (void)user; free(p); }

/* Each pair sums to 1/2. The two odd-labelled states together have
 * probability (x+y)/(2xy), whose reduced denominator exceeds uint64_t. */
static void wide(MeshContext *ctx)
{
    const uint64_t x = UINT64_C(1) << 33, y = x - 1;
    const uint64_t a[] = {1, x - 1, 1, y - 1}, b[] = {2 * x, 2 * x, 2 * y, 2 * y};
    const MeshLumpingInput data = {{4, a, b, transition, td}, 2, block};
    MeshValue *input = partition(ctx, &data);
    MeshValue *q = call(ctx, input, QUOTIENT, &quotient);
    mesh_value_release(input);
    const MeshAttr step = {"steps", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest evolve = {"distribution.evolve", &step, 1};
    MeshValue *v = call(ctx, q, NULL, &evolve);
    mesh_value_release(q);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 1}};
    const MeshRequest get = {"vector.entry", &index, 1};
    MeshValue *a1 = call(ctx, v, NULL, &get);
    mesh_value_release(v);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, a1, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(!strcmp(blob.data, "17179869183/147573952572496543744"));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(a1);
}

static size_t trial(size_t fail, size_t cap)
{
    MeshConfig cfg = mesh_config_default();
    Fault f = {0};
    cfg.allocator = (MeshAllocator){&f, allocate, resize, release};
    cfg.budget.max_coefficient_bits = cap;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    size_t baseline = mesh_context_usage(ctx).live_bytes;
    f = (Fault){0, fail};
    MeshValue *v = NULL, *a = NULL, *b = NULL;
    MeshApiStatus s = mesh_value_import(ctx, "markov.partition@1", &model, sizeof model, &v);
    const MeshValue *arg = v;
    if (s == MESH_OK)
        s = mesh_call_specialist(ctx, QUOTIENT, &quotient, &arg, 1, NULL, &a);
    if (s == MESH_OK)
        s = mesh_call_specialist(ctx, REWARDS, &rewards, &arg, 1, NULL, &b);
    assert(s == (fail ? MESH_NOMEM : cap == 64 ? MESH_OK : MESH_BUDGET));
    if (s != MESH_OK)
        assert(!b);
    mesh_value_release(b);
    mesh_value_release(a);
    mesh_value_release(v);
    assert(mesh_context_usage(ctx).live_bytes == baseline);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return f.calls;
}

int main(void)
{
    MeshContext *ctx = NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    compare(ctx);
    invalid(ctx);
    wide(ctx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    trial(0, 63);
    const size_t allocations = trial(0, 64);
    for (size_t i = 1; i <= allocations; ++i)
        trial(i, 64);
    return 0;
}
