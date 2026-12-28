/* A has first column (1,1) and second column zero. V=W=e_1.
 * The actual error plateaus at seed, but E grows by seed every step. */
typedef struct {
    size_t steps;
    uint32_t seed, one;
    size_t rows[3], basis[3], cols[2];
    MeshNumberInput values[2], init[2];
    MeshCsrInput a, v;
    MeshNumericVectorInput x, z;
} ReducedCase;

static ReductionLimit reduced_bound(const void *raw, bool dense)
{
    const ReducedCase *c = raw;
    return (ReductionLimit){dense ? 64 * c->steps + 64 : 16,
                            sizeof *c + (dense ? 256 : 64), sizeof(int64_t)};
}

static MeshApiStatus reduced_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const ReducedCase *c = raw;
    const ReductionLimit need = reduced_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    uint64_t error = 0;
    if (dense) {
        volatile uint64_t a[2][2] = {{0}};
        for (size_t i = 0; i < 2; ++i)
            for (size_t k = c->rows[i]; k < c->rows[i + 1]; ++k)
                a[i][c->cols[k]] = *c->values[k].numerator.limbs;
        uint64_t z = c->seed;
        for (size_t t = 0; t < c->steps; ++t) {
            uint64_t lift[2] = {z, 0}, next[2] = {0};
            for (size_t i = 0; i < 2; ++i)
                for (size_t j = 0; j < 2; ++j)
                    next[i] += a[i][j] * lift[j];
            z = next[0];
            error += next[1];
        }
    } else {
        /* Keep the timed closed form observable even under inlining. */
        const volatile uint64_t bound = c->seed * c->steps;
        error = bound;
    }
    if (error != c->steps * c->seed)
        exit(2);
    return MESH_OK;
}

static ReductionTrial reduced_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const ReducedCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *input[4] = {0}, *model = NULL, *result = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    const void *data[] = {&c->a, &c->v, &c->x, &c->z};
    for (size_t i = 0; t.status == MESH_OK && i < 4; ++i) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, i < 2 ? "linear.csr@1" : "vector.number@1", data[i],
                                     i < 2 ? sizeof c->a : sizeof c->x, input + i);
    }
    if (t.status == MESH_OK) {
        const MeshRequest req = {.operation_id = "reduced.build"};
        const MeshValue *args[] = {input[0], input[1], input[1]};
        t.stage = req.operation_id;
        t.status = pinned ? mesh_call_specialist(ctx, "S85.reduced.build.v1", &req, args, 3, NULL, &model)
                          : mesh_call(ctx, &req, args, 3, NULL, &model);
        if (t.status != MESH_OK && model)
            exit(2);
    }
    if (t.status == MESH_OK) {
        const MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = c->steps}};
        const MeshRequest req = {"reduced.error", &steps, 1};
        const MeshValue *args[] = {model, input[2], input[3]};
        t.stage = req.operation_id;
        t.status = pinned ? mesh_call_specialist(ctx, "S85.reduced.error.v1", &req, args, 3, NULL, &result)
                          : mesh_call(ctx, &req, args, 3, NULL, &result);
        if (t.status != MESH_OK && result)
            exit(2);
    }
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result, &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != c->steps * c->seed : answer != INT64_MIN)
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
        mesh_value_release(model);
        for (size_t i = 0; i < 4; ++i)
            mesh_value_release(input[i]);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void run_s85(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t steps = 2; steps <= 8; steps *= 2) {
            ReducedCase c = {.steps = steps, .seed = (uint32_t)seed, .one = 1,
                             .rows = {0, 1, 2}, .basis = {0, 1, 1}};
            c.values[0] = c.values[1] = reduction_number(&c.one);
            c.init[0] = reduction_number(&c.seed);
            c.a = (MeshCsrInput){MESH_DOMAIN_Q, 2, 2, 2, c.rows, c.cols, 3, 2, c.values, 2};
            c.v = (MeshCsrInput){MESH_DOMAIN_Q, 2, 1, 1, c.basis, c.cols, 3, 1, c.values, 1};
            c.x = (MeshNumericVectorInput){MESH_DOMAIN_Q, 2, NULL, c.init};
            c.z = (MeshNumericVectorInput){MESH_DOMAIN_Q, 1, NULL, c.init};
            const ScalarObservation job = {&c, "S85.reduced.error.v1", steps, seed, steps * seed,
                                           reduced_bound, reduced_reference, reduced_trial};
            measure_observation(&job);
        }
}
