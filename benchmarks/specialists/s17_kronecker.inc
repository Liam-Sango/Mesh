enum { KRONECKER_TRACE_AXES = 12, KRONECKER_TRACE_SEARCH_BYTES = 128 * 1024 };

typedef struct {
    MeshKroneckerI64Input input;
    size_t diagonal;
    int64_t expected;
} KroneckerTraceCase;

typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, stored, importing, tracing, decoding;
    double import_time, trace_time, decode_time;
} KroneckerTraceTrial;

static const MeshRequest kronecker_trace_request = {.operation_id = "linear.trace"};
static const char kronecker_trace_pin[] = "S17.kronecker.trace.v1";

static size_t kronecker_trace_resident(const KroneckerTraceCase *test)
{
    return sizeof *test + 2 * KRONECKER_TRACE_AXES * sizeof(uint64_t) +
           test->input.coefficient_count * sizeof(int64_t) + sizeof kronecker_trace_request;
}

static int64_t kronecker_trace_factored(const KroneckerTraceCase *test)
{
    const MeshKroneckerI64Input *input = &test->input;
    const int64_t *block = input->coefficients;
    int64_t result = 0;
    for (size_t t = 0; t < input->term_count; ++t) {
        int64_t product = 1;
        for (size_t i = 0; i < input->axis_count; ++i) {
            const size_t arity = (size_t)input->output_arities[i];
            int64_t local_trace = 0;
            for (size_t j = 0; j < arity; ++j) local_trace += block[j * (arity + 1)];
            product *= local_trace;
            block += arity * arity;
        }
        result += product;
    }
    return result;
}

static int64_t kronecker_trace_diagonal(const KroneckerTraceCase *test)
{
    const MeshKroneckerI64Input *input = &test->input;
    int64_t result = 0;
    for (size_t diagonal = 0; diagonal < test->diagonal; ++diagonal) {
        size_t end = input->coefficient_count;
        int64_t entry = 0;
        for (size_t t = input->term_count; t-- > 0;) {
            size_t coordinates = diagonal;
            int64_t product = 1;
            for (size_t i = input->axis_count; i-- > 0;) {
                const size_t arity = (size_t)input->input_arities[i];
                const size_t coordinate = coordinates % arity;
                coordinates /= arity;
                end -= arity * arity;
                product *= input->coefficients[end + coordinate * arity + coordinate];
            }
            entry += product;
        }
        result += entry;
    }
    return result;
}

static CpWorkLimit kronecker_trace_reference_limit(const KroneckerTraceCase *test, bool explicit)
{
    const size_t axes = test->input.axis_count, terms = test->input.term_count;
    /* Source-level mesh.work.v1 upper bounds for validated typed input.
     * The factored loop allows 48 units per axis and 32 per local
     * diagonal visit for fixed-size reads, index and control operations.
     * The explicit axis loop allows 96 units, including coordinate
     * division and remainder, backward block offsets and one term read.
     * Each term allows 32 more units for setup and accumulation, and
     * each enumerated diagonal allows 32 more for the scalar reduction.
     * Both stream a single result, with 256 bytes for reference locals. */
    size_t local_diagonal = 0;
    for (size_t i = 0; i < axes; ++i) local_diagonal += (size_t)test->input.output_arities[i];
    const size_t compute = explicit ? test->diagonal * (32 + terms * (32 + 96 * axes))
                                    : terms * (32 + 48 * axes + 32 * local_diagonal);
    return (CpWorkLimit){compute + 128 + sizeof(int64_t), kronecker_trace_resident(test) + 256 + sizeof(int64_t)};
}

static MeshApiStatus kronecker_reference_at_cap(const KroneckerTraceCase *test, bool explicit,
                                               CpWorkLimit limit, CpWorkLimit cap)
{
    if (cap.work < limit.work || cap.bytes < limit.bytes) return MESH_BUDGET;
    const int64_t value = explicit ? kronecker_trace_diagonal(test) : kronecker_trace_factored(test);
    sink = value;
    if (value != test->expected) exit(2);
    return MESH_OK;
}

static KroneckerTraceTrial kronecker_mesh_at_cap(const KroneckerTraceCase *test, bool pinned, CpWorkLimit cap)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = kronecker_trace_resident(test);
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *result = NULL;
    KroneckerTraceTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        const double start = now();
        trial.status = mesh_value_import(ctx, "linear.kronecker_sum@1", &test->input, sizeof test->input, &input);
        trial.import_time = now() - start;
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && input) exit(2);
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(input, &info));
        if (info.domain != MESH_DOMAIN_Z || info.rank_upper != test->input.term_count) exit(2);
        trial.stored = info.stored_bytes;
        trial.stage = "trace";
        const MeshValue *operands[] = {input};
        MeshValue *value = input;
        const MeshAccounting before = mesh_context_usage(ctx);
        const double start = now();
        trial.status = pinned ? mesh_call_specialist(ctx, kronecker_trace_pin, &kronecker_trace_request,
                                                     operands, 1, NULL, &value)
                              : mesh_call(ctx, &kronecker_trace_request, operands, 1, NULL, &value);
        trial.trace_time = now() - start;
        const MeshAccounting after = mesh_context_usage(ctx);
        trial.tracing = after.charged_work - before.charged_work;
        if (trial.status == MESH_OK) result = value;
        else if (value != input || before.live_bytes != after.live_bytes || before.emitted_bytes != after.emitted_bytes)
            exit(2);
    }
    if (trial.status == MESH_OK) {
        int64_t decoded = INT64_MIN;
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "decode";
        const double start = now();
        trial.status = mesh_value_get_i64(ctx, result, &decoded);
        trial.decode_time = now() - start;
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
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
        mesh_value_release(result);
        mesh_value_release(input);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t kronecker_trace_minimum(const KroneckerTraceCase *test, bool pinned, CpWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, low = 0, high = *limit;
    CHECK(kronecker_mesh_at_cap(test, pinned, cap).status);
    while (high - low > 1) {
        *limit = low + (high - low) / 2;
        if (kronecker_mesh_at_cap(test, pinned, cap).status == MESH_OK) high = *limit;
        else low = *limit;
    }
    return high;
}

static void kronecker_trace_route(const KroneckerTraceCase *test, CpWorkLimit search)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = search.work;
    config.budget.live_bytes = search.bytes;
    config.budget.resident_bytes = kronecker_trace_resident(test);
    MeshContext *ctx = NULL;
    MeshValue *source = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    CHECK(mesh_value_import(ctx, "linear.kronecker_sum@1", &test->input, sizeof test->input, &source));
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, output;
    const MeshValue *operands[] = {source};
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &slot));
    CHECK(mesh_graph_add(graph, &kronecker_trace_request, &slot, 1, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, operands, 1, NULL, &plan));
    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    if (!strstr(explain.data, "implementation=S17.kronecker.trace.v1")) exit(2);
    printf("route=%s\n", kronecker_trace_pin);
    mesh_blob_release(ctx, &explain);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(source);
    CHECK(mesh_context_destroy(ctx));
}

static void kronecker_trace_adjacent(const char *label, const KroneckerTraceCase *test, CpWorkLimit cap,
                                     CpWorkLimit factored, CpWorkLimit explicit, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const KroneckerTraceTrial direct = kronecker_mesh_at_cap(test, true, cap),
                              routed = kronecker_mesh_at_cap(test, false, cap);
    const MeshApiStatus a = kronecker_reference_at_cap(test, false, factored, cap),
                        b = kronecker_reference_at_cap(test, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_kronecker_trace_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " factored=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, cp_cap_status(a), cp_cap_status(b),
           cp_cap_status(direct.status), cp_cap_status(routed.status), direct.stage, routed.stage);
}

static void kronecker_trace_work_case(size_t axes, size_t terms, unsigned width, uint32_t seed)
{
    if (!axes || axes > KRONECKER_TRACE_AXES || !terms || terms > 4 || width < 5 || width > 12) exit(2);
    const double start = now();
    uint64_t labels[KRONECKER_TRACE_AXES], arities[KRONECKER_TRACE_AXES];
    size_t diagonal = 1, cells = 0;
    for (size_t i = 0; i < axes; ++i) {
        labels[i] = 9 + 5 * (axes - i);
        arities[i] = 2 + ((i + seed) % 2);
        diagonal *= (size_t)arities[i];
        cells += (size_t)(arities[i] * arities[i]);
    }
    const size_t count = cells * terms;
    int64_t *coefficients = malloc(count * sizeof *coefficients);
    if (!coefficients) exit(1);
    uint32_t random = seed;
    int64_t *block = coefficients;
    int64_t expected = 0;
    /* Prescribe independent local traces before generating the blocks.
     * Only the first block of each term has a wide coefficient. Absolute
     * products and partial sums in either reference are at most
     * 4 * 46656 * 2^12 * 5^11, within the signed i64 range. */
    for (size_t term = 0; term < terms; ++term) {
        int64_t expected_product = 1;
        for (size_t i = 0; i < axes; ++i) {
            const size_t arity = (size_t)arities[i];
            const int64_t magnitude = i ? 1 + next_tensor_word(&random) % 3
                                        : (INT64_C(1) << (width - 1)) + next_tensor_word(&random) % 8;
            const int64_t trace = i && (term + i + seed) % 2 ? -magnitude : magnitude;
            int64_t partial = 0;
            for (size_t row = 0; row < arity; ++row)
                for (size_t col = 0; col < arity; ++col)
                    block[row * arity + col] = (int64_t)(next_tensor_word(&random) % 3) - 1;
            for (size_t j = 0; j + 1 < arity; ++j) partial += block[j * arity + j];
            block[arity * arity - 1] = trace - partial;
            block += arity * arity;
            expected_product *= trace;
        }
        expected += expected_product;
    }
    const KroneckerTraceCase test = {{labels, labels, arities, arities, axes, terms, coefficients, count}, diagonal, expected};
    const double construction = now() - start;
    const CpWorkLimit factored = kronecker_trace_reference_limit(&test, false),
                      explicit = kronecker_trace_reference_limit(&test, true);
    const CpWorkLimit search = {UINT32_MAX, KRONECKER_TRACE_SEARCH_BYTES};
    const size_t direct_work = kronecker_trace_minimum(&test, true, search, false),
                 routed_work = kronecker_trace_minimum(&test, false, search, false);
    const size_t work = cp_cap_max(cp_cap_max(direct_work, routed_work), cp_cap_max(factored.work, explicit.work));
    const CpWorkLimit fixed_work = {work, search.bytes};
    const size_t direct_bytes = kronecker_trace_minimum(&test, true, fixed_work, true),
                 routed_bytes = kronecker_trace_minimum(&test, false, fixed_work, true);
    const CpWorkLimit cap = {work, cp_cap_max(cp_cap_max(direct_bytes, routed_bytes), cp_cap_max(factored.bytes, explicit.bytes))};
    kronecker_trace_route(&test, search);
    KroneckerTraceTrial direct = {.status = MESH_INTERNAL}, routed = {.status = MESH_INTERNAL};
    BenchSeries factored_time = {0}, explicit_time = {0}, matrix_time[2][3] = {0};
    MeshApiStatus status;
    MEASURE_SET(true,
        MEASURE_CHECKED(factored_time, status, kronecker_reference_at_cap(&test, false, factored, cap), status),
        MEASURE_CHECKED(explicit_time, status, kronecker_reference_at_cap(&test, true, explicit, cap), status),
        MEASURE_PHASES(NULL, matrix_time[0], 3, direct, direct.status, kronecker_mesh_at_cap(&test, true, cap),
                       direct.import_time, direct.trace_time, direct.decode_time),
        MEASURE_PHASES(NULL, matrix_time[1], 3, routed, routed.status, kronecker_mesh_at_cap(&test, false, cap),
                       routed.import_time, routed.trace_time, routed.decode_time));
    CHECK(direct.status);
    CHECK(routed.status);
    char label[160];
    snprintf(label, sizeof label, "axes=%zu terms=%zu wide_bits=%u seed=%" PRIu32 " logical=%zu^2 diagonal=%zu",
             axes, terms, width, seed, diagonal, diagonal);
    printf("work_caps_kronecker_trace %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=i64:%zu result=%" PRId64
           " factored=ok explicit=ok direct=ok routed=ok input_bytes=%zu stored_bytes=%zu construction_us=%.3f"
           " factored_upper_work=%zu explicit_upper_work=%zu factored_upper_bytes=%zu explicit_upper_bytes=%zu"
           " direct_min_work=%zu routed_min_work=%zu direct_min_bytes=%zu routed_min_bytes=%zu"
           " direct_work=%zu routed_work=%zu direct_peak_bytes=%zu routed_peak_bytes=%zu"
           " direct_import_work=%zu direct_trace_work=%zu direct_decode_work=%zu"
           " routed_import_work=%zu routed_trace_work=%zu routed_decode_work=%zu",
           label, cap.work, cap.bytes, sizeof expected, expected, kronecker_trace_resident(&test), direct.stored,
           construction * 1e6, factored.work, explicit.work, factored.bytes, explicit.bytes, direct_work, routed_work,
           direct_bytes, routed_bytes, direct.work, routed.work, direct.peak, routed.peak,
           direct.importing, direct.tracing, direct.decoding, routed.importing, routed.tracing, routed.decoding);
    report_series("factored", &factored_time);
    report_series("explicit", &explicit_time);
    report_series("direct_import", &matrix_time[0][0]);
    report_series("direct_trace", &matrix_time[0][1]);
    report_series("direct_decode", &matrix_time[0][2]);
    report_series("routed_import", &matrix_time[1][0]);
    report_series("routed_trace", &matrix_time[1][1]);
    report_series("routed_decode", &matrix_time[1][2]);
    putchar('\n');
    bench_timing_next_row();
    kronecker_trace_adjacent(label, &test, cap, factored, explicit, false);
    kronecker_trace_adjacent(label, &test, cap, factored, explicit, true);
    free(coefficients);
}

static void run_kronecker_trace_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        kronecker_trace_work_case(4, 2, 5, seed);
        kronecker_trace_work_case(8, 2, 8, seed);
        kronecker_trace_work_case(12, 4, 12, seed);
    }
}
