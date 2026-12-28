/* A positive weighted cycle. Observe whether its closing edge survives. */
typedef struct {
    size_t n;
    int64_t answer;
    uint32_t vertex[13], cost[12];
    MeshNumberInput data[25], w[12];
    MeshNumericVectorInput graph, weights;
} MatroidCase;

static ReductionLimit matroid_bound(const void *raw, bool dense)
{
    const MatroidCase *c = raw;
    return (ReductionLimit){dense ? 16 * c->n * ((size_t)1 << c->n) : 8 * c->n,
                            sizeof *c + 128, sizeof(int64_t)};
}

static MeshApiStatus matroid_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const MatroidCase *c = raw;
    const ReductionLimit need = matroid_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    int64_t answer = 0;
    if (dense) {
        /* Each proper subset of a simple cycle is a forest. */
        uint32_t best = 0;
        for (unsigned mask = 0; mask < (1u << c->n) - 1; ++mask) {
            uint32_t value = 0;
            for (size_t j = 0; j < c->n; ++j)
                if (mask & (1u << j))
                    value += c->cost[j];
            if (value > best) {
                best = value;
                answer = (mask >> (c->n - 1)) & 1u;
            }
        }
    } else {
        size_t lightest = 0;
        for (size_t j = 1; j < c->n; ++j)
            if (c->cost[j] < c->cost[lightest])
                lightest = j;
        answer = lightest != c->n - 1;
    }
    if (answer != c->answer)
        exit(2);
    return MESH_OK;
}

static ReductionTrial matroid_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const MatroidCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *v = NULL, *weights = NULL, *result = NULL, *entry = NULL;
    const MeshAttr rank = {"rank", MESH_ATTR_U64, {.u64 = c->n - 1}};
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", &c->graph, sizeof c->graph, &v);
    }
    if (t.status == MESH_OK)
        t.status = mesh_value_import(ctx, "vector.number@1", &c->weights, sizeof c->weights, &weights);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S95.matroid.graphic_independent.v1" : NULL, "matroid.graphic_independent",
                              v, weights, &rank, &result);
    if (t.status == MESH_OK) {
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = c->n - 1}};
        t.status = exact_step(&t, ctx, pinned ? "mesh.vector.entry.v1" : NULL, "vector.entry",
                              result, NULL, &index, &entry);
    }
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, entry, &answer);
        if (t.status == MESH_OK ? answer != c->answer : answer != INT64_MIN)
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
        mesh_value_release(entry);
        mesh_value_release(result);
        mesh_value_release(weights);
        mesh_value_release(v);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void run_s95(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 4; n <= 12; n += 4) {
            MatroidCase c = {.n = n, .answer = seed % 2 == 0};
            for (size_t i = 1; i <= n; ++i)
                c.vertex[i] = (uint32_t)i;
            c.data[0] = reduction_number(c.vertex + n);
            for (size_t i = 0; i < n; ++i) {
                if (i)
                    c.data[2*i+1] = reduction_number(c.vertex + i);
                if (i + 1 < n)
                    c.data[2*i+2] = reduction_number(c.vertex + i + 1);
                c.cost[i] = (uint32_t)(1 + (i + seed % 2) % n);
                c.w[i] = reduction_number(c.cost + i);
            }
            c.graph = (MeshNumericVectorInput){MESH_DOMAIN_Q, 2*n+1, NULL, c.data};
            c.weights = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c.w};
            const ScalarObservation job = {&c, "S95.matroid.graphic_independent.v1", n, seed,
                                           (uint64_t)c.answer, matroid_bound, matroid_reference,
                                           matroid_trial};
            measure_observation(&job);
        }
}
