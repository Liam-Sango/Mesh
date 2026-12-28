/* End-to-end exact scalar observations. Each trial imports the original
 * descriptors, performs any reduction, then decodes the requested result. */
#include <mesh/formats/symmetry.h>
#include <mesh/formats/lumping.h>
#include <mesh/formats/moments.h>

typedef enum { HIST_SUM, BLOCK_REWARD, NECKLACES, PAIR_COUNT, AFFINE_SECOND } ReductionJob;
typedef struct {
    const char *selector, *pin, *op, *observe_pin, *observe;
} ReductionRoute;

static const ReductionRoute reduction_routes[] = {
    {"histogram@1", "S61.histogram.sum.v1", "histogram.sum", NULL, NULL},
    {"markov.partition@1", "S62.lumping.quotient.v1", "distribution.quotient",
     "S37.markov.expectation.v1", "distribution.expectation"},
    {"group.action@1", "S63.group.orbits.v1", "group.orbits", NULL, NULL},
    {"population@1", "S65.population.factorial.v1", "population.factorial", NULL, NULL},
    {"moments.raw@1", "S91.moments.apply.v1", "moments.apply", "S91.moments.get.v1", "moments.get"}
};

typedef struct {
    ReductionJob job;
    size_t n, seed, length;
    const void *descriptor;
    uint64_t answer;
    MeshAttr attrs[3];
    union {
        struct { MeshHistogramInput table; MeshNumberInput values[9]; uint32_t counts[9]; } hist;
        struct {
            MeshLumpingInput model;
            size_t block[8];
            uint64_t pi[8], matrix[64], den[64], reward[2];
        } chain;
        struct { MeshActionInput group; size_t rows[64]; } action;
        struct { MeshPopulationInput model; uint64_t sizes[2], orders[2]; } pop;
        struct {
            MeshMomentsInput law;
            MeshMomentTransferInput transfer;
            MeshNumberInput raw[12], matrix[16], offset[4];
            uint64_t orders[4];
            uint32_t one, two, shift;
        } affine;
    } data;
} ReductionCase;

static MeshNumberInput reduction_number(const uint32_t *x)
{
    return (MeshNumberInput){.numerator = {1, 1, x}};
}

static void reduction_fixture(ReductionCase *c, ReductionJob job, size_t n, size_t seed)
{
    *c = (ReductionCase){.job = job, .n = n, .seed = seed};
    switch (job) {
    case HIST_SUM:
        for (size_t i = 0; i <= n; ++i) {
            c->data.hist.counts[i] = (uint32_t)(i * i + seed);
            c->data.hist.values[i] = reduction_number(c->data.hist.counts + i);
        }
        c->data.hist.table = (MeshHistogramInput){n, 2, n + 1, c->data.hist.values};
        c->descriptor = &c->data.hist.table;
        c->length = sizeof c->data.hist.table;
        break;
    case BLOCK_REWARD:
        /* A one-step rotation toggles the parity block, regardless of
         * the position inside it. Observe the block reward after seed steps. */
        c->data.chain.pi[0] = 1;
        for (size_t i = 0; i < n * n; ++i)
            c->data.chain.den[i] = 1;
        for (size_t i = 0; i < n; ++i) {
            c->data.chain.block[i] = i % 2;
            c->data.chain.matrix[i * n + (i + 1) % n] = 1;
        }
        c->data.chain.model = (MeshLumpingInput){
            {n, c->data.chain.pi, c->data.chain.den, c->data.chain.matrix, c->data.chain.den},
            2, c->data.chain.block};
        c->data.chain.reward[0] = 1;
        c->data.chain.reward[1] = 2;
        c->attrs[0] = (MeshAttr){"steps", MESH_ATTR_U64, {.u64 = seed}};
        c->attrs[1] = (MeshAttr){"numerators", MESH_ATTR_U64_LIST, {.u64_list = {c->data.chain.reward, 2}}};
        c->attrs[2] = (MeshAttr){"denominators", MESH_ATTR_U64_LIST, {.u64_list = {c->data.chain.den, 2}}};
        c->descriptor = &c->data.chain.model;
        c->length = sizeof c->data.chain.model;
        break;
    case NECKLACES:
        for (size_t i = 0; i < n * n; ++i)
            c->data.action.rows[i] = (i / n + i % n) % n;
        c->data.action.group = (MeshActionInput){MESH_ACTION_COLORINGS, n, n, c->data.action.rows, seed + 1};
        c->descriptor = &c->data.action.group;
        c->length = sizeof c->data.action.group;
        break;
    case PAIR_COUNT:
        c->data.pop.sizes[0] = c->data.pop.sizes[1] = n * seed / 2;
        c->data.pop.model = (MeshPopulationInput){2, n * seed - 1, c->data.pop.sizes};
        c->data.pop.orders[0] = 2;
        c->attrs[0] = (MeshAttr){"orders", MESH_ATTR_U64_LIST, {.u64_list = {c->data.pop.orders, 2}}};
        c->descriptor = &c->data.pop.model;
        c->length = sizeof c->data.pop.model;
        break;
    case AFFINE_SECOND:
        c->data.affine.one = 1;
        c->data.affine.two = 2;
        c->data.affine.shift = (uint32_t)seed;
        for (size_t i = 0; i < n; ++i) {
            c->data.affine.raw[3 * i] = c->data.affine.raw[3 * i + 1] = reduction_number(&c->data.affine.one);
            c->data.affine.raw[3 * i + 2] = reduction_number(&c->data.affine.two);
            c->data.affine.matrix[i] = reduction_number(&c->data.affine.one);
            c->data.affine.matrix[i * n + i] = reduction_number(&c->data.affine.one);
        }
        c->data.affine.offset[0] = reduction_number(&c->data.affine.shift);
        c->data.affine.law = (MeshMomentsInput){n, 2, 3 * n, c->data.affine.raw, true};
        c->data.affine.transfer = (MeshMomentTransferInput){n, 2, c->data.affine.matrix, c->data.affine.offset};
        c->data.affine.orders[0] = 2;
        c->attrs[0] = (MeshAttr){"orders", MESH_ATTR_U64_LIST, {.u64_list = {c->data.affine.orders, n}}};
        c->descriptor = &c->data.affine.law;
        c->length = sizeof c->data.affine.law;
        break;
    }
}

static uint64_t reduction_power(size_t base, size_t exponent)
{
    uint64_t value = 1;
    while (exponent--)
        value *= base;
    return value;
}

/* Explicit references enumerate labelled words, propagate the unreduced
 * chain or enumerate each possible omitted individual. */
static uint64_t reduction_explicit(const ReductionCase *c)
{
    const size_t n = c->n, seed = c->seed;
    uint64_t sum = 0;
    if (c->job == BLOCK_REWARD) {
        uint64_t row[8] = {1};
        for (size_t t = 0; t < seed; ++t) {
            uint64_t next[8] = {0};
            for (size_t i = 0; i < n; ++i)
                for (size_t j = 0; j < n; ++j)
                    next[j] += row[i] * c->data.chain.matrix[i * n + j];
            memcpy(row, next, sizeof row);
        }
        for (size_t i = 0; i < n; ++i)
            sum += row[i] * (1 + i % 2);
        return sum;
    }
    if (c->job == PAIR_COUNT) {
        const size_t total = n * seed;
        for (size_t omit = 0; omit < total; ++omit) {
            size_t x = total / 2 - (omit < total / 2);
            sum += x * (x - 1);
        }
        return sum / total;
    }
    if (c->job == NECKLACES) {
        const size_t base = seed + 1;
        const uint64_t high = reduction_power(base, n - 1);
        for (uint64_t word = 0; word < high * base; ++word) {
            uint64_t rotated = word;
            for (size_t i = 1; i < n; ++i) {
                rotated = rotated / base + high * (rotated % base);
                if (rotated < word) break;
            }
            sum += rotated >= word;
        }
        return sum;
    }
    for (size_t word = 0; word < ((size_t)1 << n); ++word) {
        size_t k = 0;
        for (size_t i = 0; i < n; ++i)
            k += (word >> i) & 1;
        if (c->job == HIST_SUM)
            sum += c->data.hist.counts[n - k];
        else
            sum += (2 * k + seed) * (2 * k + seed);
    }
    return c->job == HIST_SUM ? sum : sum >> n;
}

static uint64_t reduction_specialized(const ReductionCase *c)
{
    const size_t n = c->n, seed = c->seed;
    uint64_t sum = 0;
    switch (c->job) {
    case HIST_SUM: {
        uint64_t row[9] = {1};
        for (size_t i = 1; i <= n; ++i)
            for (size_t j = i; j; --j)
                row[j] += row[j - 1];
        for (size_t i = 0; i <= n; ++i)
            sum += row[i] * c->data.hist.counts[i];
        return sum;
    }
    case BLOCK_REWARD: return 1 + seed % 2;
    case PAIR_COUNT: return (n * seed / 2 - 1) * (n * seed / 2 - 1);
    case AFFINE_SECOND: return n + (n + seed) * (n + seed);
    case NECKLACES:
        for (size_t i = 0; i < n; ++i) {
            size_t a = n, b = i;
            while (b) {
                size_t r = a % b;
                a = b;
                b = r;
            }
            sum += reduction_power(seed + 1, a);
        }
        return sum / n;
    }
    exit(2);
}

static ReductionLimit reduction_bound(const void *data, bool dense)
{
    const ReductionCase *c = data;
    /* Allow 128 work units per inner step. The DP and gcd loops take at
     * most quadratic work. Explicit rotations scan up to n positions per word. */
    size_t n = c->n, visits = n * n + n;
    if (dense) {
        if (c->job == BLOCK_REWARD) visits += c->seed * n * n;
        else if (c->job == PAIR_COUNT) visits += n * c->seed;
        else visits += n * reduction_power(c->job == NECKLACES ? c->seed + 1 : 2, n);
    }
    return (ReductionLimit){sizeof *c + 128 * visits, sizeof *c + 512, sizeof(int64_t)};
}

static MeshApiStatus reduction_reference(const void *data, bool dense, ReductionLimit cap)
{
    const ReductionCase *c = data;
    ReductionLimit bound = reduction_bound(c, dense);
    if (cap.work < bound.work || cap.bytes < bound.bytes || cap.output < bound.output)
        return MESH_BUDGET;
    if ((dense ? reduction_explicit(c) : reduction_specialized(c)) != c->answer)
        exit(2);
    return MESH_OK;
}

static ReductionTrial reduction_trial(const void *data, bool pinned, ReductionLimit cap)
{
    const ReductionCase *c = data;
    const ReductionRoute *r = reduction_routes + c->job;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *transfer = NULL, *result[2] = {NULL};
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, r->selector, c->descriptor, c->length, &model);
        if (t.status == MESH_OK && c->job == AFFINE_SECOND)
            t.status = mesh_value_import(ctx, "moments.transfer@1", &c->data.affine.transfer,
                                         sizeof c->data.affine.transfer, &transfer);
    }
    for (size_t i = 0; i <= (size_t)(r->observe != NULL) && t.status == MESH_OK; ++i) {
        const MeshValue *inputs[] = {i ? result[0] : model, transfer};
        const size_t arity = !i && transfer ? 2 : 1;
        const size_t count = i ? (c->job == BLOCK_REWARD ? 3 : 1) : (c->job == PAIR_COUNT);
        t.stage = i ? r->observe : r->op;
        const MeshRequest request = {t.stage, count ? c->attrs : NULL, count};
        t.status = pinned ? mesh_call_specialist(ctx, i ? r->observe_pin : r->pin, &request,
                                                 inputs, arity, NULL, result + i)
                          : mesh_call(ctx, &request, inputs, arity, NULL, result + i);
        if (t.status != MESH_OK && result[i]) exit(2);
    }
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result[r->observe != NULL], &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != c->answer : answer != INT64_MIN) exit(2);
    }
    if (t.status != MESH_BUDGET) CHECK(t.status);
    if (t.status == MESH_OK) t.stage = "complete";
    if (ctx) {
        MeshAccounting used = mesh_context_usage(ctx);
        t.work = used.charged_work;
        t.peak = used.peak_bytes;
        if (t.work > cap.work || t.peak > cap.bytes ||
            used.emitted_bytes != (t.status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(result[0]);
        mesh_value_release(result[1]);
        mesh_value_release(model);
        mesh_value_release(transfer);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void reduction_case(ReductionJob job, size_t n, size_t seed)
{
    ReductionCase c;
    reduction_fixture(&c, job, n, seed);
    c.answer = reduction_explicit(&c);
    const ScalarObservation observation = {&c, reduction_routes[job].pin, n, seed, c.answer,
                                           reduction_bound, reduction_reference, reduction_trial};
    measure_observation(&observation);
}

static void reduction_sweep(ReductionJob job)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t scale = 2; scale <= 4; ++scale)
            reduction_case(job, job == AFFINE_SECOND ? scale : 2 * scale, seed);
}

static void run_s61(void) { reduction_sweep(HIST_SUM); }
static void run_s62(void) { reduction_sweep(BLOCK_REWARD); }
static void run_s63(void) { reduction_sweep(NECKLACES); }
static void run_s65(void) { reduction_sweep(PAIR_COUNT); }
static void run_s91(void) { reduction_sweep(AFFINE_SECOND); }
