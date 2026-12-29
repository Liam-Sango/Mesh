typedef struct {
    LegacyNumericFixture fixture;
    LegacyNumericKind kind;
    LegacyRatio expected;
    double tolerance;
    size_t resident, extent, expanded;
} LegacyNumericWorkCase;

static RecurrenceWorkCap legacy_numeric_reference_cap(const LegacyNumericWorkCase *test, bool explicit)
{
    const bool rayleigh = test->kind == LEGACY_RAYLEIGH;
    const size_t dimension = (size_t)test->fixture.dimension, extent = test->extent;
    /* These finite cases allow fixed-width arithmetic. Charge the checked
     * grouping loop, construction of every expanded cell and the complete
     * dense scan, then storage and work for the same interval result. */
    const size_t compact = 512 + test->fixture.groups * 256;
    const size_t expanded = rayleigh ? 96 * (extent * extent * (dimension + 1) + extent * dimension)
                                      : 256 * extent;
    const size_t scratch = explicit && rayleigh ? 9 * sizeof(LegacyLinearCell) : sizeof(LegacyLinearCell);
    return (RecurrenceWorkCap){compact + (explicit ? expanded + test->expanded : 0),
        test->resident + scratch + sizeof(LegacyRatio) + sizeof(MeshInterval) + (explicit ? test->expanded : 0)};
}

static MeshApiStatus legacy_numeric_reference_at_cap(const LegacyNumericWorkCase *test, bool explicit,
                                                     RecurrenceWorkCap cap)
{
    const RecurrenceWorkCap needed = legacy_numeric_reference_cap(test, explicit);
    if (cap.work < needed.work || cap.bytes < needed.bytes) return MESH_BUDGET;
    LegacyRatio answer;
    if (explicit) {
        void *expanded = malloc(test->expanded);
        if (!expanded) exit(1);
        if (test->kind == LEGACY_RAYLEIGH) legacy_dense_rayleigh(&test->fixture, test->extent, expanded);
        else legacy_expand_factors(&test->fixture, expanded);
        answer = legacy_explicit_numeric(test->kind, test->extent, expanded);
        if (test->kind == LEGACY_SENSITIVITY && test->extent <= 5)
            legacy_check_product_rule(expanded, test->extent, test->expected);
        free(expanded);
    } else {
        answer = legacy_numeric_structured(&test->fixture, test->kind, NULL);
    }
    if (answer.numerator != test->expected.numerator || answer.denominator != test->expected.denominator) exit(2);
    legacy_numeric_check(legacy_numeric_interval(answer), test->expected, test->tolerance,
                         legacy_numeric_pins[test->kind]);
    return MESH_OK;
}

static RecurrenceWorkTrial legacy_numeric_mesh_at_cap(const LegacyNumericWorkCase *test, bool pinned,
                                                       RecurrenceWorkCap cap, size_t output_bytes)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = output_bytes;
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.use_abs_tolerance = true;
    policy.abs_tolerance = test->tolerance;
    const LegacyNumericKind kind = test->kind;
    const LegacyNumericFixture *fixture = &test->fixture;
    const MeshLinearModel linear = {fixture->linear, fixture->groups};
    const MeshCalculusModel calculus = {fixture->calculus, fixture->groups};
    const bool rayleigh = kind == LEGACY_RAYLEIGH;
    const void *descriptor = rayleigh ? (const void *)&linear : (const void *)&calculus;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *result = NULL;
    RecurrenceWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, legacy_numeric_formats[kind], descriptor,
                                         rayleigh ? sizeof linear : sizeof calculus, &model);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && model) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {model};
        trial.stage = "evaluate";
        trial.status = pinned ? mesh_call_specialist(ctx, legacy_numeric_pins[kind], &legacy_numeric_requests[kind],
                                                    args, 1, &policy, &result)
                              : mesh_call(ctx, &legacy_numeric_requests[kind], args, 1, &policy, &result);
        trial.evaluating = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status != MESH_OK && result) exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        MeshInterval answer = {2, 3};
        trial.stage = "decode";
        trial.status = mesh_value_get_interval(ctx, result, &answer);
        trial.exporting = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            legacy_numeric_check(answer, test->expected, test->tolerance, legacy_numeric_pins[kind]);
            trial.stage = "complete";
        } else if (answer.lower != 2 || answer.upper != 3) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting usage = mesh_context_usage(ctx);
        trial.work = usage.charged_work;
        trial.peak = usage.peak_bytes;
        if (strcmp(usage.work_model, "mesh.work.v1") || usage.emitted_bytes != (trial.status == MESH_OK ? sizeof(MeshInterval) : 0) ||
            trial.work > cap.work || trial.peak > cap.bytes) exit(2);
        mesh_value_release(result);
        mesh_value_release(model);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t legacy_numeric_mesh_minimum(const LegacyNumericWorkCase *test, bool pinned,
                                          RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    CHECK(legacy_numeric_mesh_at_cap(test, pinned, cap, sizeof(MeshInterval)).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (legacy_numeric_mesh_at_cap(test, pinned, cap, sizeof(MeshInterval)).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void legacy_numeric_work_cap_case(LegacyNumericKind kind, uint64_t dimension, size_t groups,
                                         unsigned width, int scale, uint32_t seed)
{
    LegacyNumericWorkCase test = {.kind = kind};
    legacy_numeric_fixture(&test.fixture, kind, dimension, groups, width, scale, seed);
    test.resident = sizeof test + legacy_group_bytes(kind, groups) + sizeof(MeshLinearModel) + sizeof(MeshCalculusModel);
    test.expanded = legacy_explicit_bytes(kind, &test.fixture, &test.extent);
    uint64_t absolute_sum;
    test.expected = legacy_numeric_structured(&test.fixture, kind, &absolute_sum);
    test.tolerance = 1e-12 + scalbn((double)absolute_sum / (kind == LEGACY_RAYLEIGH ? 40 : 120), -32);
    const RecurrenceWorkCap grouped = legacy_numeric_reference_cap(&test, false);
    const RecurrenceWorkCap explicit = legacy_numeric_reference_cap(&test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, 4 * 1024 * 1024};
    const size_t work = recurrence_cap_max(recurrence_cap_max(grouped.work, explicit.work),
        recurrence_cap_max(legacy_numeric_mesh_minimum(&test, true, search, false),
                           legacy_numeric_mesh_minimum(&test, false, search, false)));
    const RecurrenceWorkCap fixed = {work, search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(grouped.bytes, explicit.bytes),
        recurrence_cap_max(legacy_numeric_mesh_minimum(&test, true, fixed, true),
                           legacy_numeric_mesh_minimum(&test, false, fixed, true)));
    for (size_t edge = 0; edge < 4; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed_probe = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        const size_t emission = sizeof(MeshInterval) - (edge == 3);
        BenchTimes samples = {0};
        RecurrenceWorkTrial direct = {.status = MESH_INTERNAL};
        RecurrenceWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, legacy_numeric_mesh_at_cap(&test, true, cap, emission)),
            MEASURE_TRIAL(samples.routed, routed, legacy_numeric_mesh_at_cap(&test, false, cap, emission)),
            MEASURE(samples.structured, a, edge == 3 ? MESH_BUDGET : legacy_numeric_reference_at_cap(&test, false, cap)),
            MEASURE(samples.explicit_job, b, edge == 3 ? MESH_BUDGET : legacy_numeric_reference_at_cap(&test, true, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed_probe) bench_finish_probe();
        if ((!fixed_probe && all != (edge == 0)) || (edge == 3 && (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET))) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_legacy_numeric%s implementation=%s model=mesh.work.v1 groups=%zu dimension=%" PRIu64
               " bits=%u scale_exponent=%d seed=%" PRIu32 " limit=%s work_cap=%zu byte_cap=%zu output=interval:%zu"
               " expected=%" PRId64 "/%" PRIu64 " tolerance=%a grouped=%s explicit=%s direct=%s routed=%s"
               " grouped_upper_work=%zu explicit_upper_work=%zu grouped_upper_bytes=%zu explicit_upper_bytes=%zu"
               " direct_stage=%s routed_stage=%s direct_import_work=%zu direct_eval_work=%zu direct_decode_work=%zu"
               " routed_import_work=%zu routed_eval_work=%zu routed_decode_work=%zu direct_peak=%zu routed_peak=%zu\n",
               edge ? "_adjacent" : "", legacy_numeric_pins[kind], groups, dimension, width, scale, seed,
               edge == 1 ? "work" : edge == 2 ? "bytes" : edge == 3 ? "output" : "common", cap.work, cap.bytes,
               emission, test.expected.numerator, test.expected.denominator, test.tolerance, recurrence_cap_status(a),
               recurrence_cap_status(b), recurrence_cap_status(direct.status), recurrence_cap_status(routed.status), grouped.work,
               explicit.work, grouped.bytes, explicit.bytes, direct.stage, routed.stage, direct.importing, direct.evaluating,
               direct.exporting, routed.importing, routed.evaluating, routed.exporting, direct.peak, routed.peak);
        if (!edge) bench_timing_next_row();
    }
    free(test.fixture.linear);
    free(test.fixture.calculus);
}

static void run_legacy_numeric_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        if (variant == 0) {
            legacy_numeric_work_cap_case(LEGACY_RAYLEIGH, 3, 2, 4, 0, seed);
            legacy_numeric_work_cap_case(LEGACY_RAYLEIGH, 6, 3, 9, 24, seed);
            legacy_numeric_work_cap_case(LEGACY_RAYLEIGH, 9, 5, 14, 240, seed);
        } else {
            legacy_numeric_work_cap_case(LEGACY_SENSITIVITY, 5, 2, 4, 0, seed);
            legacy_numeric_work_cap_case(LEGACY_SENSITIVITY, 256, 5, 9, 24, seed);
            legacy_numeric_work_cap_case(LEGACY_SENSITIVITY, 16384, 16, 14, 240, seed);
        }
    }
}
