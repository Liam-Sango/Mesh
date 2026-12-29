enum { STAT_CAP_DIMENSION = 4, STAT_CAP_PAIRS = 4 };

typedef struct {
    const MeshStatsInput *input;
    const int64_t *expected;
    size_t rows, output_bytes, resident;
} StatsWorkCase;

static RecurrenceWorkCap stats_reference_cap(const StatsWorkCase *test, bool explicit)
{
    const size_t dimension = test->input->dimensions;
    const size_t scan_rows = explicit ? test->rows : test->input->groups;
    const size_t expanded = explicit ? test->rows * dimension * sizeof(int64_t) : 0;
    const size_t packed_output = STAT_CAP_DIMENSION * (1 + STAT_CAP_DIMENSION) * sizeof(int64_t);
    /* Include explicit row writes, each fixed-width arithmetic row scan,
     * and storage for the same signed integer mean and covariance. */
    const size_t work = 256 + expanded + 64 * scan_rows * dimension * (dimension + 1) + test->output_bytes;
    return (RecurrenceWorkCap){work, test->resident + expanded + packed_output};
}

static MeshApiStatus stats_reference_at_cap(const StatsWorkCase *test, bool explicit, RecurrenceWorkCap cap)
{
    const RecurrenceWorkCap needed = stats_reference_cap(test, explicit);
    if (cap.work < needed.work || cap.bytes < needed.bytes) return MESH_BUDGET;
    const MeshStatsInput *input = test->input;
    int64_t actual[STAT_CAP_DIMENSION * (1 + STAT_CAP_DIMENSION)];
    const size_t dimension = input->dimensions;
    if (explicit) {
        int64_t *expanded = malloc(test->rows * dimension * sizeof *expanded);
        if (!expanded) exit(1);
        size_t next = 0;
        for (size_t g = 0; g < input->groups; ++g)
            for (uint64_t r = 0; r < input->repeats[g]; ++r, ++next)
                memcpy(expanded + next * dimension, input->rows + g * dimension, dimension * sizeof *expanded);
        centered_moments(expanded, NULL, test->rows, dimension, actual);
        free(expanded);
    } else {
        centered_moments(input->rows, input->repeats, input->groups, dimension, actual);
    }
    if (memcmp(actual, test->expected, test->output_bytes)) exit(2);
    return MESH_OK;
}

static RecurrenceWorkTrial stats_mesh_at_cap(const StatsWorkCase *test, bool pin, RecurrenceWorkCap cap)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.output_bytes = test->output_bytes;
    config.budget.resident_bytes = test->resident;
    MeshContext *ctx = NULL;
    MeshValue *summary = NULL, *answer = NULL;
    RecurrenceWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "stats.weighted_summary@1", test->input, sizeof *test->input, &summary);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && summary) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {summary};
        const MeshRequest moments = {.operation_id = "distribution.moments12"};
        trial.stage = "moments";
        trial.status = pin ? mesh_call_specialist(ctx, "S39.stats.moments12.v1", &moments, args, 1, NULL, &answer)
                           : mesh_call(ctx, &moments, args, 1, NULL, &answer);
        trial.evaluating = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status != MESH_OK && answer) exit(2);
    }
    size_t emitted = 0;
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work, dim = test->input->dimensions;
        const size_t lengths[] = {dim, dim * dim};
        for (size_t i = 0; i < 2 && trial.status == MESH_OK; ++i) {
            MeshValue *vector = NULL;
            MeshBlob blob = {0};
            trial.stage = i ? "covariance" : "mean";
            trial.status = mesh_tuple_get(ctx, answer, i, &vector);
            if (trial.status == MESH_OK)
                trial.status = mesh_value_export(ctx, vector, "array/row-major-i64", NULL, 0, &blob);
            if (trial.status == MESH_OK) {
                if (blob.size != lengths[i] * sizeof(int64_t) ||
                    memcmp(blob.data, test->expected + (i ? dim : 0), blob.size)) exit(2);
                emitted += blob.size;
            } else if (blob.data || blob.size || blob._owned) {
                exit(2);
            }
            mesh_blob_release(ctx, &blob);
            mesh_value_release(vector);
        }
        trial.exporting = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) trial.stage = "complete";
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != emitted || (trial.status == MESH_OK && emitted != test->output_bytes)) exit(2);
        mesh_value_release(answer);
        mesh_value_release(summary);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t stats_mesh_minimum(const StatsWorkCase *test, bool pin, RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(stats_mesh_at_cap(test, pin, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (stats_mesh_at_cap(test, pin, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static size_t stats_shared_work(const StatsWorkCase *test, RecurrenceWorkCap cap, size_t reference_work)
{
    return recurrence_cap_max(reference_work, recurrence_cap_max(stats_mesh_minimum(test, true, cap, false),
                                                                  stats_mesh_minimum(test, false, cap, false)));
}

static void stats_work_cap_case(size_t dimension, size_t pairs, unsigned width, uint64_t copies, uint32_t seed)
{
    if (!dimension || dimension > STAT_CAP_DIMENSION || !pairs || pairs > STAT_CAP_PAIRS ||
        (pairs & (pairs - 1)) || width < 4 || width > 8 || !copies || copies > 256) exit(2);
    int64_t rows[2 * STAT_CAP_PAIRS * STAT_CAP_DIMENSION], delta[STAT_CAP_PAIRS][STAT_CAP_DIMENSION];
    int64_t expected[STAT_CAP_DIMENSION * (1 + STAT_CAP_DIMENSION)];
    uint64_t weights[2 * STAT_CAP_PAIRS], repeats[2 * STAT_CAP_PAIRS];
    const size_t groups = 2 * pairs;
    uint32_t rng = seed;
    const uint32_t range = UINT32_C(1) << (width - 3);
    for (size_t i = 0; i < dimension; ++i) {
        expected[i] = (int64_t)((matrix_word(&rng) >> 9) % range) - (int64_t)range / 2;
        for (size_t p = 0; p < pairs; ++p) {
            const int64_t draw = (int64_t)((matrix_word(&rng) >> 8) % range) - (int64_t)range / 2;
            delta[p][i] = 4 * (p || i ? draw : (int64_t)range / 2);
            rows[(2 * p) * dimension + i] = expected[i] + delta[p][i];
            rows[(2 * p + 1) * dimension + i] = expected[i] - delta[p][i];
        }
    }
    /* The symmetric pairs cancel the signed deviations from the center.
     * Their covariance is the mean of the outer products of the deviations. */
    for (size_t i = 0; i < dimension; ++i)
        for (size_t j = 0; j < dimension; ++j) {
            int64_t moment = 0;
            for (size_t p = 0; p < pairs; ++p) moment += delta[p][i] * delta[p][j];
            expected[dimension + i * dimension + j] = moment / (int64_t)pairs;
        }
    int64_t checksum = 0;
    const size_t count = dimension * (1 + dimension);
    for (size_t i = 0; i < count; ++i) checksum += expected[i];
    for (size_t g = 0; g < groups; ++g) {
        weights[g] = 1;
        repeats[g] = copies;
    }
    const MeshStatsInput input = {dimension, groups, rows, weights, repeats};
    const size_t resident = sizeof input + sizeof rows + sizeof weights + sizeof repeats;
    const StatsWorkCase test = {&input, expected, (size_t)copies * groups, count * sizeof(int64_t), resident};
    const RecurrenceWorkCap grouped = stats_reference_cap(&test, false), explicit = stats_reference_cap(&test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, 2 * 1024 * 1024};
    const size_t reference_work = recurrence_cap_max(grouped.work, explicit.work);
    const RecurrenceWorkCap fixed = {stats_shared_work(&test, search, reference_work), search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(grouped.bytes, explicit.bytes),
        recurrence_cap_max(stats_mesh_minimum(&test, true, fixed, true),
                           stats_mesh_minimum(&test, false, fixed, true)));
    const size_t work = stats_shared_work(&test, (RecurrenceWorkCap){fixed.work, bytes}, reference_work);
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed_probe = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        RecurrenceWorkTrial direct = {.status = MESH_INTERNAL};
        RecurrenceWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, stats_mesh_at_cap(&test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, stats_mesh_at_cap(&test, false, cap)),
            MEASURE(samples.structured, a, stats_reference_at_cap(&test, false, cap)),
            MEASURE(samples.explicit_job, b, stats_reference_at_cap(&test, true, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed_probe) bench_finish_probe();
        if (!fixed_probe && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_statistics%s dimension=%zu groups=%zu width=%u seed=%u copies=%" PRIu64
               " records=%zu model=mesh.work.v1 limit=%s work_cap=%zu byte_cap=%zu output=%zu_i64:%zu checksum=%" PRId64
               " grouped=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s"
               " grouped_upper_work=%zu explicit_upper_work=%zu grouped_upper_bytes=%zu explicit_upper_bytes=%zu"
               " direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_moments_work=%zu direct_export_work=%zu"
               " routed_import_work=%zu routed_moments_work=%zu routed_export_work=%zu\n",
               edge ? "_adjacent" : "", dimension, groups, width, (unsigned)seed, copies, test.rows,
               edge == 1 ? "work" : edge == 2 ? "bytes" : "common", cap.work, cap.bytes, count, test.output_bytes,
               checksum, recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage,
               grouped.work, explicit.work, grouped.bytes, explicit.bytes, direct.work, routed.work,
               direct.peak, routed.peak, direct.importing, direct.evaluating, direct.exporting,
               routed.importing, routed.evaluating, routed.exporting);
        if (!edge) bench_timing_next_row();
    }
}

static void run_stats_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        stats_work_cap_case(2, 1, 4, 8, seed);
        stats_work_cap_case(3, 2, 6, 64, seed);
        stats_work_cap_case(4, 4, 8, 256, seed);
    }
}
