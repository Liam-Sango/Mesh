/* First component of H v for (sum x_i)^2 at x=v=seed*ones. */
typedef struct {
    size_t n;
    uint32_t seed;
    MeshExpressionNode nodes[16];
    MeshExpressionInput dag;
    MeshNumberInput entries[8];
    MeshNumericVectorInput vector;
} HvpCase;

static ReductionLimit hvp_bound(const void *raw, bool dense)
{
    const HvpCase *c = raw;
    return (ReductionLimit){32 * c->n * (dense ? c->n : 1) + 64,
                            sizeof *c + (dense ? 64 * sizeof(int64_t) : 0) + 128, sizeof(int64_t)};
}

static MeshApiStatus hvp_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const HvpCase *c = raw;
    const ReductionLimit need = hvp_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    int64_t answer = 0;
    if (dense) {
        volatile int64_t hessian[64];
        for (size_t i = 0; i < c->n * c->n; ++i)
            hessian[i] = 2;
        for (size_t j = 0; j < c->n; ++j)
            answer += hessian[j] * *c->entries[j].numerator.limbs;
    } else {
        for (size_t j = 0; j < c->n; ++j)
            answer += *c->entries[j].numerator.limbs;
        answer *= 2;
    }
    if ((uint64_t)answer != 2 * c->n * c->seed)
        exit(2);
    return MESH_OK;
}

static ReductionTrial hvp_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const HvpCase *c = raw;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *dag = NULL, *v = NULL, *product = NULL, *result = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "expression.dag@1", &c->dag, sizeof c->dag, &dag);
    }
    if (t.status == MESH_OK)
        t.status = mesh_value_import(ctx, "vector.number@1", &c->vector, sizeof c->vector, &v);
    if (t.status == MESH_OK) {
        const MeshValue *args[] = {dag, v, v};
        const MeshRequest req = {.operation_id = "calculus.hvp"};
        t.stage = req.operation_id;
        t.status = pinned ? mesh_call_specialist(ctx, "S86.expression.hvp.v1", &req, args, 3, NULL, &product)
                          : mesh_call(ctx, &req, args, 3, NULL, &product);
        if (t.status != MESH_OK && product)
            exit(2);
    }
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? "mesh.vector.entry.v1" : NULL, "vector.entry",
                              product, NULL, &index, &result);
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result, &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != 2 * c->n * c->seed : answer != INT64_MIN)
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
        mesh_value_release(product);
        mesh_value_release(v);
        mesh_value_release(dag);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void run_s86(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 2; n <= 8; n *= 2) {
            HvpCase c = {.n = n, .seed = (uint32_t)seed};
            size_t sum = 0;
            for (size_t i = 0; i < n; ++i) {
                c.entries[i] = reduction_number(&c.seed);
                c.nodes[i] = (MeshExpressionNode){.op = MESH_EXPR_INPUT, .slot = i};
                if (i) {
                    c.nodes[n + i - 1] = (MeshExpressionNode){.op = MESH_EXPR_ADD, .left = sum, .right = i};
                    sum = n + i - 1;
                }
            }
            c.nodes[sum + 1] = (MeshExpressionNode){.op = MESH_EXPR_MULTIPLY, .left = sum, .right = sum};
            c.dag = (MeshExpressionInput){MESH_DOMAIN_Q, n, 2 * n, sum + 1, NULL, c.nodes};
            c.vector = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c.entries};
            const ScalarObservation job = {&c, "S86.expression.hvp.v1", n, seed, 2 * n * seed,
                                           hvp_bound, hvp_reference, hvp_trial};
            measure_observation(&job);
        }
}
