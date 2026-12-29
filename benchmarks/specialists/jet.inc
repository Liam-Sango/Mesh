/* Second derivative along the final axis of (seed * sum_i x_i)^2.
 * The explicit path builds the entire Hessian via the product rule. */
typedef struct {
    size_t d;
    uint32_t seed;
    MeshNumberInput cells[10];
    MeshNumericVectorInput vector;
} JetCase;

static int64_t jet_expected(uint32_t seed)
{
    /* The derivative must fit the signed result returned by mesh_value_get_i64. */
    if (seed > INT32_MAX)
        exit(2);
    return INT64_C(2) * seed * seed;
}

static ReductionLimit jet_bound(const void *data, bool dense)
{
    const JetCase *c = data;
    const size_t n = dense ? c->d * c->d : 1;
    return (ReductionLimit){16 * n + 16, sizeof *c + (dense ? 9 : 0) * sizeof(uint64_t) + 128,
                            sizeof(int64_t)};
}

static MeshApiStatus jet_reference(const void *data, bool dense, ReductionLimit cap)
{
    const JetCase *c = data;
    const ReductionLimit need = jet_bound(data, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    uint64_t result;
    if (dense) {
        volatile uint64_t hessian[9];
        for (size_t i = 0; i < c->d; ++i)
            for (size_t j = 0; j < c->d; ++j) {
                uint64_t a = *c->cells[i + 1].numerator.limbs;
                uint64_t b = *c->cells[j + 1].numerator.limbs;
                hessian[i * c->d + j] = a * b + b * a;
            }
        result = hessian[c->d * c->d - 1];
    } else {
        const uint64_t last = *c->cells[c->d].numerator.limbs;
        result = 2 * last * last;
    }
    if (result != (uint64_t)jet_expected(c->seed))
        exit(2);
    return MESH_OK;
}

static ReductionTrial jet_trial(const void *data, bool pinned, ReductionLimit cap)
{
    const JetCase *c = data;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *vector = NULL, *jet = NULL, *square = NULL, *derivative = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", &c->vector, sizeof c->vector, &vector);
    }
    if (t.status == MESH_OK) {
        const MeshAttr shape[] = {{"dimensions", MESH_ATTR_U64, {.u64 = c->d}},
                                  {"order", MESH_ATTR_U64, {.u64 = 2}}};
        const MeshRequest req = {"jet.build", shape, 2};
        const MeshValue *args[] = {vector};
        t.stage = req.operation_id;
        t.status = pinned ? mesh_call_specialist(ctx, "S79.jet.build.v1", &req, args, 1, NULL, &jet)
                          : mesh_call(ctx, &req, args, 1, NULL, &jet);
        if (t.status != MESH_OK && jet)
            exit(2);
    }
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "S79.jet.multiply.v1" : NULL,
                              "jet.multiply", jet, jet, NULL, &square);
    if (t.status == MESH_OK) {
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = c->vector.length - 1}};
        t.status = exact_step(&t, ctx, pinned ? "S79.jet.derivative.v1" : NULL,
                              "jet.derivative", square, NULL, &index, &derivative);
    }
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, derivative, &answer);
        if (t.status == MESH_OK ? answer != jet_expected(c->seed) : answer != INT64_MIN)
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
        mesh_value_release(derivative);
        mesh_value_release(square);
        mesh_value_release(jet);
        mesh_value_release(vector);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void run_s79(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t d = 1; d <= 3; ++d) {
            JetCase c = {.d = d, .seed = (uint32_t)seed};
            for (size_t i = 1; i <= d; ++i)
                c.cells[i] = reduction_number(&c.seed);
            c.vector = (MeshNumericVectorInput){MESH_DOMAIN_Q, (d + 1) * (d + 2) / 2, NULL, c.cells};
            const ScalarObservation observation = {&c, "S79.jet.derivative.v1", d, seed,
                                                   (uint64_t)jet_expected(c.seed), jet_bound, jet_reference, jet_trial};
            measure_observation(&observation);
        }
}
