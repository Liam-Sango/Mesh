enum { BOOLEAN_MEAN_AXES = 18, BOOLEAN_MEAN_TERMS = 9, BOOLEAN_MEAN_BYTES = 128 * 1024 };

typedef struct {
    size_t axes, terms, degree, points;
    uint64_t labels[BOOLEAN_MEAN_AXES], masks[BOOLEAN_MEAN_TERMS];
    uint64_t numerators[BOOLEAN_MEAN_AXES], denominators[BOOLEAN_MEAN_AXES];
    uint32_t magnitudes[BOOLEAN_MEAN_TERMS];
    MeshNumberInput coefficients[BOOLEAN_MEAN_TERMS];
    MeshAttr probabilities[2];
    MeshRequest request;
    int64_t expected;
} BooleanMeanFixture;

typedef struct {
    CpWorkTrial trial;
    size_t stored, bits;
    double times[3];
} BooleanMeanTrial;

typedef struct {
    uint64_t mask;
    int64_t value;
} BooleanMeanTerm;

static const char boolean_mean_pin[] = "S23.boolean.expectation.v1";

static int boolean_mean_order(const void *a, const void *b)
{
    const BooleanMeanTerm *left = a, *right = b;
    return (left->mask > right->mask) - (left->mask < right->mask);
}

static void boolean_mean_fixture(BooleanMeanFixture *test, size_t axes, size_t terms, size_t degree,
                                 unsigned width, uint32_t seed)
{
    if (!axes || axes > BOOLEAN_MEAN_AXES || !terms || terms > BOOLEAN_MEAN_TERMS ||
        !degree || degree > 3 || degree > axes || !width || width > 8) exit(2);
    *test = (BooleanMeanFixture){.axes = axes, .terms = terms, .degree = degree, .points = (size_t)1 << axes};
    uint32_t state = seed;
    for (size_t i = 0; i < axes; ++i) {
        test->labels[i] = 11 * i + 23;
        test->numerators[i] = 1 + next_tensor_word(&state) % 3;
        test->denominators[i] = 4;
    }
    BooleanMeanTerm entries[BOOLEAN_MEAN_TERMS] = {0};
    for (size_t t = 0; t < terms; ++t) {
        const size_t d = t == 0 ? 0 : t == 1 ? degree : 1 + next_tensor_word(&state) % degree;
        bool found = false;
        for (size_t attempt = 0; attempt < 1024 && !found; ++attempt) {
            uint64_t mask = 0;
            for (size_t i = 0; i < d;) {
                const uint64_t bit = UINT64_C(1) << (next_tensor_word(&state) % axes);
                i += !(mask & bit);
                mask |= bit;
            }
            found = true;
            for (size_t i = 0; i < t; ++i) if (entries[i].mask == mask) found = false;
            if (found) entries[t].mask = mask;
        }
        if (!found) exit(2);
        const uint32_t draw = next_tensor_word(&state);
        const int64_t magnitude = t == 1 ? INT64_C(1) << (width - 1) : 1 + draw % ((UINT32_C(1) << width) - 1);
        /* Divisibility by 4^degree makes the requested exact result an
         * integer under every marginal and every partial elimination. */
        const int64_t coefficient = magnitude * (INT64_C(1) << (2 * d));
        entries[t].value = (t + seed) % 2 ? -coefficient : coefficient;
    }
    qsort(entries, terms, sizeof *entries, boolean_mean_order);
    for (size_t t = 0; t < terms; ++t) {
        const int64_t value = entries[t].value;
        test->masks[t] = entries[t].mask;
        test->magnitudes[t] = (uint32_t)(value < 0 ? -value : value);
        test->coefficients[t].numerator = (MeshIntegerInput){value < 0 ? -1 : 1, 1, &test->magnitudes[t]};
    }
    test->probabilities[0] = (MeshAttr){"numerators", MESH_ATTR_U64_LIST, {.u64_list = {test->numerators, axes}}};
    test->probabilities[1] = (MeshAttr){"denominators", MESH_ATTR_U64_LIST, {.u64_list = {test->denominators, axes}}};
    test->request = (MeshRequest){"distribution.expectation", test->probabilities, 2};
}

static int64_t boolean_mean_coefficient(const BooleanMeanFixture *test, size_t t)
{
    const MeshIntegerInput n = test->coefficients[t].numerator;
    return n.sign * (int64_t)n.limbs[0];
}

static int64_t boolean_mean_eliminate(const BooleanMeanFixture *test)
{
    int64_t *table = calloc(test->points, sizeof *table);
    if (!table) exit(1);
    for (size_t t = 0; t < test->terms; ++t)
        table[test->masks[t]] = boolean_mean_coefficient(test, t);
    /* The subset zeta transform makes each entry the sum of all
     * supported coefficients contained in that Boolean assignment. */
    for (size_t i = 0; i < test->axes; ++i) {
        const size_t stride = (size_t)1 << i;
        for (size_t block = 0; block < test->points; block += 2 * stride)
            for (size_t offset = 0; offset < stride; ++offset)
                table[block + stride + offset] += table[block + offset];
    }
    for (size_t i = test->axes; i-- > 0;) {
        const size_t stride = (size_t)1 << i;
        const int64_t n = (int64_t)test->numerators[i], d = (int64_t)test->denominators[i];
        for (size_t j = 0; j < stride; ++j) {
            const int64_t weighted = (d - n) * table[j] + n * table[j + stride];
            if (weighted % d) exit(2);
            table[j] = weighted / d;
        }
    }
    const int64_t result = table[0];
    free(table);
    return result;
}

/* Return the index of one set bit in the bounded 18-axis fixture. */
static size_t boolean_mean_bit_index(uint64_t one)
{
    size_t index = 0;
    for (size_t shift = 16; shift; shift /= 2)
        if (one >> shift) {
            one >>= shift;
            index += shift;
        }
    return index;
}

static int64_t boolean_mean_monomials(const BooleanMeanFixture *test)
{
    int64_t result = 0;
    for (size_t t = 0; t < test->terms; ++t) {
        int64_t numerator = boolean_mean_coefficient(test, t), denominator = 1;
        for (uint64_t mask = test->masks[t]; mask; mask &= mask - 1) {
            const size_t axis = boolean_mean_bit_index(mask & (UINT64_C(0) - mask));
            numerator *= (int64_t)test->numerators[axis];
            denominator *= (int64_t)test->denominators[axis];
        }
        if (numerator % denominator) exit(2);
        result += numerator / denominator;
    }
    return result;
}

static int64_t boolean_mean_assignments(const BooleanMeanFixture *test)
{
    int64_t denominator = 1, weighted = 0;
    for (size_t i = 0; i < test->axes; ++i) denominator *= (int64_t)test->denominators[i];
    /* Across all assignments the weights sum to 4^18 or less. Each
     * point has at most nine coefficients of magnitude below 2^14. */
    for (uint64_t x = 0; x < test->points; ++x) {
        int64_t value = 0, probability = 1;
        for (size_t t = 0; t < test->terms; ++t)
            if ((x & test->masks[t]) == test->masks[t])
                value += boolean_mean_coefficient(test, t);
        for (size_t i = 0; i < test->axes; ++i) {
            const uint64_t n = test->numerators[i], d = test->denominators[i];
            probability *= (int64_t)((x >> i) & 1u ? n : d - n);
        }
        weighted += value * probability;
    }
    if (weighted % denominator) exit(2);
    return weighted / denominator;
}

static size_t boolean_mean_resident(void)
{
    return sizeof(BooleanMeanFixture) + sizeof(MeshSymbolicInput);
}

static CpWorkLimit boolean_mean_reference_limit(const BooleanMeanFixture *test, bool explicit)
{
    /* mesh.work.v1 source-level bounds include index/control, fixed-width
     * arithmetic and data movement. Allow 80 per set bit for bit-index and
     * probability accumulation, 64 per term, and 80 per axis for explicit
     * assignment weights. Explicit term tests allow 56 per term even
     * when the coefficient is used. Initialization/result use 256 units. */
    const size_t cost = explicit ? 24 * test->axes + test->points * (64 + 56 * test->terms + 80 * test->axes)
                                 : test->terms * (64 + 80 * test->degree);
    return (CpWorkLimit){cost + 256 + sizeof(int64_t), boolean_mean_resident() + 160 + sizeof(int64_t)};
}

static MeshApiStatus boolean_mean_reference_at_cap(const BooleanMeanFixture *test, bool explicit,
                                                    CpWorkLimit need, CpWorkLimit cap)
{
    if (cap.work < need.work || cap.bytes < need.bytes) return MESH_BUDGET;
    const int64_t value = explicit ? boolean_mean_assignments(test) : boolean_mean_monomials(test);
    sink = value;
    if (value != test->expected) exit(2);
    return MESH_OK;
}

static MeshApiStatus boolean_mean_import(MeshContext *ctx, const BooleanMeanFixture *test, MeshValue **out)
{
    const MeshSymbolicInput input = {test->axes, test->terms, test->labels, test->masks, test->coefficients, MESH_DOMAIN_Z};
    return mesh_value_import(ctx, "polynomial.boolean_sparse@1", &input, sizeof input, out);
}

static MeshApiStatus boolean_mean_context(CpWorkLimit cap, size_t output, MeshContext **ctx)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = boolean_mean_resident();
    config.budget.output_bytes = output;
    return mesh_context_create(&config, ctx);
}

static BooleanMeanTrial boolean_mean_mesh_at_cap(const BooleanMeanFixture *test, bool pinned, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *answer = NULL;
    BooleanMeanTrial run = {0};
    CpWorkTrial *trial = &run.trial;
    trial->status = boolean_mean_context(cap, sizeof(int64_t), &ctx);
    trial->stage = "context";
    if (trial->status == MESH_OK) {
        trial->stage = "import";
        const double start = now();
        trial->status = boolean_mean_import(ctx, test, &input);
        run.times[0] = now() - start;
        trial->importing = mesh_context_usage(ctx).charged_work;
        if (trial->status != MESH_OK && input) exit(2);
    }
    if (trial->status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(input, &info));
        if (info.domain != MESH_DOMAIN_Z || !info.logical_axis_count_known || info.logical_axis_count != test->axes) exit(2);
        run.stored = info.stored_bytes;
        run.bits = info.coefficient_bits_upper;
        const MeshValue *operands[] = {input};
        MeshValue *value = input;
        const MeshAccounting before = mesh_context_usage(ctx);
        trial->stage = "expectation";
        const double start = now();
        trial->status = pinned ? mesh_call_specialist(ctx, boolean_mean_pin, &test->request, operands, 1, NULL, &value)
                               : mesh_call(ctx, &test->request, operands, 1, NULL, &value);
        run.times[1] = now() - start;
        const MeshAccounting after = mesh_context_usage(ctx);
        trial->summing = after.charged_work - before.charged_work;
        if (trial->status == MESH_OK) answer = value;
        else if (value != input || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes)
            exit(2);
    }
    if (trial->status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(answer, &info));
        if (info.domain != MESH_DOMAIN_Q || info.guarantee != MESH_PRECISION_EXACT) exit(2);
        int64_t decoded = INT64_MIN;
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial->stage = "decode";
        const double start = now();
        trial->status = mesh_value_get_i64(ctx, answer, &decoded);
        run.times[2] = now() - start;
        trial->decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial->status == MESH_OK) {
            if (decoded != test->expected) exit(2);
            trial->stage = "complete";
        } else if (decoded != INT64_MIN) {
            exit(2);
        }
    }
    if (trial->status != MESH_BUDGET) CHECK(trial->status);
    if (ctx) {
        const MeshAccounting usage = mesh_context_usage(ctx);
        trial->work = usage.charged_work;
        trial->peak = usage.peak_bytes;
        if (strcmp(usage.work_model, "mesh.work.v1") || usage.charged_work > cap.work || usage.peak_bytes > cap.bytes ||
            usage.emitted_bytes != (trial->status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(answer);
        mesh_value_release(input);
        CHECK(mesh_context_destroy(ctx));
    }
    return run;
}

static size_t boolean_mean_minimum(const BooleanMeanFixture *test, bool pinned, CpWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    CHECK(boolean_mean_mesh_at_cap(test, pinned, cap).trial.status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (boolean_mean_mesh_at_cap(test, pinned, cap).trial.status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void boolean_mean_explain(const BooleanMeanFixture *test, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshValue *input = NULL;
    MeshNodeId slot, output;
    CHECK(boolean_mean_context(cap, mesh_config_default().budget.output_bytes, &ctx));
    CHECK(boolean_mean_import(ctx, test, &input));
    const MeshValue *operands[] = {input};
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &slot));
    CHECK(mesh_graph_add(graph, &test->request, &slot, 1, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, operands, 1, NULL, &plan));
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    if (!strstr(explanation.data, "implementation=S23.boolean.expectation.v1")) exit(2);
    printf("route=%s\n", boolean_mean_pin);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(input);
    CHECK(mesh_context_destroy(ctx));
}

static void boolean_mean_adjacent(const char *label, const BooleanMeanFixture *test, CpWorkLimit cap,
                                   CpWorkLimit sparse, CpWorkLimit explicit, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const CpWorkTrial direct = boolean_mean_mesh_at_cap(test, true, cap).trial,
                      routed = boolean_mean_mesh_at_cap(test, false, cap).trial;
    const MeshApiStatus a = boolean_mean_reference_at_cap(test, false, sparse, cap),
                        b = boolean_mean_reference_at_cap(test, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_boolean_mean_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " sparse=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, cp_cap_status(a), cp_cap_status(b),
           cp_cap_status(direct.status), cp_cap_status(routed.status), direct.stage, routed.stage);
}

static void boolean_mean_work_case(size_t axes, size_t terms, size_t degree, unsigned width, uint32_t seed)
{
    const double start = now();
    BooleanMeanFixture test;
    boolean_mean_fixture(&test, axes, terms, degree, width, seed);
    const double construction = now() - start;
    test.expected = boolean_mean_eliminate(&test);
    const CpWorkLimit sparse = boolean_mean_reference_limit(&test, false), explicit = boolean_mean_reference_limit(&test, true);
    const CpWorkLimit search = {UINT32_MAX, BOOLEAN_MEAN_BYTES};
    const size_t pin_work = boolean_mean_minimum(&test, true, search, false),
                 auto_work = boolean_mean_minimum(&test, false, search, false);
    const size_t work = cp_cap_max(cp_cap_max(pin_work, auto_work), cp_cap_max(sparse.work, explicit.work));
    const CpWorkLimit search_bytes = {work, search.bytes};
    const size_t pin_bytes = boolean_mean_minimum(&test, true, search_bytes, true),
                 auto_bytes = boolean_mean_minimum(&test, false, search_bytes, true);
    const CpWorkLimit cap = {work, cp_cap_max(cp_cap_max(pin_bytes, auto_bytes), cp_cap_max(sparse.bytes, explicit.bytes))};
    boolean_mean_explain(&test, search);
    BooleanMeanTrial paths[2];
    BenchSeries baseline[2] = {0}, times[2][3] = {0};
    MeshApiStatus status[2];
    MEASURE_SET(true,
        MEASURE(baseline[0], status[0], boolean_mean_reference_at_cap(&test, false, sparse, cap)),
        MEASURE(baseline[1], status[1], boolean_mean_reference_at_cap(&test, true, explicit, cap)),
        MEASURE_PHASES(NULL, times[0], 3, paths[0], paths[0].trial.status, boolean_mean_mesh_at_cap(&test, true, cap),
                       paths[0].times[0], paths[0].times[1], paths[0].times[2]),
        MEASURE_PHASES(NULL, times[1], 3, paths[1], paths[1].trial.status, boolean_mean_mesh_at_cap(&test, false, cap),
                       paths[1].times[0], paths[1].times[1], paths[1].times[2]));
    CHECK(status[0]);
    CHECK(status[1]);
    CHECK(paths[0].trial.status);
    CHECK(paths[1].trial.status);
    char label[160];
    snprintf(label, sizeof label, "axes=%zu support=%zu degree=%zu bits=%zu seed=%" PRIu32 " logical=%zu marginal_den=4",
             test.axes, test.terms, test.degree, paths[0].bits, seed, test.points);
    printf("work_caps_boolean_mean %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=i64:%zu result=%" PRId64
           " sparse=ok explicit=ok direct=ok routed=ok input_bytes=%zu stored_bytes=%zu construction_us=%.3f"
           " sparse_upper_work=%zu explicit_upper_work=%zu sparse_upper_bytes=%zu explicit_upper_bytes=%zu"
           " direct_min_work=%zu routed_min_work=%zu direct_min_bytes=%zu routed_min_bytes=%zu",
           label, cap.work, cap.bytes, sizeof test.expected, test.expected, boolean_mean_resident(), paths[0].stored,
           construction * 1e6, sparse.work, explicit.work, sparse.bytes, explicit.bytes,
           pin_work, auto_work, pin_bytes, auto_bytes);
    report_series("sparse", &baseline[0]);
    report_series("explicit", &baseline[1]);
    const char *names[] = {"direct", "routed"}, *stages[] = {"import", "expectation", "decode"};
    for (size_t path = 0; path < 2; ++path) {
        const CpWorkTrial *trial = &paths[path].trial;
        printf(" %s_work=%zu %s_peak_bytes=%zu %s_import_work=%zu %s_expectation_work=%zu %s_decode_work=%zu",
               names[path], trial->work, names[path], trial->peak, names[path], trial->importing,
               names[path], trial->summing, names[path], trial->decoding);
        for (size_t stage = 0; stage < 3; ++stage) {
            char metric[32];
            snprintf(metric, sizeof metric, "%s_%s", names[path], stages[stage]);
            report_series(metric, &times[path][stage]);
        }
    }
    putchar('\n');
    bench_timing_next_row();
    boolean_mean_adjacent(label, &test, cap, sparse, explicit, false);
    boolean_mean_adjacent(label, &test, cap, sparse, explicit, true);
}

static void run_boolean_mean_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        boolean_mean_work_case(4, 4, 1, 4, seed);
        boolean_mean_work_case(8, 7, 2, 6, seed);
        boolean_mean_work_case(18, 9, 3, 8, seed);
    }
}
