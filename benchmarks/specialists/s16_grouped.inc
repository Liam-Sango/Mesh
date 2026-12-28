enum { GROUPED_SUM_CAP_GROUPS = 4, GROUPED_SUM_CAP_BYTES = 128 * 1024 };

typedef struct {
    size_t groups;
    uint64_t repeats[GROUPED_SUM_CAP_GROUPS], arities[GROUPED_SUM_CAP_GROUPS];
    unsigned bits;
} GroupedSumProfile;

typedef struct {
    MeshAxisGroup groups[GROUPED_SUM_CAP_GROUPS];
    int64_t factors[3 * GROUPED_SUM_CAP_GROUPS];
    size_t group_count, coefficient_count, axes, coordinates;
    int64_t expected;
} GroupedSumFixture;

typedef struct {
    CpWorkTrial trial;
    size_t stored, bits;
    double times[3];
} GroupedSumTrial;

static const MeshRequest grouped_sum_request = {.operation_id = "function.sum"};
static const char grouped_sum_pin[] = "S16.grouped.sum.v1";

static int64_t grouped_sum_linear_power(int64_t base, size_t repeats)
{
    int64_t result = 1;
    for (size_t i = 0; i < repeats; ++i) result *= base;
    return result;
}

static int64_t grouped_sum_choose(size_t total, size_t selected)
{
    size_t ways = 1;
    for (size_t i = 1; i <= selected; ++i) ways = ways * (total + 1 - i) / i;
    return (int64_t)ways;
}

static int64_t grouped_sum_histogram(const GroupedSumFixture *test)
{
    int64_t result = 1;
    const int64_t *factors = test->factors;
    /* Count multiplicities of each coordinate within a group. This
     * independent oracle neither powers a sum nor visits each assignment. */
    for (size_t group = 0; group < test->group_count; ++group) {
        const size_t repeats = (size_t)test->groups[group].count, arity = (size_t)test->groups[group].arity;
        int64_t subtotal = 0;
        for (size_t a = 0; a <= repeats; ++a) {
            const size_t rest = repeats - a;
            const int64_t first = grouped_sum_choose(repeats, a) * grouped_sum_linear_power(factors[0], a);
            for (size_t b = arity == 2 ? rest : 0; b <= rest; ++b) {
                const int64_t third = arity == 3 ? grouped_sum_linear_power(factors[2], rest - b) : 1;
                subtotal += first * grouped_sum_choose(rest, b) * grouped_sum_linear_power(factors[1], b) * third;
            }
        }
        factors += arity;
        result *= subtotal;
    }
    return result;
}

static GroupedSumFixture grouped_sum_fixture(const GroupedSumProfile *profile, uint32_t seed)
{
    GroupedSumFixture test = {.group_count = profile->groups, .coordinates = 1};
    uint32_t state = seed;
    int64_t absolute_bound = 1;
    for (size_t group = 0; group < profile->groups; ++group) {
        const size_t arity = (size_t)profile->arities[group], repeats = (size_t)profile->repeats[group];
        test.groups[group] = (MeshAxisGroup){40 - 8 * group, repeats, arity};
        test.axes += repeats;
        int64_t *factors = test.factors + test.coefficient_count;
        test.coefficient_count += arity;
        int64_t partial = 0, absolute_sum = 0;
        for (size_t j = 0; j + 1 < arity; ++j) {
            factors[j] = (int64_t)(next_tensor_word(&state) % 5) - 2;
            partial += factors[j];
            absolute_sum += factors[j] < 0 ? -factors[j] : factors[j];
        }
        const int64_t magnitude = group ? 1 + next_tensor_word(&state) % 3
                                        : (INT64_C(1) << (profile->bits - 1)) + next_tensor_word(&state) % 4;
        factors[arity - 1] = ((group + seed) % 2 ? -magnitude : magnitude) - partial;
        absolute_sum += factors[arity - 1] < 0 ? -factors[arity - 1] : factors[arity - 1];
        for (size_t i = 0; i < repeats; ++i) {
            /* This bounds the sum of all absolute assignment values,
             * including any partial intermediate of the three references. */
            if (absolute_bound > INT64_MAX / absolute_sum || test.coordinates > SIZE_MAX / arity) exit(2);
            absolute_bound *= absolute_sum;
            test.coordinates *= arity;
        }
    }
    return test;
}

static int64_t grouped_sum_factored(const GroupedSumFixture *test)
{
    const int64_t *factor = test->factors;
    int64_t result = 1;
    for (size_t g = 0; g < test->group_count; ++g) {
        int64_t base = 0;
        for (size_t j = 0; j < test->groups[g].arity; ++j) base += *factor++;
        for (uint64_t exponent = test->groups[g].count; exponent;) {
            if (exponent & 1u) result *= base;
            exponent >>= 1;
            if (exponent) base *= base;
        }
    }
    return result;
}

static int64_t grouped_sum_explicit(const GroupedSumFixture *test)
{
    int64_t result = 0;
    for (size_t x = 0; x < test->coordinates; ++x) {
        const int64_t *factors = test->factors;
        size_t coordinates = x;
        int64_t value = 1;
        for (size_t g = 0; g < test->group_count; ++g) {
            const size_t arity = (size_t)test->groups[g].arity;
            for (size_t i = 0; i < test->groups[g].count; ++i) {
                value *= factors[coordinates % arity];
                coordinates /= arity;
            }
            factors += arity;
        }
        result += value;
    }
    return result;
}

static size_t grouped_sum_resident(void)
{
    return sizeof(GroupedSumFixture) + sizeof(MeshGroupedProductI64Input) + sizeof grouped_sum_request;
}

static CpWorkLimit grouped_sum_reference_limit(const GroupedSumFixture *test, bool explicit)
{
    size_t bits = 0;
    for (size_t g = 0; g < test->group_count; ++g)
        for (uint64_t repeats = test->groups[g].count; repeats; repeats >>= 1) ++bits;
    /* mesh.work.v1 allows 32 units per fixed-width factor read/add,
     * 64 per bit of each power, and 96 per group for setup and control.
     * Explicit expansion allows 96 per digit to divide, take a remainder,
     * load and multiply, plus 32 per group and 48 per assignment.
     * These ceilings include local control and data movement. */
    const size_t cost = explicit ? test->coordinates * (96 * test->axes + 32 * test->group_count + 48)
                                 : 32 * test->coefficient_count + 64 * bits + 96 * test->group_count;
    return (CpWorkLimit){cost + 128 + sizeof(int64_t), grouped_sum_resident() + 128 + sizeof(int64_t)};
}

static MeshApiStatus grouped_sum_reference_at_cap(const GroupedSumFixture *test, bool explicit,
                                                   CpWorkLimit need, CpWorkLimit cap)
{
    if (cap.work < need.work || cap.bytes < need.bytes) return MESH_BUDGET;
    const int64_t result = explicit ? grouped_sum_explicit(test) : grouped_sum_factored(test);
    sink = result;
    if (result != test->expected) exit(2);
    return MESH_OK;
}

static MeshApiStatus grouped_sum_import(MeshContext *ctx, const GroupedSumFixture *test, MeshValue **out)
{
    const MeshGroupedProductI64Input input = {test->groups, test->group_count, test->factors, test->coefficient_count};
    return mesh_value_import(ctx, "function.grouped_product@1", &input, sizeof input, out);
}

static MeshApiStatus grouped_sum_context(CpWorkLimit cap, size_t output, MeshContext **ctx)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = grouped_sum_resident();
    config.budget.output_bytes = output;
    return mesh_context_create(&config, ctx);
}

static GroupedSumTrial grouped_sum_mesh_at_cap(const GroupedSumFixture *test, bool pinned, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *answer = NULL;
    GroupedSumTrial run = {0};
    CpWorkTrial *trial = &run.trial;
    trial->status = grouped_sum_context(cap, sizeof(int64_t), &ctx);
    trial->stage = "context";
    if (trial->status == MESH_OK) {
        trial->stage = "import";
        const double start = now();
        trial->status = grouped_sum_import(ctx, test, &input);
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
        trial->stage = "sum";
        const double start = now();
        trial->status = pinned ? mesh_call_specialist(ctx, grouped_sum_pin, &grouped_sum_request, operands, 1, NULL, &value)
                               : mesh_call(ctx, &grouped_sum_request, operands, 1, NULL, &value);
        run.times[1] = now() - start;
        const MeshAccounting after = mesh_context_usage(ctx);
        trial->summing = after.charged_work - before.charged_work;
        if (trial->status == MESH_OK) answer = value;
        else if (value != input || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes) exit(2);
    }
    if (trial->status == MESH_OK) {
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

static size_t grouped_sum_minimum(const GroupedSumFixture *test, bool pinned, CpWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    CHECK(grouped_sum_mesh_at_cap(test, pinned, cap).trial.status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (grouped_sum_mesh_at_cap(test, pinned, cap).trial.status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void grouped_sum_explain(const GroupedSumFixture *test, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshValue *input = NULL;
    MeshNodeId slot, output;
    CHECK(grouped_sum_context(cap, mesh_config_default().budget.output_bytes, &ctx));
    CHECK(grouped_sum_import(ctx, test, &input));
    const MeshValue *operands[] = {input};
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &slot));
    CHECK(mesh_graph_add(graph, &grouped_sum_request, &slot, 1, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, operands, 1, NULL, &plan));
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    if (!strstr(explanation.data, "implementation=S16.grouped.sum.v1")) exit(2);
    printf("route=%s\n", grouped_sum_pin);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(input);
    CHECK(mesh_context_destroy(ctx));
}

static void grouped_sum_adjacent(const char *label, const GroupedSumFixture *test, CpWorkLimit cap,
                                 CpWorkLimit factored, CpWorkLimit explicit, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const CpWorkTrial direct = grouped_sum_mesh_at_cap(test, true, cap).trial,
                      routed = grouped_sum_mesh_at_cap(test, false, cap).trial;
    const MeshApiStatus a = grouped_sum_reference_at_cap(test, false, factored, cap),
                        b = grouped_sum_reference_at_cap(test, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_grouped_sum_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " factored=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, cp_cap_status(a), cp_cap_status(b),
           cp_cap_status(direct.status), cp_cap_status(routed.status), direct.stage, routed.stage);
}

static void grouped_sum_work_case(const GroupedSumProfile *profile, uint32_t seed)
{
    const double start = now();
    GroupedSumFixture test = grouped_sum_fixture(profile, seed);
    const double construction = now() - start;
    test.expected = grouped_sum_histogram(&test);
    const CpWorkLimit factored = grouped_sum_reference_limit(&test, false), explicit = grouped_sum_reference_limit(&test, true);
    const CpWorkLimit search = {UINT32_MAX, GROUPED_SUM_CAP_BYTES};
    const size_t pin_work = grouped_sum_minimum(&test, true, search, false), auto_work = grouped_sum_minimum(&test, false, search, false);
    const size_t work = cp_cap_max(cp_cap_max(pin_work, auto_work), cp_cap_max(factored.work, explicit.work));
    const CpWorkLimit search_bytes = {work, search.bytes};
    const size_t pin_bytes = grouped_sum_minimum(&test, true, search_bytes, true),
                 auto_bytes = grouped_sum_minimum(&test, false, search_bytes, true);
    const CpWorkLimit cap = {work, cp_cap_max(cp_cap_max(pin_bytes, auto_bytes), cp_cap_max(factored.bytes, explicit.bytes))};
    grouped_sum_explain(&test, search);
    GroupedSumTrial paths[2];
    BenchSeries baseline[2] = {0}, times[2][3] = {0};
    MeshApiStatus status[2];
    MEASURE_SET(true,
        MEASURE(baseline[0], status[0], grouped_sum_reference_at_cap(&test, false, factored, cap)),
        MEASURE(baseline[1], status[1], grouped_sum_reference_at_cap(&test, true, explicit, cap)),
        MEASURE_PHASES(NULL, times[0], 3, paths[0], paths[0].trial.status, grouped_sum_mesh_at_cap(&test, true, cap),
                       paths[0].times[0], paths[0].times[1], paths[0].times[2]),
        MEASURE_PHASES(NULL, times[1], 3, paths[1], paths[1].trial.status, grouped_sum_mesh_at_cap(&test, false, cap),
                       paths[1].times[0], paths[1].times[1], paths[1].times[2]));
    CHECK(status[0]);
    CHECK(status[1]);
    CHECK(paths[0].trial.status);
    CHECK(paths[1].trial.status);
    char label[128];
    snprintf(label, sizeof label, "groups=%zu axes=%zu bits=%zu seed=%" PRIu32 " logical=%zu",
             test.group_count, test.axes, paths[0].bits, seed, test.coordinates);
    printf("work_caps_grouped_sum %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=i64:%zu result=%" PRId64
           " factored=ok explicit=ok direct=ok routed=ok input_bytes=%zu stored_bytes=%zu construction_us=%.3f"
           " factored_upper_work=%zu explicit_upper_work=%zu factored_upper_bytes=%zu explicit_upper_bytes=%zu"
           " direct_min_work=%zu routed_min_work=%zu direct_min_bytes=%zu routed_min_bytes=%zu",
           label, cap.work, cap.bytes, sizeof test.expected, test.expected, grouped_sum_resident(),
           paths[0].stored, construction * 1e6, factored.work, explicit.work, factored.bytes, explicit.bytes,
           pin_work, auto_work, pin_bytes, auto_bytes);
    report_series("factored", &baseline[0]);
    report_series("explicit", &baseline[1]);
    const char *names[] = {"direct", "routed"}, *stages[] = {"import", "sum", "decode"};
    for (size_t path = 0; path < 2; ++path) {
        const CpWorkTrial *trial = &paths[path].trial;
        printf(" %s_work=%zu %s_peak_bytes=%zu %s_import_work=%zu %s_sum_work=%zu %s_decode_work=%zu",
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
    grouped_sum_adjacent(label, &test, cap, factored, explicit, false);
    grouped_sum_adjacent(label, &test, cap, factored, explicit, true);
}

static void run_grouped_sum_work_cap_comparisons(void)
{
    const GroupedSumProfile profiles[] = {
        {1, {4}, {2}, 4}, {2, {4, 3}, {3, 2}, 7}, {4, {1, 3, 5, 4}, {2, 3, 2, 3}, 10},
    };
    for (uint32_t seed = 1; seed <= seed_count; ++seed)
        for (size_t profile = 0; profile < sizeof profiles / sizeof *profiles; ++profile)
            grouped_sum_work_case(&profiles[profile], seed);
}
