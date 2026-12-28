/* Read sample zero from three nonzero unnormalized coefficients. */
typedef struct {
    size_t n, seed;
    uint64_t labels[3];
    uint32_t values[3];
    MeshNumberInput numbers[3];
    MeshNumericVectorInput input;
} HaarCase;

static ReductionLimit haar_bound(const void *raw, bool dense)
{
    const HaarCase *c = raw;
    return (ReductionLimit){dense ? 48 * c->n : 48,
                            sizeof *c + (dense ? 2 * 32 * sizeof(int64_t) : 0) + 128, sizeof(int64_t)};
}

static MeshApiStatus haar_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const HaarCase *c = raw;
    const ReductionLimit needed = haar_bound(c, dense);
    if (cap.work < needed.work || cap.bytes < needed.bytes || cap.output < needed.output)
        return MESH_BUDGET;
    int64_t value;
    if (dense) {
        /* Synthesize all leaves. Volatile stores keep the materialization
         * observable even though only one sample is returned. */
        volatile int64_t tree[64] = {0};
        tree[1] = c->values[0];
        for (size_t j = 1; j < c->n; ++j) {
            int64_t detail = j == c->labels[1] ? c->values[1]
                             : j == c->labels[2] ? c->values[2] : 0;
            tree[2 * j] = (tree[j] + detail) / 2;
            tree[2 * j + 1] = (tree[j] - detail) / 2;
        }
        value = tree[c->n];
    } else {
        value = (c->values[0] + c->values[1]) / c->n + c->values[2] / 2;
    }
    if ((uint64_t)value != c->seed + 2)
        exit(2);
    return MESH_OK;
}

static ReductionTrial haar_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const HaarCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *coeff = NULL, *field = NULL, *result = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    const MeshAttr size = {"size", MESH_ATTR_U64, {.u64 = c->n}};
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", &c->input, sizeof c->input, &coeff);
    }
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S80.haar.sparse.v1" : NULL, "haar.sparse",
                              coeff, NULL, &size, &field);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S80.haar.point.v1" : NULL, "haar.point",
                              field, NULL, &index, &result);
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result, &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != c->seed + 2 : answer != INT64_MIN)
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
        mesh_value_release(field);
        mesh_value_release(coeff);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void run_s80(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 8; n <= 32; n *= 2) {
            HaarCase c = {.n = n, .seed = seed, .labels = {0, 1, n / 2},
                          .values = {(uint32_t)(n * seed), (uint32_t)n, 2}};
            for (size_t i = 0; i < 3; ++i)
                c.numbers[i] = reduction_number(c.values + i);
            c.input = (MeshNumericVectorInput){MESH_DOMAIN_Q, 3, c.labels, c.numbers};
            const ScalarObservation job = {&c, "S80.haar.point.v1", n, seed, seed + 2,
                                           haar_bound, haar_reference, haar_trial};
            measure_observation(&job);
        }
}
