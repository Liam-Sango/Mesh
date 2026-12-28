enum { REDUCTION_AXES = 10, REDUCTION_RANK = 4, REDUCTION_SEARCH_BYTES = 128 * 1024 };

typedef struct {
    bool mpo;
    size_t n, rank, count, coordinates, sites, links;
    uint64_t labels[REDUCTION_AXES], arities[REDUCTION_AXES], ranks[REDUCTION_AXES + 1];
    size_t offsets[REDUCTION_AXES];
    int64_t *cores, expected;
} TensorReductionCase;

typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, stored, bits, import_work, kernel_work, decode_work;
    double times[3];
} TensorReductionTrial;

static const MeshRequest tensor_reduction_requests[] = {{.operation_id = "function.sum"}, {.operation_id = "linear.trace"}};
static const char *const tensor_reduction_pins[] = {"S18.tt.sum.v1", "S19.mpo.trace.v1"};

static size_t tensor_reduction_stride(const TensorReductionCase *test, size_t axis)
{
    const size_t arity = (size_t)test->arities[axis];
    return test->mpo ? arity * arity : arity;
}

static size_t tensor_reduction_resident(const TensorReductionCase *test)
{
    const size_t descriptor = test->mpo ? sizeof(MeshMpoI64Input) : sizeof(MeshTtI64Input);
    return sizeof *test + test->count * sizeof *test->cores + descriptor + sizeof(MeshRequest);
}

static TensorReductionCase tensor_reduction_fixture(bool mpo, size_t n, size_t rank, unsigned width, uint32_t seed)
{
    if (n < 2 || n > REDUCTION_AXES || rank < 2 || rank > REDUCTION_RANK || width < 6 || width > 11) exit(2);
    TensorReductionCase test = {.mpo = mpo, .n = n, .rank = rank, .coordinates = 1, .expected = 1};
    test.ranks[0] = test.ranks[n] = 1;
    for (size_t i = 1; i < n; ++i) test.ranks[i] = rank - ((i + seed) % 2);
    for (size_t i = 0; i < n; ++i) {
        test.labels[i] = 11 * (n - i) + 7;
        test.arities[i] = 2 + ((i + seed) % 2);
        test.coordinates *= (size_t)test.arities[i];
        test.offsets[i] = test.count;
        const size_t lanes = (size_t)(test.ranks[i] * test.ranks[i + 1]);
        test.links += lanes;
        test.sites += lanes * (size_t)test.arities[i];
        test.count += lanes * tensor_reduction_stride(&test, i);
    }
    test.cores = malloc(test.count * sizeof *test.cores);
    if (!test.cores) exit(1);
    uint32_t state = seed;
    for (size_t j = 0; j < test.count; ++j) test.cores[j] = (int64_t)(next_tensor_word(&state) % 3) - 1;
    for (size_t i = 0; i < n; ++i) {
        const size_t left = (size_t)test.ranks[i], right = (size_t)test.ranks[i + 1];
        const size_t arity = (size_t)test.arities[i], stride = tensor_reduction_stride(&test, i);
        const size_t diagonal = mpo ? arity + 1 : 1;
        const int64_t magnitude = i ? 1 + next_tensor_word(&state) % 3
                                    : (INT64_C(1) << (width - 1)) + 16 + next_tensor_word(&state) % 4;
        const int64_t target = (i + seed) % 2 ? -magnitude : magnitude;
        /* Every row of the local reduction has the prescribed sum.
         * Backward contraction of a constant tail is therefore constant,
         * so the full scalar is this product regardless of the bond ranks. */
        test.expected *= target;
        for (size_t prior = 0; prior < left; ++prior) {
            int64_t *block = test.cores + test.offsets[i] + prior * stride * right;
            int64_t sum = 0;
            for (size_t k = 0; k < arity; ++k)
                for (size_t lane = 0; lane < right; ++lane)
                    sum += block[k * diagonal * right + lane];
            const size_t selected = next_tensor_word(&state) % (arity * right);
            const size_t index = (selected / right) * diagonal * right + selected % right;
            block[index] += target - sum;
        }
    }
    return test;
}

static int64_t tensor_reduction_transfer(const TensorReductionCase *test)
{
    int64_t tail[REDUCTION_RANK] = {1};
    for (size_t i = test->n; i-- > 0;) {
        const size_t left = (size_t)test->ranks[i], right = (size_t)test->ranks[i + 1], arity = (size_t)test->arities[i];
        const size_t stride = tensor_reduction_stride(test, i), diagonal = test->mpo ? arity + 1 : 1;
        int64_t next[REDUCTION_RANK] = {0};
        for (size_t l = 0; l < left; ++l)
            for (size_t r = 0; r < right; ++r) {
                const int64_t *cell = test->cores + test->offsets[i] + l * stride * right + r;
                int64_t local = 0;
                for (size_t j = 0; j < arity; ++j) local += cell[j * diagonal * right];
                next[l] += local * tail[r];
            }
        memcpy(tail, next, sizeof tail);
    }
    return tail[0];
}

static int64_t tensor_reduction_explicit(const TensorReductionCase *test)
{
    int64_t result = 0;
    for (size_t point = 0; point < test->coordinates; ++point) {
        int64_t head[REDUCTION_RANK] = {1};
        size_t coordinates = point;
        const int64_t *core = test->cores;
        for (size_t i = 0; i < test->n; ++i) {
            const size_t left = (size_t)test->ranks[i], right = (size_t)test->ranks[i + 1], arity = (size_t)test->arities[i];
            const size_t coordinate = coordinates % arity;
            const size_t slice = test->mpo ? coordinate * arity + coordinate : coordinate;
            const size_t stride = tensor_reduction_stride(test, i);
            int64_t next[REDUCTION_RANK] = {0};
            coordinates /= arity;
            for (size_t r = 0; r < right; ++r)
                for (size_t l = 0; l < left; ++l)
                    next[r] += head[l] * core[(l * stride + slice) * right + r];
            core += left * right * stride;
            memcpy(head, next, sizeof head);
        }
        result += head[0];
    }
    return result;
}

static CpWorkLimit tensor_reduction_reference_bound(const TensorReductionCase *test, bool explicit)
{
    /* Source-level mesh.work.v1 ceilings include fixed-width arithmetic,
     * index/control and data movement. Allow 96 per bond pair, 32 per
     * local summand, and 128 per axis for slice selection, accumulator
     * initialization/copy and loop state. For the explicit stream the
     * entire forward transfer is performed for every requested index. */
    const size_t transfer = 96 * test->links + 128 * test->n + 32;
    const size_t compute = explicit ? test->coordinates * transfer : transfer + 32 * test->sites;
    return (CpWorkLimit){compute + 128 + sizeof(int64_t), tensor_reduction_resident(test) + 256 + sizeof(int64_t)};
}

static MeshApiStatus tensor_reduction_reference_at_cap(const TensorReductionCase *test, bool explicit,
                                                        CpWorkLimit need, CpWorkLimit cap)
{
    if (cap.work < need.work || cap.bytes < need.bytes) return MESH_BUDGET;
    /* At most 12 selected cells occur per local row. Each initially has
     * absolute value at most one. The row adjustment adds at most
     * abs(target)+12, making the local absolute row sum at most 27
     * (1,067 on the first axis). Even summing absolute contributions
     * across all points and bond paths gives less than 1067*27^9 < 2^54. */
    const int64_t actual = explicit ? tensor_reduction_explicit(test) : tensor_reduction_transfer(test);
    sink = actual;
    if (actual != test->expected) exit(2);
    return MESH_OK;
}

static MeshApiStatus tensor_reduction_import(MeshContext *ctx, const TensorReductionCase *test, MeshValue **out)
{
    if (test->mpo) {
        const MeshMpoI64Input schema = {test->labels, test->labels, test->arities, test->arities,
            test->ranks, test->n, test->cores, test->count};
        return mesh_value_import(ctx, "linear.mpo@1", &schema, sizeof schema, out);
    }
    const MeshTtI64Input schema = {test->labels, test->arities, test->ranks, test->n, test->cores, test->count};
    return mesh_value_import(ctx, "function.tt@1", &schema, sizeof schema, out);
}

static MeshApiStatus tensor_reduction_context(const TensorReductionCase *test, CpWorkLimit cap, size_t output_bytes,
                                              MeshContext **ctx)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = tensor_reduction_resident(test);
    config.budget.output_bytes = output_bytes;
    return mesh_context_create(&config, ctx);
}

static TensorReductionTrial tensor_reduction_mesh_at_cap(const TensorReductionCase *test, bool pinned, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *answer = NULL;
    TensorReductionTrial trial = {.status = tensor_reduction_context(test, cap, sizeof(int64_t), &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        const double start = now();
        trial.status = tensor_reduction_import(ctx, test, &input);
        trial.times[0] = now() - start;
        trial.import_work = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && input) exit(2);
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(input, &info));
        if (info.domain != MESH_DOMAIN_Z || info.rank_upper != test->rank) exit(2);
        trial.stored = info.stored_bytes;
        trial.bits = info.coefficient_bits_upper;
        const MeshValue *operands[] = {input};
        MeshValue *value = input;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshRequest *request = &tensor_reduction_requests[test->mpo];
        trial.stage = "reduce";
        const double start = now();
        trial.status = pinned ? mesh_call_specialist(ctx, tensor_reduction_pins[test->mpo], request,
                                                     operands, 1, NULL, &value)
                              : mesh_call(ctx, request, operands, 1, NULL, &value);
        trial.times[1] = now() - start;
        const MeshAccounting after = mesh_context_usage(ctx);
        trial.kernel_work = after.charged_work - before.charged_work;
        if (trial.status == MESH_OK) answer = value;
        else if (value != input || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes)
            exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t decoded = INT64_MIN;
        trial.stage = "decode";
        const double start = now();
        trial.status = mesh_value_get_i64(ctx, answer, &decoded);
        trial.times[2] = now() - start;
        trial.decode_work = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (decoded != test->expected) exit(2);
            trial.stage = "complete";
        } else if (decoded != INT64_MIN) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting actual = mesh_context_usage(ctx);
        trial.work = actual.charged_work;
        trial.peak = actual.peak_bytes;
        if (strcmp(actual.work_model, "mesh.work.v1") || actual.charged_work > cap.work || actual.peak_bytes > cap.bytes ||
            actual.emitted_bytes != (trial.status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(answer);
        mesh_value_release(input);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t tensor_reduction_minimum(const TensorReductionCase *test, bool pinned, CpWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    CHECK(tensor_reduction_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (tensor_reduction_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void tensor_reduction_route(const TensorReductionCase *test, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshValue *input = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, output;
    CHECK(tensor_reduction_context(test, cap, mesh_config_default().budget.output_bytes, &ctx));
    CHECK(tensor_reduction_import(ctx, test, &input));
    const MeshValue *operands[] = {input};
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &slot));
    CHECK(mesh_graph_add(graph, &tensor_reduction_requests[test->mpo], &slot, 1, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, operands, 1, NULL, &plan));
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    char line[80];
    snprintf(line, sizeof line, "implementation=%s", tensor_reduction_pins[test->mpo]);
    if (!strstr(explanation.data, line)) exit(2);
    printf("route=%s\n", tensor_reduction_pins[test->mpo]);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(input);
    CHECK(mesh_context_destroy(ctx));
}

static void tensor_reduction_adjacent(const char *label, const TensorReductionCase *test, CpWorkLimit cap,
                                        CpWorkLimit transfer, CpWorkLimit explicit, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const TensorReductionTrial direct = tensor_reduction_mesh_at_cap(test, true, cap),
                                routed = tensor_reduction_mesh_at_cap(test, false, cap);
    const MeshApiStatus a = tensor_reduction_reference_at_cap(test, false, transfer, cap),
                        b = tensor_reduction_reference_at_cap(test, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_tensor_reduction_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " transfer=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, cp_cap_status(a), cp_cap_status(b),
           cp_cap_status(direct.status), cp_cap_status(routed.status), direct.stage, routed.stage);
}

static void tensor_reduction_work_case(bool mpo, size_t n, size_t rank, unsigned width, uint32_t seed)
{
    const double start = now();
    const TensorReductionCase test = tensor_reduction_fixture(mpo, n, rank, width, seed);
    const double construction = now() - start;
    const CpWorkLimit transfer = tensor_reduction_reference_bound(&test, false),
                      explicit = tensor_reduction_reference_bound(&test, true);
    const CpWorkLimit search = {UINT32_MAX, REDUCTION_SEARCH_BYTES};
    const size_t direct_work = tensor_reduction_minimum(&test, true, search, false),
                 routed_work = tensor_reduction_minimum(&test, false, search, false);
    const size_t work = cp_cap_max(cp_cap_max(direct_work, routed_work), cp_cap_max(transfer.work, explicit.work));
    const CpWorkLimit fixed_work = {work, search.bytes};
    const size_t direct_bytes = tensor_reduction_minimum(&test, true, fixed_work, true),
                 routed_bytes = tensor_reduction_minimum(&test, false, fixed_work, true);
    const CpWorkLimit cap = {work, cp_cap_max(cp_cap_max(direct_bytes, routed_bytes), cp_cap_max(transfer.bytes, explicit.bytes))};
    tensor_reduction_route(&test, search);
    TensorReductionTrial api[2];
    BenchSeries transfer_time = {0}, explicit_time = {0}, times[2][3] = {0};
    MeshApiStatus status;
    MEASURE_SET(true,
        MEASURE_CHECKED(transfer_time, status, tensor_reduction_reference_at_cap(&test, false, transfer, cap), status),
        MEASURE_CHECKED(explicit_time, status, tensor_reduction_reference_at_cap(&test, true, explicit, cap), status),
        MEASURE_PHASES(NULL, times[0], 3, api[0], api[0].status, tensor_reduction_mesh_at_cap(&test, true, cap),
                       api[0].times[0], api[0].times[1], api[0].times[2]),
        MEASURE_PHASES(NULL, times[1], 3, api[1], api[1].status, tensor_reduction_mesh_at_cap(&test, false, cap),
                       api[1].times[0], api[1].times[1], api[1].times[2]));
    CHECK(api[0].status);
    CHECK(api[1].status);
    char label[160];
    snprintf(label, sizeof label, "op=%s axes=%zu rank=%zu coefficient_bits=%zu seed=%" PRIu32 " logical=%zu%s points=%zu",
             mpo ? "mpo_trace" : "tt_sum", n, rank, api[0].bits, seed, test.coordinates,
             mpo ? "^2" : "", test.coordinates);
    printf("work_caps_tensor_reduction %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=i64:%zu result=%" PRId64
           " transfer=ok explicit=ok direct=ok routed=ok input_bytes=%zu stored_bytes=%zu construction_us=%.3f"
           " transfer_upper_work=%zu explicit_upper_work=%zu transfer_upper_bytes=%zu explicit_upper_bytes=%zu"
           " direct_min_work=%zu routed_min_work=%zu direct_min_bytes=%zu routed_min_bytes=%zu",
           label, cap.work, cap.bytes, sizeof test.expected, test.expected, tensor_reduction_resident(&test),
           api[0].stored, construction * 1e6, transfer.work, explicit.work, transfer.bytes, explicit.bytes,
           direct_work, routed_work, direct_bytes, routed_bytes);
    report_series("transfer", &transfer_time);
    report_series("explicit", &explicit_time);
    const char *names[] = {"direct", "routed"};
    const char *stages[] = {"import", "kernel", "decode"};
    for (size_t path = 0; path < 2; ++path) {
        const TensorReductionTrial *trial = &api[path];
        printf(" %s_work=%zu %s_peak_bytes=%zu %s_import_work=%zu %s_kernel_work=%zu %s_decode_work=%zu",
               names[path], trial->work, names[path], trial->peak, names[path], trial->import_work,
               names[path], trial->kernel_work, names[path], trial->decode_work);
        for (size_t stage = 0; stage < 3; ++stage) {
            char metric[32];
            snprintf(metric, sizeof metric, "%s_%s", names[path], stages[stage]);
            report_series(metric, &times[path][stage]);
        }
    }
    putchar('\n');
    bench_timing_next_row();
    tensor_reduction_adjacent(label, &test, cap, transfer, explicit, false);
    tensor_reduction_adjacent(label, &test, cap, transfer, explicit, true);
    free(test.cores);
}

static void run_tensor_reduction_work_cap_comparisons(void)
{
    const size_t mpo = variant;
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        tensor_reduction_work_case(mpo != 0, 4, 2, 6, seed);
        tensor_reduction_work_case(mpo != 0, 7, 3, 8, seed);
        tensor_reduction_work_case(mpo != 0, 10, 4, 11, seed);
    }
}
