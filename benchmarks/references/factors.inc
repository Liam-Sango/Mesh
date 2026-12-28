enum { FACTOR_AXES = 32, FACTOR_WINDOW = 4, FACTOR_ENTRIES = 1 << FACTOR_WINDOW,
       FACTOR_CASE_BYTES = 4 * 1024 * 1024 };

/* Carry the last window-1 bits forward as the state of a sliding-window sum. */
static int64_t factor_transfer(const void *fixture, size_t n, size_t window)
{
    const int64_t *weights = fixture;
    const size_t cells = (size_t)1 << window, mask = (cells / 2) - 1;
    int64_t state[FACTOR_ENTRIES / 2] = {0};
    for (size_t i = 0; i < cells; ++i)
        state[i & mask] += weights[i];
    for (size_t factor = 1; factor <= n - window; ++factor) {
        int64_t next[FACTOR_ENTRIES / 2] = {0};
        for (size_t i = 0; i < cells; ++i)
            next[i & mask] += state[i >> 1] * weights[factor * cells + i];
        for (size_t i = 0; i <= mask; ++i) state[i] = next[i];
    }
    int64_t total = 0;
    for (size_t i = 0; i <= mask; ++i) total += state[i];
    return total;
}

static int64_t factor_enumerate(const void *fixture, size_t n, size_t window)
{
    const int64_t *weights = fixture;
    const size_t cells = (size_t)1 << window;
    const uint64_t assignments = UINT64_C(1) << n;
    int64_t total = 0;
    for (uint64_t assignment = 0; assignment < assignments; ++assignment) {
        int64_t weight = 1;
        for (size_t start = 0; start <= n - window; ++start) {
            const size_t index = (size_t)(assignment >> (n - window - start)) & (cells - 1);
            weight *= weights[start * cells + index];
        }
        total += weight;
    }
    return total;
}

static void factor_case(size_t n, size_t window, unsigned width, uint32_t seed)
{
    uint64_t ids[FACTOR_AXES];
    size_t arities[FACTOR_AXES], order[FACTOR_AXES];
    MeshFactorInput factors[FACTOR_AXES];
    const size_t factor_count = n - window + 1, cells = (size_t)1 << window;
    MeshNumberInput numbers[FACTOR_AXES * FACTOR_ENTRIES];
    uint32_t limbs[FACTOR_AXES * FACTOR_ENTRIES], state = seed;
    int64_t weights[FACTOR_AXES * FACTOR_ENTRIES];
    const uint32_t base = UINT32_C(1) << (width - 1);
    double t0 = now();
    for (size_t i = 0; i < n; ++i) {
        ids[i] = i;
        arities[i] = 2;
        order[i] = i;
    }
    for (size_t f = 0; f < factor_count; ++f) {
        factors[f] = (MeshFactorInput){((uint64_t)cells - 1) << f, cells, &numbers[f * cells]};
        for (size_t j = 0; j < cells; ++j) {
            const size_t k = f * cells + j;
            state = state * UINT32_C(1664525) + UINT32_C(1013904223);
            limbs[k] = f == 0 ? base + ((state >> 16) & (base - 1)) : j == 0 || (state >> 29) != 0;
            weights[k] = limbs[k];
            numbers[k] = (MeshNumberInput){.numerator = {limbs[k] != 0, limbs[k] != 0, &limbs[k]}};
        }
    }
    const double construction = now() - t0;
    const MeshFactorGraphInput input = {MESH_DOMAIN_NAT, n, factor_count, n, ids, arities, order, factors};
    const size_t input_bytes = sizeof input + n * (sizeof *ids + sizeof *arities + sizeof *order) +
        factor_count * (sizeof *factors + cells * (sizeof *numbers + sizeof *limbs + sizeof *weights));
    const size_t transfer_bytes = (FACTOR_ENTRIES + 1) * sizeof(int64_t);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = FACTOR_CASE_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    t0 = now();
    CHECK(mesh_value_import(ctx, "factor.graph@1", &input, sizeof input, &value));
    const double import = now() - t0;
    char description[160];
    snprintf(description, sizeof description, "factor n=%zu window=%zu width=%u seed=%u logical=2^%zu",
             n, window, width, seed, n);
    const ScalarCase sample = {description, "S33", {"function.sum", NULL, 0}, weights, n, window,
                               input_bytes, FACTOR_CASE_BYTES, transfer_bytes, construction, import,
                               factor_transfer, n <= 16 ? factor_enumerate : NULL, NULL, 0};
    compare_scalar(ctx, value, &sample);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

static void symbolic(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.output_bytes = 100;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&cfg, &ctx));
    uint32_t one = 1;
    MeshDyadicTermInput term = {1000000000000ULL, {1, 1, &one}};
    MeshDyadicCountInput input = {1, &term};
    MeshValue *v = NULL, *result = NULL;
    CHECK(mesh_value_import(ctx, "count.dyadic_sparse@1", &input, sizeof input, &v));
    MeshValueInfo info;
    CHECK(mesh_value_describe(v, &info));
    MeshRequest req = {"count.materialize", NULL, 0};
    const MeshValue *args[] = {v};
    double t = now();
    MeshPolicy policy = mesh_policy_default();
    policy.compact_only = false;
    policy.allow_dense = true;
    MeshApiStatus status = mesh_call(ctx, &req, args, 1, &policy, &result);
    t = now() - t;
    if (status != MESH_BUDGET || result || mesh_context_usage(ctx).emitted_bytes != 0) {
        fprintf(stderr, "unexpected materialization status: %s\n", mesh_status_string(status));
        exit(2);
    }
    MeshAccounting u = mesh_context_usage(ctx);
    printf("symbolic value=2^1000000000000 stored_bytes=%zu output_limit=100 "
           "explicit_bits_analytic=1000000000001 status=%s refusal_us=%.3f work=%zu peak_bytes=%zu\n",
           info.stored_bytes, mesh_status_string(status), t * 1e6, u.charged_work, u.peak_bytes);
    mesh_value_release(result);
    mesh_value_release(v);
    CHECK(mesh_context_destroy(ctx));
}

static void contraction_refusals(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.max_rank = 2;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const uint32_t one = 1;
    const MeshNumberInput id[4] = {
        [0] = {.numerator = {1, 1, &one}}, [3] = {.numerator = {1, 1, &one}},
    };
    const MeshLowRankInput factors = {MESH_DOMAIN_Z, 2, 2, 2, id, id, 4, 4};
    MeshValue *value = NULL;
    CHECK(mesh_value_import(ctx, "linear.low_rank@1", &factors, sizeof factors, &value));
    const MeshValue *args[] = {value, value};
    const MeshRequest add = {.operation_id = "linear.add"};
    MeshValue *output = value;
    size_t before = mesh_context_usage(ctx).charged_work;
    double start = now();
    MeshApiStatus status = mesh_call(ctx, &add, args, 2, NULL, &output);
    double elapsed = now() - start;
    if (status != MESH_BUDGET || output != value) exit(2);
    MeshAccounting usage = mesh_context_usage(ctx);
    printf("rank_refusal implementation=S20 input_ranks=2+2 result_rank_upper=4 cap=2 "
           "status=%s refusal_us=%.3f work=%zu peak_bytes=%zu\n", mesh_status_string(status),
           elapsed * 1e6, usage.charged_work - before, usage.peak_bytes);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));

    CHECK(mesh_context_create(NULL, &ctx));
    value = NULL;
    const uint64_t axis = 10, arity = 1, index = 0;
    const MeshNumberInput enclosed = {.interval = {1, 2}};
    const MeshCpInput source = {MESH_DOMAIN_INTERVAL, &axis, &arity, 1, 1, &enclosed, 1};
    CHECK(mesh_value_import(ctx, "function.cp@1", &source, sizeof source, &value));
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&index, 1}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.use_abs_tolerance = true;
    policy.abs_tolerance = 0.125;
    args[0] = output = value;
    before = mesh_context_usage(ctx).charged_work;
    start = now();
    status = mesh_call(ctx, &evaluate, args, 1, &policy, &output);
    elapsed = now() - start;
    if (status != MESH_GUARANTEE || output != value) exit(2);
    usage = mesh_context_usage(ctx);
    printf("precision_refusal implementation=S15 input_width=1 abs_tolerance=0.125 "
           "status=%s refusal_us=%.3f work=%zu peak_bytes=%zu\n", mesh_status_string(status),
           elapsed * 1e6, usage.charged_work - before, usage.peak_bytes);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}
/* One axis-aligned translated unit box, repeated identically. */
typedef struct {
    int64_t lo[3], hi[3];
} BenchBox;
static int64_t box_checksum(const BenchBox *b)
{
    int64_t z = 0;
    for (size_t i = 0; i < 3; i++)
        z += b->lo[i] + b->hi[i];
    return z;
}
static void verify_box(MeshContext *ctx, MeshValue *box, const BenchBox *expected)
{
    const MeshValue *args[] = {box};
    for (uint64_t i = 0; i < 3; i++)
        for (unsigned upper = 0; upper < 2; upper++) {
            MeshAttr attrs[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = i},
                                {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = upper != 0}};
            MeshRequest req = {"bounds.endpoint", attrs, 2};
            MeshValue *v = NULL;
            int64_t got;
            CHECK(mesh_call(ctx, &req, args, 1, NULL, &v));
            CHECK(mesh_value_get_i64(ctx, v, &got));
            if (got != (upper ? expected->hi[i] : expected->lo[i])) {
                fprintf(stderr, "box mismatch\n");
                exit(2);
            }
            mesh_value_release(v);
        }
}
static void instance_case(uint64_t repeats, uint32_t seed)
{
    uint32_t bias[3] = {seed, seed + 1, seed + 2}, one = 1;
    MeshNumberInput z = {0}, o = {.numerator = {1, 1, &one}};
    MeshAffine3Input transform = {.domain = MESH_DOMAIN_Q, .matrix = {o, z, z, z, o, z, z, z, o}};
    MeshNumberInput low[3] = {z, z, z}, high[3] = {o, o, o};
    BenchBox expected;
    for (size_t i = 0; i < 3; i++) {
        transform.bias[i].numerator = (MeshIntegerInput){1, 1, &bias[i]};
        expected.lo[i] = bias[i];
        expected.hi[i] = bias[i] + 1;
    }
    MeshBoxInput bi = {MESH_DOMAIN_Q, 3, low, high};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX / 4;
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *box = NULL, *instances = NULL;
    CHECK(mesh_context_create(&cfg, &ctx));
    double t0 = now();
    CHECK(mesh_value_import(ctx, "geometry.affine3@1", &transform, sizeof transform, &a));
    CHECK(mesh_value_import(ctx, "bounds.box@1", &bi, sizeof bi, &box));
    MeshAffine3InstanceGroup group = {a, box, repeats};
    MeshAffine3InstancesInput spec = {1, &group};
    CHECK(mesh_value_import(ctx, "geometry.affine3_instances@1", &spec, sizeof spec, &instances));
    double import = now() - t0;
    MeshValueInfo info;
    CHECK(mesh_value_describe(instances, &info));
    size_t import_work = mesh_context_usage(ctx).charged_work;
    const MeshValue *args[] = {instances};
    MeshRequest req = {"geometry.instance_bounds", NULL, 0};
    MeshGraph *g = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId in, out;
    t0 = now();
    CHECK(mesh_graph_create(ctx, &g));
    CHECK(mesh_graph_input(g, 0, &in));
    CHECK(mesh_graph_add(g, &req, &in, 1, &out));
    CHECK(mesh_graph_set_outputs(g, &out, 1));
    CHECK(mesh_plan_compile(ctx, g, args, 1, NULL, &plan));
    double planning = now() - t0;
    size_t plan_work = mesh_context_usage(ctx).charged_work - import_work;
    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    printf("route=%s\n", (const char *)explain.data);
    mesh_blob_release(ctx, &explain);
    double conventional[REPS], explicit_t[REPS], construction[REPS], direct[REPS], routed[REPS],
        reuse[REPS], decode[REPS];
    size_t dw = 0, rw = 0, pw = 0;
    for (int k = 0; k < REPS; k++) {
        t0 = now();
        BenchBox structured = expected;
        int64_t sum = box_checksum(&structured);
        conventional[k] = now() - t0;
        sink = sum;
        if (repeats <= 4096) {
            t0 = now();
            BenchBox *records = malloc((size_t)repeats * sizeof *records);
            if (!records)
                exit(2);
            for (size_t j = 0; j < (size_t)repeats; j++)
                records[j] = expected;
            construction[k] = now() - t0;
            t0 = now();
            BenchBox hull = records[0];
            for (size_t j = 1; j < (size_t)repeats; j++)
                for (size_t d = 0; d < 3; d++) {
                    if (records[j].lo[d] < hull.lo[d])
                        hull.lo[d] = records[j].lo[d];
                    if (records[j].hi[d] > hull.hi[d])
                        hull.hi[d] = records[j].hi[d];
                }
            explicit_t[k] = now() - t0;
            sink = box_checksum(&hull);
            if (sink != sum)
                exit(2);
            free(records);
        }
        MeshValue *result = NULL;
        size_t before = mesh_context_usage(ctx).charged_work;
        t0 = now();
        CHECK(mesh_call_specialist(ctx, "S44", &req, args, 1, NULL, &result));
        direct[k] = now() - t0;
        dw = mesh_context_usage(ctx).charged_work - before;
        t0 = now();
        verify_box(ctx, result, &expected);
        decode[k] = now() - t0;
        mesh_value_release(result);
        before = mesh_context_usage(ctx).charged_work;
        t0 = now();
        CHECK(mesh_call(ctx, &req, args, 1, NULL, &result));
        routed[k] = now() - t0;
        rw = mesh_context_usage(ctx).charged_work - before;
        verify_box(ctx, result, &expected);
        mesh_value_release(result);
        before = mesh_context_usage(ctx).charged_work;
        t0 = now();
        CHECK(mesh_plan_run(ctx, plan, args, 1, &result, 1));
        reuse[k] = now() - t0;
        pw = mesh_context_usage(ctx).charged_work - before;
        verify_box(ctx, result, &expected);
        mesh_value_release(result);
    }
    MeshAccounting u = mesh_context_usage(ctx);
    printf("instances groups=1 repeats=%llu seed=%u logical_records=%llu input_group_bytes=%zu "
           "stored_bytes=%zu peak_bytes=%zu output=6_i64:48 checksum=%lld import_us=%.3f plan_us=%.3f "
           "import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu",
           (unsigned long long)repeats, seed, (unsigned long long)repeats, sizeof group, info.stored_bytes,
           u.peak_bytes, (long long)box_checksum(&expected), import * 1e6, planning * 1e6, import_work,
           plan_work, dw, rw, pw);
    report("structured", conventional);
    if (repeats <= 4096) {
        report("explicit_construction", construction);
        report("explicit_scan", explicit_t);
    } else
        printf(" explicit=not_run_analytic_%llu_records", (unsigned long long)repeats);
    report("direct", direct);
    report("routed", routed);
    report("reuse", reuse);
    report("decode_6_endpoints", decode);
    puts("");
    mesh_plan_release(plan);
    mesh_graph_release(g);
    mesh_value_release(instances);
    mesh_value_release(box);
    mesh_value_release(a);
    CHECK(mesh_context_destroy(ctx));
}
