typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, import_work, count_work, decode_work;
} CountWorkTrial;

typedef struct {
    const char *format, *pin, *operation;
    const void *input;
    size_t input_size, resident;
    int64_t expected;
} CountWorkCase;

static CountWorkTrial count_mesh_at_cap(const CountWorkCase *test, bool pinned, RecurrenceWorkCap cap)
{
    const MeshRequest count = {.operation_id = test->operation};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *result = NULL;
    CountWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, test->format, test->input, test->input_size, &model);
        trial.import_work = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && model) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {model};
        trial.stage = "count";
        trial.status = pinned ? mesh_call_specialist(ctx, test->pin, &count, args, 1, NULL, &result)
                              : mesh_call(ctx, &count, args, 1, NULL, &result);
        trial.count_work = mesh_context_usage(ctx).charged_work - trial.import_work;
        if (trial.status != MESH_OK && result) exit(2);
    }
    if (trial.status == MESH_OK) {
        int64_t decoded = -1;
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, result, &decoded);
        trial.decode_work = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (decoded != test->expected) exit(2);
            trial.stage = "complete";
        } else if (decoded != -1) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(result);
        mesh_value_release(model);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t count_mesh_minimum(const CountWorkCase *test, bool pinned, RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(count_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (count_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static RecurrenceWorkCap count_common_cap(const CountWorkCase *test, RecurrenceWorkCap structured,
                                         RecurrenceWorkCap explicit)
{
    const RecurrenceWorkCap search = {UINT32_MAX, 2 * 1024 * 1024};
    const size_t work = recurrence_cap_max(recurrence_cap_max(structured.work, explicit.work),
        recurrence_cap_max(count_mesh_minimum(test, true, search, false),
                           count_mesh_minimum(test, false, search, false)));
    const RecurrenceWorkCap fixed = {work, search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(structured.bytes, explicit.bytes),
        recurrence_cap_max(count_mesh_minimum(test, true, fixed, true),
                           count_mesh_minimum(test, false, fixed, true)));
    return (RecurrenceWorkCap){work, bytes};
}

static MeshApiStatus constraint_reference_at_cap(const MeshConstraintsInput *input, bool explicit, int64_t expected,
                                                  RecurrenceWorkCap required, RecurrenceWorkCap cap)
{
    if (cap.work < required.work || cap.bytes < required.bytes) return MESH_BUDGET;
    const BinarySystemFixture fixture = {input, true};
    const int64_t value = explicit ? gf2_enumerate(&fixture, input->cols, 1)
                                   : gf2_eliminate_packed(&fixture, input->cols, 1);
    if (value != expected) exit(2);
    return MESH_OK;
}

static void constraint_work_cap_case(size_t cols, size_t rows, size_t rank, uint32_t seed)
{
    enum { MAX_AXES = 16 };
    if (!rank || rank >= rows || rank > cols || rows > MAX_AXES || cols > MAX_AXES) exit(2);
    uint64_t input_ids[MAX_AXES], output_ids[MAX_AXES], matrix[MAX_AXES] = {0}, bias = 0;
    uint32_t rng = seed;
    const size_t rotation = (matrix_word(&rng) >> 4) % cols;
    const uint64_t witness = matrix_word(&rng) & ((UINT64_C(1) << cols) - 1);
    for (size_t i = 0; i < cols; ++i) input_ids[i] = 117 + 7 * i;
    for (size_t i = 0; i < rows; ++i) {
        output_ids[i] = 172 - 3 * i;
        if (i < rank) {
            matrix[i] = UINT64_C(1) << ((i + rotation) % cols);
            for (size_t j = rank; j < cols; ++j)
                if ((matrix_word(&rng) >> 13) & 1u) matrix[i] |= UINT64_C(1) << ((j + rotation) % cols);
        } else {
            for (size_t j = 0; j < rank; ++j)
                if ((matrix_word(&rng) >> 13) & 1u) matrix[i] ^= matrix[j];
        }
    }
    const bool inconsistent = seed == 2;
    if (inconsistent) matrix[rows - 1] = matrix[0];
    for (size_t i = 0; i < rows; ++i)
        if (parity_word(matrix[i] & witness) ^ (inconsistent && i + 1 == rows)) bias |= UINT64_C(1) << i;

    /* The first rank rows have distinct unit pivots in the pivot columns.
     * All remaining rows are combinations, with one contradictory duplicate
     * in the inconsistent fixture. Each free assignment extends uniquely. */
    const int64_t expected = inconsistent ? 0 : INT64_C(1) << (cols - rank);
    const MeshConstraintsInput input = {rows, cols, input_ids, output_ids, matrix, &bias};
    const size_t resident = sizeof input + sizeof input_ids + sizeof output_ids + sizeof matrix + sizeof bias;
    const CountWorkCase test = {"bool.constraints@1", "S11.constraints.count.v1", "constraints.count",
                                &input, sizeof input, resident, expected};
    const size_t scratch = 2 * rows * sizeof(uint64_t);
    /* Source-level ceilings for fixed-width parity, augmented-row copies,
     * pivot scans, row reductions and the final i64 result. */
    const RecurrenceWorkCap elimination = {256 + scratch + 128 * rows * cols + 32 * rows,
                                            resident + scratch + sizeof(int64_t)};
    const RecurrenceWorkCap assignments = {256 + ((size_t)1 << cols) * (32 + 256 * rows),
                                           resident + sizeof(int64_t)};
    const RecurrenceWorkCap common = count_common_cap(&test, elimination, assignments);
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {common.work - (edge == 1), common.bytes - (edge == 2)};
        const bool fixed = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        CountWorkTrial direct = {.status = MESH_INTERNAL};
        CountWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus packed = MESH_INTERNAL;
        MeshApiStatus explicit = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, count_mesh_at_cap(&test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, count_mesh_at_cap(&test, false, cap)),
            MEASURE(samples.structured, packed, constraint_reference_at_cap(&input, false, expected, elimination, cap)),
            MEASURE(samples.explicit_job, explicit, constraint_reference_at_cap(&input, true, expected, assignments, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && packed == MESH_OK && explicit == MESH_OK;
        if (fixed) bench_finish_probe();
        if (!fixed && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_gf2_count%s cols=%zu rows=%zu rank=%zu seed=%u consistent=%s"
               " model=mesh.work.v1 limit=%s work_cap=%zu byte_cap=%zu output=i64:8 result=%" PRId64
               " packed=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s"
               " packed_upper_work=%zu explicit_upper_work=%zu packed_upper_bytes=%zu explicit_upper_bytes=%zu"
               " direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_count_work=%zu direct_decode_work=%zu"
               " routed_import_work=%zu routed_count_work=%zu routed_decode_work=%zu\n",
               edge ? "_adjacent" : "", cols, rows, rank, (unsigned)seed, inconsistent ? "no" : "yes",
               edge == 1 ? "work" : edge == 2 ? "bytes" : "common", cap.work, cap.bytes, expected,
               recurrence_cap_status(packed), recurrence_cap_status(explicit), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage, elimination.work, assignments.work,
               elimination.bytes, assignments.bytes, direct.work, routed.work, direct.peak, routed.peak,
               direct.import_work, direct.count_work, direct.decode_work, routed.import_work, routed.count_work, routed.decode_work);
        if (!edge) bench_timing_next_row();
    }
}

static void run_constraint_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        constraint_work_cap_case(8, 6, 4, seed);
        constraint_work_cap_case(12, 10, 8, seed);
        constraint_work_cap_case(16, 14, 11, seed);
    }
}
