/* A = I, B = [1]. The two transforms have different dimensions. */
typedef struct {
    size_t n;
    uint32_t seed, one, twice;
    MeshNumberInput left[52], right[4], rhs[4];
    MeshNumericVectorInput input[3];
} SylvesterCase;

static ReductionLimit sylvester_bound(const void *raw, bool dense)
{
    const SylvesterCase *c = raw;
    return (ReductionLimit){dense ? 32 * c->n * c->n * c->n : 16 * c->n,
                            sizeof *c + (dense ? 512 : 64), sizeof(int64_t)};
}

static MeshApiStatus sylvester_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const SylvesterCase *c = raw;
    const ReductionLimit need = sylvester_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    const size_t n = c->n;
    uint32_t last = 0;
    if (dense) {
        volatile int64_t aug[4][5] = {{0}};
        for (size_t i = 0; i < n; ++i) {
            aug[i][i] = 2;
            aug[i][n] = c->twice;
        }
        for (size_t i = 0; i < n; ++i) {
            int64_t pivot = aug[i][i];
            for (size_t k = i; k <= n; ++k)
                aug[i][k] /= pivot;
            for (size_t j = 0; j < n; ++j)
                if (j != i) {
                    int64_t factor = aug[j][i];
                    for (size_t k = i; k <= n; ++k)
                        aug[j][k] -= factor * aug[i][k];
                }
        }
        last = (uint32_t)aug[n - 1][n];
    } else
        last = c->twice / 2;
    if (last != c->seed)
        exit(2);
    return MESH_OK;
}

static ReductionTrial sylvester_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const SylvesterCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *input[3] = {0}, *spectrum[2] = {0}, *x = NULL, *result = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    for (size_t i = 0; i < 3 && t.status == MESH_OK; ++i) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", c->input + i, sizeof c->input[i], input + i);
        const MeshAttr size = {"size", MESH_ATTR_U64, {.u64 = i ? 1 : c->n}};
        if (i < 2 && t.status == MESH_OK)
            t.status = exact_step(&t, ctx, pinned ? "S73.sylvester.prepare.v1" : NULL, "sylvester.prepare",
                                  input[i], NULL, &size, spectrum + i);
    }
    if (t.status == MESH_OK) {
        const MeshRequest req = {.operation_id = "sylvester.solve"};
        const MeshValue *args[] = {spectrum[0], spectrum[1], input[2]};
        t.stage = req.operation_id;
        t.status = pinned ? mesh_call_specialist(ctx, "S73.sylvester.solve.v1", &req, args, 3, NULL, &x)
                          : mesh_call(ctx, &req, args, 3, NULL, &x);
        if (t.status != MESH_OK && x)
            exit(2);
    }
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = c->n - 1}};
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "mesh.vector.entry.v1" : NULL, "vector.entry",
                              x, NULL, &index, &result);
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result, &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != c->seed : answer != INT64_MIN)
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
        mesh_value_release(x);
        for (size_t i = 0; i < 2; ++i)
            mesh_value_release(spectrum[i]);
        for (size_t i = 0; i < 3; ++i)
            mesh_value_release(input[i]);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void run_s73(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 1; n <= 4; n *= 2) {
            SylvesterCase c = {.n = n, .seed = (uint32_t)seed, .one = 1, .twice = (uint32_t)(2 * seed)};
            for (size_t i = 0; i < n; ++i) {
                for (size_t j = 0; j < 3; ++j)
                    c.left[n * n * j + n * i + i] = reduction_number(&c.one);
                c.left[3 * n * n + i] = reduction_number(&c.one);
                c.rhs[i] = reduction_number(&c.twice);
            }
            for (size_t i = 0; i < 4; ++i)
                c.right[i] = reduction_number(&c.one);
            c.input[0] = (MeshNumericVectorInput){MESH_DOMAIN_Q, 3 * n * n + n, NULL, c.left};
            c.input[1] = (MeshNumericVectorInput){MESH_DOMAIN_Q, 4, NULL, c.right};
            c.input[2] = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c.rhs};
            const ScalarObservation job = {&c, "S73.sylvester.solve.v1", n, seed, seed,
                                           sylvester_bound, sylvester_reference, sylvester_trial};
            measure_observation(&job);
        }
}
