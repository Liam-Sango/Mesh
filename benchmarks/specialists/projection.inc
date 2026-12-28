/* The first column of I captures just the first entry of the constant signal. */
typedef struct {
    size_t n;
    uint32_t seed, one;
    MeshNumberInput basis[8], data[8];
    MeshNumericVectorInput q, a;
} ProjectionCase;

static ReductionLimit projection_bound(const void *raw, bool dense)
{
    const ProjectionCase *c = raw;
    return (ReductionLimit){dense ? 32 * c->n * c->n : 16 * c->n,
                            sizeof *c + (dense ? 640 : 64), sizeof(int64_t)};
}

static MeshApiStatus projection_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const ProjectionCase *c = raw;
    const ReductionLimit need = projection_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    int64_t energy = 0;
    if (dense) {
        volatile int64_t projector[8][8] = {{0}};
        projector[0][0] = 1;
        for (size_t i = 0; i < c->n; ++i) {
            int64_t diff = c->seed;
            for (size_t j = 0; j < c->n; ++j)
                diff -= projector[i][j] * c->seed;
            energy += diff * diff;
        }
    } else {
        /* Keep the timed closed form observable even under inlining. */
        const volatile int64_t loss = (int64_t)(c->n - 1) * c->seed * c->seed;
        energy = loss;
    }
    if ((uint64_t)energy != (c->n - 1) * c->seed * c->seed)
        exit(2);
    return MESH_OK;
}

static ReductionTrial projection_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const ProjectionCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *q = NULL, *a = NULL, *result = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    const MeshAttr rows = {"rows", MESH_ATTR_U64, {.u64 = c->n}};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", &c->q, sizeof c->q, &q);
    }
    if (t.status == MESH_OK)
        t.status = mesh_value_import(ctx, "vector.number@1", &c->a, sizeof c->a, &a);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S83.projection.residual.v1" : NULL, "projection.residual",
                              q, a, &rows, &result);
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result, &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != (c->n - 1) * c->seed * c->seed : answer != INT64_MIN)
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

static void run_s83(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 2; n <= 8; n *= 2) {
            ProjectionCase c = {.n = n, .seed = (uint32_t)seed, .one = 1};
            c.basis[0] = reduction_number(&c.one);
            for (size_t i = 0; i < n; ++i)
                c.data[i] = reduction_number(&c.seed);
            c.q = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c.basis};
            c.a = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c.data};
            const ScalarObservation job = {&c, "S83.projection.residual.v1", n, seed, (n - 1) * seed * seed,
                                           projection_bound, projection_reference, projection_trial};
            measure_observation(&job);
        }
}
