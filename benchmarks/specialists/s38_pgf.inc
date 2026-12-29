typedef struct {
    const MeshBernoulliPgfInput *input;
    PgfFixture fixture;
    MeshRequest request;
    const char *expected;
    size_t cutoff, scale_bits, output_bytes, resident;
} PgfWorkCase;

static RecurrenceWorkCap pgf_reference_cap(const PgfWorkCase *test, bool explicit)
{
    const size_t groups = test->input->groups, trials = (size_t)test->fixture.trials;
    const size_t size = test->cutoff + 1;
    const size_t distribution = (PGF_MAX_CUTOFF + 1) * sizeof(uint64_t);
    /* The fixtures have at most 36 denominator bits. Price the fixed-width
     * convolution or per-trial update, preparation of explicit trials, and
     * writing the reduced signed-rational representation. */
    const size_t scratch = explicit ? distribution + trials * sizeof(TrialWeights) : 2 * distribution;
    const size_t calculation = explicit ? trials * (48 + 48 * size) + scratch
        : groups * (2 * distribution + 48 * size * size) + 48 * trials * size;
    return (RecurrenceWorkCap){256 + calculation + 4096 + test->output_bytes,
                              test->resident + scratch + CANONICAL_BYTES + 64};
}

static MeshApiStatus pgf_reference_at_cap(const PgfWorkCase *test, bool explicit, RecurrenceWorkCap cap)
{
    const RecurrenceWorkCap needed = pgf_reference_cap(test, explicit);
    if (cap.work < needed.work || cap.bytes < needed.bytes) return MESH_BUDGET;
    const int64_t value = explicit ? pgf_explicit(&test->fixture, test->input->groups, test->cutoff)
                                   : pgf_grouped(&test->fixture, test->input->groups, test->cutoff);
    char decoded[CANONICAL_BYTES];
    const size_t length = recurrence_cap_write_fraction(decoded, value, test->scale_bits - 1);
    if (length != test->output_bytes || memcmp(decoded, test->expected, length)) exit(2);
    return MESH_OK;
}

static RecurrenceWorkTrial pgf_mesh_at_cap(const PgfWorkCase *test, bool pin, RecurrenceWorkCap cap)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.output_bytes = test->output_bytes;
    config.budget.resident_bytes = test->resident;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *answer = NULL;
    MeshBlob blob = {0};
    RecurrenceWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "distribution.bernoulli_pgf@1", test->input, sizeof *test->input, &model);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && model) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {model};
        trial.stage = "cdf";
        trial.status = pin ? mesh_call_specialist(ctx, "S38.pgf.cdf_prefix.v1", &test->request, args, 1, NULL, &answer)
                           : mesh_call(ctx, &test->request, args, 1, NULL, &answer);
        trial.evaluating = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status != MESH_OK && answer) exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "export";
        trial.status = mesh_value_export(ctx, answer, "text/canonical", NULL, 0, &blob);
        trial.exporting = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (blob.size != test->output_bytes || memcmp(blob.data, test->expected, blob.size)) exit(2);
            trial.stage = "complete";
        } else if (blob.data || blob.size || blob._owned) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? test->output_bytes : 0)) exit(2);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(answer);
        mesh_value_release(model);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t pgf_mesh_minimum(const PgfWorkCase *test, bool pin, RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(pgf_mesh_at_cap(test, pin, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (pgf_mesh_at_cap(test, pin, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static size_t pgf_shared_work(const PgfWorkCase *test, RecurrenceWorkCap cap, size_t reference_work)
{
    return recurrence_cap_max(reference_work, recurrence_cap_max(pgf_mesh_minimum(test, true, cap, false),
                                                                  pgf_mesh_minimum(test, false, cap, false)));
}

static void pgf_work_cap_case(size_t groups, size_t trials, size_t cutoff, unsigned bits, uint32_t seed)
{
    enum { MAX_GROUPS = 4, MAX_TRIALS = 12 };
    if (!groups || groups > MAX_GROUPS || trials < groups || trials > MAX_TRIALS ||
        !bits || bits > 3 || !cutoff || cutoff + 1 >= trials || seed < 1 || seed > 3) exit(2);
    cutoff = cutoff - 1 + (seed - 1);
    const uint64_t scale = UINT64_C(1) << bits;
    MeshBernoulliGroup rows[MAX_GROUPS];
    uint32_t rng = seed;
    for (size_t g = 0; g < groups; ++g) {
        rows[g].repeat = trials / groups + (g < trials % groups);
        rows[g].numerator = 1 + (matrix_word(&rng) >> 10) % (scale - 1);
        rows[g].denominator = scale;
    }

    /* Sum the exact weights of the success patterns directly as a check on
     * both polynomial coefficient methods. The complete mass fits in i64. */
    uint64_t total = 0;
    const size_t assignments = (size_t)1 << trials;
    for (size_t word = 0; word < assignments; ++word) {
        size_t successes = 0, i = 0;
        uint64_t weight = 1;
        for (size_t g = 0; g < groups; ++g)
            for (uint64_t j = 0; j < rows[g].repeat; ++j, ++i) {
                const bool yes = (word >> i) & 1;
                successes += yes;
                weight *= yes ? rows[g].numerator : scale - rows[g].numerator;
            }
        if (successes <= cutoff) total += weight;
    }
    char expected[CANONICAL_BYTES];
    const size_t scale_bits = trials * bits;
    fraction_text(expected, (int64_t)total, UINT64_C(1) << scale_bits);
    const MeshBernoulliPgfInput input = {groups, rows};
    const MeshAttr at = {.key = "k", .kind = MESH_ATTR_U64, .as.u64 = cutoff};
    const PgfWorkCase test = {&input, {rows, trials}, {"distribution.cdf_prefix", &at, 1}, expected,
                             cutoff, scale_bits, strlen(expected),
                             sizeof input + sizeof rows + sizeof at + sizeof expected};
    const RecurrenceWorkCap grouped = pgf_reference_cap(&test, false), explicit = pgf_reference_cap(&test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, 2 * 1024 * 1024};
    const size_t reference_work = recurrence_cap_max(grouped.work, explicit.work);
    const RecurrenceWorkCap fixed = {pgf_shared_work(&test, search, reference_work), search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(grouped.bytes, explicit.bytes),
        recurrence_cap_max(pgf_mesh_minimum(&test, true, fixed, true),
                           pgf_mesh_minimum(&test, false, fixed, true)));
    const size_t work = pgf_shared_work(&test, (RecurrenceWorkCap){fixed.work, bytes}, reference_work);
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed_probe = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        RecurrenceWorkTrial direct = {.status = MESH_INTERNAL};
        RecurrenceWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, pgf_mesh_at_cap(&test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, pgf_mesh_at_cap(&test, false, cap)),
            MEASURE(samples.structured, a, pgf_reference_at_cap(&test, false, cap)),
            MEASURE(samples.explicit_job, b, pgf_reference_at_cap(&test, true, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed_probe) bench_finish_probe();
        if (!fixed_probe && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_pgf_cdf%s groups=%zu trials=%zu cutoff=%zu bits=%u seed=%u model=mesh.work.v1"
               " limit=%s work_cap=%zu byte_cap=%zu output=canonical:%zu result=%s"
               " grouped=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s"
               " grouped_upper_work=%zu explicit_upper_work=%zu grouped_upper_bytes=%zu explicit_upper_bytes=%zu"
               " direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_cdf_work=%zu direct_export_work=%zu"
               " routed_import_work=%zu routed_cdf_work=%zu routed_export_work=%zu\n",
               edge ? "_adjacent" : "", groups, trials, cutoff, bits, (unsigned)seed,
               edge == 1 ? "work" : edge == 2 ? "bytes" : "common", cap.work, cap.bytes, test.output_bytes, expected,
               recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage, grouped.work, explicit.work,
               grouped.bytes, explicit.bytes, direct.work, routed.work, direct.peak, routed.peak,
               direct.importing, direct.evaluating, direct.exporting, routed.importing, routed.evaluating, routed.exporting);
        if (!edge) bench_timing_next_row();
    }
}

static void run_pgf_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        pgf_work_cap_case(2, 4, 2, 1, seed);
        pgf_work_cap_case(3, 8, 3, 2, seed);
        pgf_work_cap_case(4, 12, 5, 3, seed);
    }
}
