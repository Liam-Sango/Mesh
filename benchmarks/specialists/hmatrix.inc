/* Two adjacent rank-one blocks. Observe the last coordinate on ones. */
typedef struct {
    size_t n, seed;
    uint32_t one, scale;
    MeshNumberInput u[32], x[32];
    MeshNumericVectorInput inputs[3];
} HmatrixCase;

static ReductionLimit hmatrix_bound(const void *raw, bool dense)
{
    const HmatrixCase *c = raw;
    return (ReductionLimit){dense ? 8 * c->n * c->n : 16 * c->n,
                            sizeof *c + (dense ? 32 * 32 * sizeof(uint64_t) : 0) + 128,
                            sizeof(int64_t)};
}

static MeshApiStatus hmatrix_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const HmatrixCase *c = raw;
    const ReductionLimit needed = hmatrix_bound(c, dense);
    if (cap.work < needed.work || cap.bytes < needed.bytes || cap.output < needed.output)
        return MESH_BUDGET;
    uint64_t answer = 0;
    if (dense) {
        volatile uint64_t matrix[32 * 32];
        for (size_t i = 0; i < c->n; ++i)
            for (size_t j = 0; j < c->n; ++j)
                matrix[i * c->n + j] = (uint64_t)*c->u[i].numerator.limbs *
                                       *c->x[j % (c->n / 2)].numerator.limbs;
        for (size_t j = 0; j < c->n; ++j)
            answer += matrix[(c->n - 1) * c->n + j] * *c->x[j].numerator.limbs;
    } else {
        for (size_t start = 0; start < c->n; start += c->n / 2) {
            uint64_t dot = 0;
            for (size_t j = 0; j < c->n / 2; ++j)
                dot += (uint64_t)*c->x[j].numerator.limbs * *c->x[start + j].numerator.limbs;
            answer += dot * *c->u[c->n - 1].numerator.limbs;
        }
    }
    if (answer != c->n * c->seed)
        exit(2);
    return MESH_OK;
}

static ReductionTrial hmatrix_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const HmatrixCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *args[3] = {0}, *leaf = NULL, *matrix = NULL, *y = NULL, *result = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    const MeshAttr rank = {"rank", MESH_ATTR_U64, {.u64 = 1}};
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = c->n - 1}};
    for (size_t i = 0; i < 3 && t.status == MESH_OK; ++i) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", c->inputs + i, sizeof c->inputs[i], args + i);
    }
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S82.hmatrix.factor.v1" : NULL, "hmatrix.factor",
                              args[0], args[1], &rank, &leaf);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S82.hmatrix.hstack.v1" : NULL, "hmatrix.hstack",
                              leaf, leaf, NULL, &matrix);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S82.hmatrix.matvec.v1" : NULL, "hmatrix.matvec",
                              matrix, args[2], NULL, &y);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "mesh.vector.entry.v1" : NULL, "vector.entry",
                              y, NULL, &index, &result);
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result, &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != c->seed * c->n : answer != INT64_MIN)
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
        mesh_value_release(y);
        mesh_value_release(matrix);
        mesh_value_release(leaf);
        for (size_t i = 0; i < 3; ++i)
            mesh_value_release(args[i]);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void run_s82(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 8; n <= 32; n *= 2) {
            HmatrixCase c = {.n = n, .seed = seed, .one = 1, .scale = (uint32_t)seed};
            for (size_t i = 0; i < n; ++i) {
                c.u[i] = reduction_number(&c.scale);
                c.x[i] = reduction_number(&c.one);
            }
            c.inputs[0] = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c.u};
            c.inputs[1] = (MeshNumericVectorInput){MESH_DOMAIN_Q, n / 2, NULL, c.x};
            c.inputs[2] = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c.x};
            const ScalarObservation job = {&c, "S82.hmatrix.matvec.v1", n, seed, n * seed,
                                           hmatrix_bound, hmatrix_reference, hmatrix_trial};
            measure_observation(&job);
        }
}
