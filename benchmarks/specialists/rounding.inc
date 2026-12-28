/* Rank-one approximation loss of a diagonal n by n train. */
typedef struct {
    size_t n;
    uint32_t seed, large, square;
    uint64_t ids[2], dims[2], ranks[3];
    MeshNumberInput cells[32], tolerance;
    MeshTtInput input;
} RoundingCase;

static ReductionLimit rounding_bound(const void *raw, bool dense)
{
    const RoundingCase *c = raw;
    return (ReductionLimit){dense ? 48 * c->n * c->n : 48,
                            sizeof *c + (dense ? 64 * sizeof(int64_t) : 0) + 128, sizeof(int64_t)};
}

static MeshApiStatus rounding_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const RoundingCase *c = raw;
    const ReductionLimit need = rounding_bound(c, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    int64_t loss = 0;
    if (dense) {
        volatile int64_t a[64];
        for (size_t i = 0; i < c->n; ++i)
            for (size_t j = 0; j < c->n; ++j)
                a[i * c->n + j] = i != j ? 0 : i == 0 ? c->large : i == 1 ? c->seed : 0;
        for (size_t i = 1; i < c->n * c->n; ++i) {
            int64_t x = a[i];
            loss += x * x;
        }
    } else {
        int64_t tail = c->seed < c->large ? c->seed : c->large;
        loss = tail * tail;
    }
    if (loss != c->square)
        exit(2);
    return MESH_OK;
}

static ReductionTrial rounding_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const RoundingCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *tol = NULL, *p = NULL, *result = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    const MeshAttr rank = {"rank", MESH_ATTR_U64, {.u64 = 1}};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "function.tt@1", &c->input, sizeof c->input, &a);
    }
    if (t.status == MESH_OK)
        t.status = mesh_value_import(ctx, "scalar.rational@1", &c->tolerance, sizeof c->tolerance, &tol);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S81.rounding.compress.v1" : NULL,
                              "rounding.compress", a, tol, &rank, &p);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S81.rounding.error.v1" : NULL,
                              "rounding.error", p, NULL, NULL, &result);
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result, &answer);
        if (t.status == MESH_OK ? answer != c->square : answer != INT64_MIN)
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
        mesh_value_release(p);
        mesh_value_release(tol);
        mesh_value_release(a);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void run_s81(void)
{
    const uint32_t one = 1;
    for (uint32_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 2; n <= 8; n *= 2) {
            RoundingCase c = {.n = n, .seed = seed, .large = 2 * seed, .square = seed * seed,
                              .ids = {1, 2}, .dims = {n, n}, .ranks = {1, 2, 1}};
            c.cells[0] = c.cells[3] = reduction_number(&one);
            c.cells[2 * n] = reduction_number(&c.large);
            c.cells[3 * n + 1] = reduction_number(&c.seed);
            c.tolerance = reduction_number(&c.square);
            c.input = (MeshTtInput){MESH_DOMAIN_Q, c.ids, c.dims, c.ranks, 2, c.cells, 4 * n};
            const ScalarObservation job = {&c, "S81.rounding.error.v1", n, seed, c.square,
                                           rounding_bound, rounding_reference, rounding_trial};
            measure_observation(&job);
        }
}
