enum { INTERACTION_CAP_VERTICES = 24, INTERACTION_CAP_EDGES = 36, INTERACTION_CAP_VARIABLES = 4,
       INTERACTION_CAP_BYTES = 2 * 1024 * 1024 };

typedef struct {
    MeshNilpotentFamilyInput family;
    MeshNilpotentEdgeInput edges[INTERACTION_CAP_EDGES];
    MeshNumberInput forcing[INTERACTION_CAP_VERTICES];
    uint32_t magnitudes[INTERACTION_CAP_VERTICES + INTERACTION_CAP_EDGES];
    uint64_t layers[INTERACTION_CAP_VERTICES];
    uint64_t numerators[INTERACTION_CAP_VARIABLES], denominators[INTERACTION_CAP_VARIABLES];
    InteractionReuseFixture reference;
    MeshAttr attrs[2];
    MeshRequest expectation;
    int64_t expected[INTERACTION_CAP_VERTICES];
} InteractionCapFixture;

typedef struct {
    CpWorkTrial trial;
    size_t solve, stored, supports, response_bits;
    double times[4];
} InteractionCapTrial;

static const MeshRequest interaction_cap_solve = {.operation_id = "system.solve_family"};
static const char interaction_cap_solve_pin[] = "S29.layered.solve.v1";
static const char interaction_cap_mean_pin[] = "S29.layered.expectation.v1";

static void interaction_cap_fixture(InteractionCapFixture *f, size_t layer_size, size_t depth, unsigned width, uint32_t seed)
{
    const size_t vertices = layer_size * (depth + 1), count = 2 * layer_size * depth, variables = depth + 1;
    if (layer_size < 2 || !depth || vertices > INTERACTION_CAP_VERTICES || count > INTERACTION_CAP_EDGES ||
        variables > INTERACTION_CAP_VARIABLES || width < 3 || width > 6) exit(2);
    *f = (InteractionCapFixture){0};
    f->family = (MeshNilpotentFamilyInput){MESH_DOMAIN_Z, vertices, variables, depth, f->layers, f->forcing, f->edges, count};
    f->reference = (InteractionReuseFixture){&f->family, f->numerators, f->denominators, 2, 1};
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    uint32_t random = seed;
    for (size_t v = 0; v < variables; ++v) {
        f->denominators[v] = 4;
        f->numerators[v] = 1 + (matrix_word(&random) >> 16) % 3;
    }
    for (size_t i = 0; i < vertices; ++i) {
        f->layers[i] = i / layer_size;
        const uint32_t magnitude = i ? 1 + (matrix_word(&random) >> 16) % largest : largest;
        interaction_entry(&f->forcing[i], &f->magnitudes[i], magnitude, &random);
    }
    for (size_t row = 0; row < vertices - layer_size; ++row) {
        const size_t layer = row / layer_size, next = (layer + 1) * layer_size;
        const size_t shift = (matrix_word(&random) >> 16) % layer_size;
        for (size_t edge = 0; edge < 2; ++edge) {
            const size_t slot = 2 * row + edge;
            const size_t variable = edge ? layer + 1 : 0;
            f->edges[slot] = (MeshNilpotentEdgeInput){.row = row, .col = next + (row + shift + edge) % layer_size,
                                                       .variable = variable};
            const uint32_t scale = (uint32_t)f->denominators[variable];
            const uint32_t magnitude = scale * (1 + (matrix_word(&random) >> 16) % (largest / scale));
            interaction_entry(&f->edges[slot].coefficient, &f->magnitudes[vertices + slot], magnitude, &random);
        }
    }
    f->attrs[0] = (MeshAttr){"numerators", MESH_ATTR_U64_LIST, {.u64_list = {f->numerators, variables}}};
    f->attrs[1] = (MeshAttr){"denominators", MESH_ATTR_U64_LIST, {.u64_list = {f->denominators, variables}}};
    f->expectation = (MeshRequest){"distribution.expectation", f->attrs, 2};
}

static int64_t interaction_cap_paths(const InteractionCapFixture *f, size_t row, uint64_t support, int64_t weight)
{
    /* Independent path sums include a probability on the first use of a
     * variable. Each edge is scaled by its denominator, so the response
     * remains integral even when a path repeats the shared variable. */
    int64_t result = weight * interaction_int(&f->forcing[row]);
    for (size_t i = 0; i < f->family.edge_count; ++i) {
        const MeshNilpotentEdgeInput *edge = &f->edges[i];
        if (edge->row != row) continue;
        const size_t v = edge->variable;
        const uint64_t flag = UINT64_C(1) << v;
        int64_t factor = interaction_int(&edge->coefficient);
        if (!(support & flag)) {
            const int64_t denominator = (int64_t)f->denominators[v];
            if (factor % denominator) exit(2);
            factor = (factor / denominator) * (int64_t)f->numerators[v];
        }
        result += interaction_cap_paths(f, edge->col, support | flag, weight * factor);
    }
    return result;
}

static size_t interaction_cap_output(const InteractionCapFixture *f)
{
    return f->family.dimension * sizeof(int64_t);
}

static size_t interaction_cap_resident(void)
{
    return sizeof(InteractionCapFixture) + sizeof interaction_cap_solve;
}

static CpWorkLimit interaction_cap_reference_limit(const InteractionCapFixture *f, bool explicit)
{
    const size_t n = f->family.dimension, edges = f->family.edge_count, variables = f->family.variable_count;
    const size_t output = interaction_cap_output(f), dense = explicit ? n * n * sizeof(int64_t) : 0;
    /* mesh.work.v1 includes matrix construction/clear, complete response
     * and output decoding. Allow 160 units per typed edge visit, 96
     * per row or probability digit, and 64 per dense matrix multiply/add
     * slot, including reads, writes and control. The conditioning branch
     * runs two sparse substitutions for the reused Boolean variable. */
    const size_t visits = explicit ? (size_t)1 << variables : 2;
    const size_t scan = 160 * edges + 96 * (n + variables) + (explicit ? 64 * n * n : 0);
    return (CpWorkLimit){visits * (scan + dense + 256) + 128 * n + output + 256,
                         interaction_cap_resident() + 2 * INTERACTION_CAP_VERTICES * sizeof(int64_t) + dense + 256};
}

static MeshApiStatus interaction_cap_reference_at_limit(const InteractionCapFixture *f, bool explicit,
                                                         CpWorkLimit need, CpWorkLimit cap)
{
    if (cap.work < need.work || cap.bytes < need.bytes) return MESH_BUDGET;
    /* More than 256 times the largest absolute point response still
     * fits i64. There are at most three edges per path, with fanout two
     * and magnitudes at most 63, and at most four Bernoulli variables. */
    int64_t result[INTERACTION_CAP_VERTICES];
    if (explicit) interaction_reuse_explicit(&f->reference, result);
    else interaction_reuse_conditioned(&f->reference, result);
    if (memcmp(result, f->expected, interaction_cap_output(f))) exit(2);
    sink = result[0];
    return MESH_OK;
}

static MeshApiStatus interaction_cap_context(CpWorkLimit cap, size_t output, MeshContext **ctx)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = interaction_cap_resident();
    config.budget.output_bytes = output;
    return mesh_context_create(&config, ctx);
}

static MeshApiStatus interaction_cap_call(MeshContext *ctx, const MeshRequest *request, const char *pin,
                                          MeshValue *input, bool pinned, MeshValue **out)
{
    const MeshValue *operands[] = {input};
    MeshValue *value = input;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, pin, request, operands, 1, NULL, &value)
                                        : mesh_call(ctx, request, operands, 1, NULL, &value);
    const MeshAccounting after = mesh_context_usage(ctx);
    if (status == MESH_OK) *out = value;
    else if (value != input || before.live_bytes != after.live_bytes || before.emitted_bytes != after.emitted_bytes)
        exit(2);
    return status;
}

static InteractionCapTrial interaction_cap_mesh_at_limit(const InteractionCapFixture *f, bool pinned, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *response = NULL, *answer = NULL;
    InteractionCapTrial run = {0};
    CpWorkTrial *trial = &run.trial;
    const size_t output = interaction_cap_output(f);
    trial->status = interaction_cap_context(cap, output, &ctx);
    trial->stage = "context";
    if (trial->status == MESH_OK) {
        trial->stage = "import";
        const double start = now();
        trial->status = mesh_value_import(ctx, "system.nilpotent_family@1", &f->family, sizeof f->family, &model);
        run.times[0] = now() - start;
        trial->importing = mesh_context_usage(ctx).charged_work;
        if (trial->status != MESH_OK && model) exit(2);
    }
    if (trial->status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial->stage = "solve";
        const double start = now();
        trial->status = interaction_cap_call(ctx, &interaction_cap_solve, interaction_cap_solve_pin, model, pinned, &response);
        run.times[1] = now() - start;
        run.solve = mesh_context_usage(ctx).charged_work - before;
        mesh_value_release(model);
        model = NULL;
    }
    if (trial->status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(response, &info));
        run.stored = info.stored_bytes;
        run.supports = info.terms_upper;
        run.response_bits = info.coefficient_bits_upper;
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial->stage = "expectation";
        const double start = now();
        trial->status = interaction_cap_call(ctx, &f->expectation, interaction_cap_mean_pin, response, pinned, &answer);
        run.times[2] = now() - start;
        trial->summing = mesh_context_usage(ctx).charged_work - before;
        mesh_value_release(response);
        response = NULL;
    }
    if (trial->status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(answer, &info));
        if (info.domain != MESH_DOMAIN_Q || info.guarantee != MESH_PRECISION_EXACT ||
            !info.logical_axis_count_known || info.logical_axis_count != f->family.dimension) exit(2);
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial->stage = "export";
        MeshBlob bytes = {0};
        const double start = now();
        trial->status = mesh_value_export(ctx, answer, "array/row-major-i64", NULL, 0, &bytes);
        run.times[3] = now() - start;
        trial->decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial->status == MESH_OK) {
            if (bytes.size != output || memcmp(bytes.data, f->expected, output)) exit(2);
            trial->stage = "complete";
            mesh_blob_release(ctx, &bytes);
        } else if (bytes.data || bytes.size || bytes._owned) {
            exit(2);
        }
    }
    if (trial->status != MESH_BUDGET) CHECK(trial->status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial->work = used.charged_work;
        trial->peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || used.charged_work > cap.work || used.peak_bytes > cap.bytes ||
            used.emitted_bytes != (trial->status == MESH_OK ? output : 0)) exit(2);
        mesh_value_release(answer);
        mesh_value_release(response);
        mesh_value_release(model);
        CHECK(mesh_context_destroy(ctx));
    }
    return run;
}

static size_t interaction_cap_minimum(const InteractionCapFixture *f, bool pinned, CpWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    const InteractionCapTrial maximum = interaction_cap_mesh_at_limit(f, pinned, cap);
    if (maximum.trial.status != MESH_OK)
        fprintf(stderr, "S29 shared cap rejected n=%zu v=%zu depth=%zu at %s (%zu units)\n",
                f->family.dimension, f->family.variable_count, f->family.max_depth, maximum.trial.stage, maximum.trial.work);
    CHECK(maximum.trial.status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (interaction_cap_mesh_at_limit(f, pinned, cap).trial.status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void interaction_cap_explain_one(MeshContext *ctx, const MeshRequest *request, const char *pin, MeshValue *source)
{
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, output;
    const MeshValue *operands[] = {source};
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &slot));
    CHECK(mesh_graph_add(graph, request, &slot, 1, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, operands, 1, NULL, &plan));
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    char text[96];
    snprintf(text, sizeof text, "implementation=%s", pin);
    if (!strstr(explanation.data, text)) exit(2);
    printf("route=%s\n", pin);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
}

static void interaction_cap_explain(const InteractionCapFixture *f, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *response = NULL;
    CHECK(interaction_cap_context(cap, mesh_config_default().budget.output_bytes, &ctx));
    CHECK(mesh_value_import(ctx, "system.nilpotent_family@1", &f->family, sizeof f->family, &model));
    interaction_cap_explain_one(ctx, &interaction_cap_solve, interaction_cap_solve_pin, model);
    CHECK(interaction_cap_call(ctx, &interaction_cap_solve, interaction_cap_solve_pin, model, true, &response));
    mesh_value_release(model);
    interaction_cap_explain_one(ctx, &f->expectation, interaction_cap_mean_pin, response);
    mesh_value_release(response);
    CHECK(mesh_context_destroy(ctx));
}

static void interaction_cap_adjacent(const char *label, const InteractionCapFixture *f, CpWorkLimit cap,
                                      CpWorkLimit conditioned, CpWorkLimit explicit, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const CpWorkTrial direct = interaction_cap_mesh_at_limit(f, true, cap).trial,
                      routed = interaction_cap_mesh_at_limit(f, false, cap).trial;
    const MeshApiStatus a = interaction_cap_reference_at_limit(f, false, conditioned, cap),
                        b = interaction_cap_reference_at_limit(f, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_interaction_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " conditioned=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, cp_cap_status(a), cp_cap_status(b),
           cp_cap_status(direct.status), cp_cap_status(routed.status), direct.stage, routed.stage);
}

static void interaction_cap_case(size_t layer_size, size_t depth, unsigned bits, uint32_t seed)
{
    const double start = now();
    InteractionCapFixture f;
    interaction_cap_fixture(&f, layer_size, depth, bits, seed);
    const double construction = now() - start;
    uint64_t checksum = 0;
    for (size_t i = 0; i < f.family.dimension; ++i) {
        f.expected[i] = interaction_cap_paths(&f, i, 0, 1);
        checksum = 31 * checksum + (uint64_t)f.expected[i];
    }
    const CpWorkLimit conditioned = interaction_cap_reference_limit(&f, false), explicit = interaction_cap_reference_limit(&f, true);
    const CpWorkLimit search = {UINT32_MAX, INTERACTION_CAP_BYTES};
    const size_t pin_work = interaction_cap_minimum(&f, true, search, false),
                 auto_work = interaction_cap_minimum(&f, false, search, false);
    const size_t work = cp_cap_max(cp_cap_max(pin_work, auto_work), cp_cap_max(conditioned.work, explicit.work));
    const CpWorkLimit search_bytes = {work, search.bytes};
    const size_t pin_bytes = interaction_cap_minimum(&f, true, search_bytes, true),
                 auto_bytes = interaction_cap_minimum(&f, false, search_bytes, true);
    const CpWorkLimit cap = {work, cp_cap_max(cp_cap_max(pin_bytes, auto_bytes), cp_cap_max(conditioned.bytes, explicit.bytes))};
    interaction_cap_explain(&f, search);
    InteractionCapTrial paths[2];
    BenchSeries baseline[2] = {0}, times[2][4] = {0};
    MeshApiStatus status[2];
    MEASURE_SET(true,
        MEASURE(baseline[0], status[0], interaction_cap_reference_at_limit(&f, false, conditioned, cap)),
        MEASURE(baseline[1], status[1], interaction_cap_reference_at_limit(&f, true, explicit, cap)),
        MEASURE_PHASES(NULL, times[0], 4, paths[0], paths[0].trial.status, interaction_cap_mesh_at_limit(&f, true, cap),
                       paths[0].times[0], paths[0].times[1], paths[0].times[2], paths[0].times[3]),
        MEASURE_PHASES(NULL, times[1], 4, paths[1], paths[1].trial.status, interaction_cap_mesh_at_limit(&f, false, cap),
                       paths[1].times[0], paths[1].times[1], paths[1].times[2], paths[1].times[3]));
    CHECK(status[0]);
    CHECK(status[1]);
    CHECK(paths[0].trial.status);
    CHECK(paths[1].trial.status);
    char label[192];
    snprintf(label, sizeof label, "vertices=%zu depth=%zu variables=%zu edges=%zu width=%u seed=%" PRIu32 " assignments=%zu",
             f.family.dimension, depth, f.family.variable_count, f.family.edge_count, bits, seed,
             (size_t)1 << f.family.variable_count);
    printf("work_caps_interaction %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=%zu_i64:%zu checksum=%" PRIu64
           " conditioned=ok explicit=ok direct=ok routed=ok input_bytes=%zu response_bytes=%zu supports=%zu response_bits=%zu"
           " construction_us=%.3f conditioned_upper_work=%zu explicit_upper_work=%zu conditioned_upper_bytes=%zu explicit_upper_bytes=%zu"
           " direct_min_work=%zu routed_min_work=%zu direct_min_bytes=%zu routed_min_bytes=%zu",
           label, cap.work, cap.bytes, f.family.dimension, interaction_cap_output(&f), checksum, interaction_cap_resident(),
           paths[0].stored, paths[0].supports, paths[0].response_bits, construction * 1e6, conditioned.work,
           explicit.work, conditioned.bytes, explicit.bytes, pin_work, auto_work, pin_bytes, auto_bytes);
    report_series("conditioned", &baseline[0]);
    report_series("explicit", &baseline[1]);
    const char *names[] = {"direct", "routed"}, *stages[] = {"import", "solve", "expectation", "export"};
    for (size_t path = 0; path < 2; ++path) {
        const CpWorkTrial *trial = &paths[path].trial;
        printf(" %s_work=%zu %s_peak_bytes=%zu %s_import_work=%zu %s_solve_work=%zu %s_expectation_work=%zu %s_export_work=%zu",
               names[path], trial->work, names[path], trial->peak, names[path], trial->importing,
               names[path], paths[path].solve, names[path], trial->summing, names[path], trial->decoding);
        for (size_t stage = 0; stage < 4; ++stage) {
            char metric[32];
            snprintf(metric, sizeof metric, "%s_%s", names[path], stages[stage]);
            report_series(metric, &times[path][stage]);
        }
    }
    putchar('\n');
    bench_timing_next_row();
    interaction_cap_adjacent(label, &f, cap, conditioned, explicit, false);
    interaction_cap_adjacent(label, &f, cap, conditioned, explicit, true);
}

static void run_interaction_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        interaction_cap_case(2, 2, 3, seed);
        interaction_cap_case(3, 3, 4, seed);
        interaction_cap_case(6, 3, 6, seed);
    }
}
