/* Minimize x'x subject to each x_i >= seed. All rows bind. */
typedef struct {
    size_t n;
    uint32_t seed, one, two, twice;
    MeshNumberInput problem[144], witness[16];
    MeshNumericVectorInput q, a;
} QuadraticCase;

static ReductionLimit quadratic_bound(const void *raw, bool dense)
{
    const QuadraticCase *c = raw;
    return (ReductionLimit){dense ? 32 * c->n * c->n : 16 * c->n,
                            sizeof *c + (dense ? 1024 : 64), sizeof(int64_t)};
}

static MeshApiStatus quadratic_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const QuadraticCase *c = raw;
    const ReductionLimit need = quadratic_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    int64_t energy = 0;
    if (dense) {
        volatile int64_t h[8][8] = {{0}}, x[8] = {0};
        for (size_t i = 0; i < c->n; ++i) {
            h[i][i] = 2;
            x[i] = c->seed;
        }
        for (size_t i = 0; i < c->n; ++i)
            for (size_t j = 0; j < c->n; ++j)
                energy += x[i] * h[i][j] * x[j] / 2;
    } else {
        /* Keep the timed closed form observable even under inlining. */
        const volatile int64_t loss = (int64_t)c->n * c->seed * c->seed;
        energy = loss;
    }
    if ((uint64_t)energy != c->n * c->seed * c->seed)
        exit(2);
    return MESH_OK;
}

static ReductionTrial quadratic_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const QuadraticCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *q = NULL, *a = NULL, *result = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    const MeshAttr variables = {"variables", MESH_ATTR_U64, {.u64 = c->n}};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", &c->q, sizeof c->q, &q);
    }
    if (t.status == MESH_OK)
        t.status = mesh_value_import(ctx, "vector.number@1", &c->a, sizeof c->a, &a);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S88.quadratic.optimality.v1" : NULL, "quadratic.optimality",
                              q, a, &variables, &result);
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result, &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != c->n * c->seed * c->seed : answer != INT64_MIN)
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

static void run_s88(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 2; n <= 8; n *= 2) {
            QuadraticCase c = {.n = n, .seed = (uint32_t)seed, .one = 1};
            c.two = 2;
            c.twice = 2 * c.seed;
            for (size_t i = 0; i < n; ++i) {
                c.problem[i * n + i] = reduction_number(&c.two);
                MeshNumberInput *row = c.problem + (n + i) * (n + 1);
                row[i].numerator = (MeshIntegerInput){-1, 1, &c.one};
                row[n].numerator = (MeshIntegerInput){-1, 1, &c.seed};
                c.witness[i] = reduction_number(&c.seed);
                c.witness[n + i] = reduction_number(&c.twice);
            }
            c.q = (MeshNumericVectorInput){MESH_DOMAIN_Q, 2 * n * (n + 1), NULL, c.problem};
            c.a = (MeshNumericVectorInput){MESH_DOMAIN_Q, 2 * n, NULL, c.witness};
            const ScalarObservation job = {&c, "S88.quadratic.optimality.v1", n, seed, n * seed * seed,
                                           quadratic_bound, quadratic_reference, quadratic_trial};
            measure_observation(&job);
        }
}
