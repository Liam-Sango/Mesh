/* Soft threshold of n equal positive centers. */
typedef struct {
    size_t n;
    uint32_t v, one;
    MeshNumberInput pairs[16], rows[128];
    MeshNumericVectorInput centers, pieces;
} ProximalCase;

static ReductionLimit proximal_bound(const void *raw, bool dense)
{
    const ProximalCase *c = raw;
    return (ReductionLimit){dense ? 48 * c->n : 16, sizeof *c + (dense ? 128 : 64), sizeof(int64_t)};
}

static MeshApiStatus proximal_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const ProximalCase *c = raw;
    const ReductionLimit need = proximal_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    volatile int64_t answer = 0;
    if (dense) {
        for (size_t i = 0; i < c->n; ++i) {
            const int64_t v = *c->pairs[2 * i].numerator.limbs;
            int64_t best = INT64_MAX;
            for (int sign = -1; sign <= 1; sign += 2) {
                const int64_t z = sign * (v - sign) > 0 ? v - sign : 0;
                const int64_t value = 2 * sign * z + (z - v) * (z - v);
                if (value < best) {
                    answer = z;
                    best = value;
                }
            }
        }
    } else
        answer = c->v - 1;
    if (answer != c->v - 1)
        exit(2);
    return MESH_OK;
}

static ReductionTrial proximal_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const ProximalCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *v = NULL, *pieces = NULL, *result = NULL, *entry = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", &c->centers, sizeof c->centers, &v);
    }
    if (t.status == MESH_OK)
        t.status = mesh_value_import(ctx, "vector.number@1", &c->pieces, sizeof c->pieces, &pieces);
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S90.proximal.solve.v1" : NULL, "proximal.solve",
                              v, pieces, NULL, &result);
    if (t.status == MESH_OK) {
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 2 * c->n - 2}};
        t.status = exact_step(&t, ctx, pinned ? "mesh.vector.entry.v1" : NULL, "vector.entry",
                              result, NULL, &index, &entry);
    }
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, entry, &answer);
        if (t.status == MESH_OK ? answer != c->v - 1 : answer != INT64_MIN)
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
        mesh_value_release(pieces);
        mesh_value_release(v);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void run_s90(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 2; n <= 8; n *= 2) {
            ProximalCase c = {.n = n, .v = (uint32_t)(n + seed), .one = 1};
            for (size_t i = 0; i < n; ++i) {
                c.pairs[2 * i] = reduction_number(&c.v);
                c.pairs[2 * i + 1] = reduction_number(&c.one);
                MeshNumberInput *p = c.rows + 16 * i;
                p[0] = p[1] = p[6] = p[11] = p[14] = reduction_number(&c.one);
                p[6].numerator.sign = -1;
            }
            c.centers = (MeshNumericVectorInput){MESH_DOMAIN_Q, 2 * n, NULL, c.pairs};
            c.pieces = (MeshNumericVectorInput){MESH_DOMAIN_Q, 16 * n, NULL, c.rows};
            const ScalarObservation job = {&c, "S90.proximal.solve.v1", n, seed, n + seed - 1,
                                           proximal_bound, proximal_reference, proximal_trial};
            measure_observation(&job);
        }
}
