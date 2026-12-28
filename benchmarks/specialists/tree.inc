/* A binary comb with unit leaf and binary tensors. Half the assignments
 * have root state zero and get the seed factor. */
typedef struct {
    size_t n;
    uint32_t seed, one, two;
    MeshNumberInput data[14], nodes[15];
    MeshNumericVectorInput automaton, tree;
} TreeCase;

static ReductionLimit tree_bound(const void *raw, bool dense)
{
    const TreeCase *c = raw;
    return (ReductionLimit){dense ? (size_t)4 << c->n : 4, sizeof *c + 64, sizeof(int64_t)};
}

static MeshApiStatus tree_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const TreeCase *c = raw;
    const ReductionLimit need = tree_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    volatile uint64_t answer = 0;
    if (dense) {
        for (size_t run = 0; run < (size_t)1 << c->n; ++run)
            answer += *c->data[run >> (c->n - 1)].numerator.limbs;
    } else
        answer = (uint64_t)(c->seed + 1) << (c->n - 1);
    if (answer != (uint64_t)(c->seed + 1) << (c->n - 1))
        exit(2);
    return MESH_OK;
}

static ReductionTrial tree_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const TreeCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *tree = NULL, *result = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    const MeshAttr states = {"states", MESH_ATTR_U64, {.u64 = 2}};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", &c->automaton, sizeof c->automaton, &a);
    }
    if (t.status == MESH_OK)
        t.status = mesh_value_import(ctx, "vector.number@1", &c->tree, sizeof c->tree, &tree);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S93.tree.weight.v1" : NULL, "tree.weight",
                              a, tree, &states, &result);
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result, &answer);
        if (t.status == MESH_OK ? answer != (int64_t)(c->seed + 1) << (c->n - 1) : answer != INT64_MIN)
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
        mesh_value_release(tree);
        mesh_value_release(a);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void run_s93(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 3; n <= 15; n = 2 * n + 1) {
            TreeCase c = {.n = n, .seed = (uint32_t)seed, .one = 1, .two = 2};
            c.data[0] = reduction_number(&c.seed);
            for (size_t i = 1; i < 14; ++i)
                if (i != 2)
                    c.data[i] = reduction_number(i == 5 ? &c.two : &c.one);
            for (size_t i = 2; i < n; i += 2)
                c.nodes[i] = reduction_number(&c.one);
            c.automaton = (MeshNumericVectorInput){MESH_DOMAIN_Q, 14, NULL, c.data};
            c.tree = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c.nodes};
            const ScalarObservation job = {&c, "S93.tree.weight.v1", n, seed,
                                           (uint64_t)(seed + 1) << (n - 1),
                                           tree_bound, tree_reference, tree_trial};
            measure_observation(&job);
        }
}
