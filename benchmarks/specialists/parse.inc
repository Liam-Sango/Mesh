/* S -> SS | a | b | b. Each b doubles the number of derivations. */
typedef struct {
    size_t n, answer;
    uint32_t one, two;
    MeshNumberInput rows[20], tokens[8];
    MeshNumericVectorInput grammar, word;
} ParseCase;

static ReductionLimit parse_bound(const void *raw, bool dense)
{
    const ParseCase *c = raw;
    const size_t trees = (size_t)1 << (2 * c->n - 1);
    return (ReductionLimit){dense ? 32 * c->n * trees : 16 * c->n,
                            sizeof *c + 128, sizeof(int64_t)};
}

static MeshApiStatus parse_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const ParseCase *c = raw;
    const ReductionLimit need = parse_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    size_t count = 0;
    if (dense) {
        /* Enumerate preorder strings of internal-node and leaf bits.
         * A tree fills its last vacant child slot on the final bit. */
        const size_t nodes = 2 * c->n - 1;
        for (size_t mask = 0; mask < ((size_t)1 << nodes); ++mask) {
            size_t slots = 1, i = 0;
            while (slots && i < nodes) {
                if ((mask >> i) & 1)
                    ++slots;
                else
                    --slots;
                ++i;
            }
            if (i == nodes && slots == 0)
                ++count;
        }
    } else {
        count = 1;
        for (size_t i = 1; i < c->n; ++i)
            count = count * (4 * i - 2) / (i + 1);
    }
    for (size_t i = 0; i < c->n; ++i)
        if (c->tokens[i].numerator.sign)
            count *= 2;
    if (count != c->answer)
        exit(2);
    return MESH_OK;
}

static ReductionTrial parse_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const ParseCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *q = NULL, *a = NULL, *result = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    const MeshAttr nonterminals = {"nonterminals", MESH_ATTR_U64, {.u64 = 1}};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", &c->grammar, sizeof c->grammar, &q);
    }
    if (t.status == MESH_OK)
        t.status = mesh_value_import(ctx, "vector.number@1", &c->word, sizeof c->word, &a);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S92.parse.count.v1" : NULL, "parse.count",
                              q, a, &nonterminals, &result);
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result, &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != c->answer : answer != INT64_MIN)
            exit(2);
    }
    if (t.status != MESH_BUDGET)
        CHECK(t.status);
    if (t.status == MESH_OK)
        t.stage = "complete";
    if (ctx) {
        MeshAccounting used = mesh_context_usage(ctx);
        t.work = used.charged_work;
        t.peak = used.peak_bytes;
        if (t.work > cap.work || t.peak > cap.bytes ||
            used.emitted_bytes != (t.status == MESH_OK ? sizeof(int64_t) : 0))
            exit(2);
        mesh_value_release(result);
        mesh_value_release(a);
        mesh_value_release(q);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void run_s92(void)
{
    const size_t shapes[] = {0, 1, 1, 2, 5, 14, 42, 132, 429};
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 2; n <= 8; n *= 2) {
            const size_t b = seed % (n + 1);
            ParseCase c = {.n = n, .answer = shapes[n] << b, .one = 1, .two = 2};
            c.rows[1] = reduction_number(&c.two);
            for (size_t i = 0; i < 4; ++i) {
                if (i)
                    c.rows[5*i+1] = reduction_number(&c.one);
                if (i > 1)
                    c.rows[5*i+2] = reduction_number(&c.one);
                c.rows[5*i+4] = reduction_number(&c.one);
            }
            for (size_t i = 0; i < b; ++i)
                c.tokens[i] = reduction_number(&c.one);
            c.grammar = (MeshNumericVectorInput){MESH_DOMAIN_Q, 20, NULL, c.rows};
            c.word = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c.tokens};
            const ScalarObservation job = {&c, "S92.parse.count.v1", n, seed, c.answer,
                                           parse_bound, parse_reference, parse_trial};
            measure_observation(&job);
        }
}
