enum { CONTROL_COUNT_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct {
    MeshControlXorInput map;
    MeshConstraintsInput input, output;
    MeshRequest request;
    size_t resident;
    int64_t expected;
} ControlCountCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, counting, decoding;
} ControlCountTrial;

static int64_t control_cap_count_contexts(const ControlCountCase *test)
{
    const MeshControlXorInput *map = &test->map;
    const size_t shared = test->input.rows, contexts = (size_t)1 << map->k;
    const uint64_t difference = *test->input.bias ^ *test->output.bias;
    for (size_t i = 0; i < shared; ++i)
        if (test->input.matrix[i] != test->output.matrix[i]) exit(2);
    size_t eligible = 0;
    for (size_t s = 0; s < contexts; ++s) {
        bool valid = true;
        for (size_t i = 0; i < shared && valid; ++i)
            valid = parity_word(test->input.matrix[i] & map->masks[s]) == ((difference >> i) & 1u);
        eligible += valid;
    }
    /* The control, input and target-only equations have distinct pivots.
     * In a compatible context the duplicate target rows add no rank. */
    const size_t free_axes = map->n - map->k - test->output.rows;
    return (int64_t)eligible * (INT64_C(1) << free_axes);
}

static bool control_cap_satisfies(const MeshConstraintsInput *constraints, uint64_t point)
{
    for (size_t i = 0; i < constraints->rows; ++i)
        if (parity_word(constraints->matrix[i] & point) != ((*constraints->bias >> i) & 1u)) return false;
    return true;
}

static int64_t control_cap_count_assignments(const ControlCountCase *test)
{
    const MeshControlXorInput *map = &test->map;
    const uint64_t assignments = UINT64_C(1) << map->n;
    int64_t count = 0;
    for (uint64_t x = 0; x < assignments; ++x) {
        if (!control_cap_satisfies(&test->input, x)) continue;
        size_t s = 0;
        for (size_t i = 0; i < map->k; ++i)
            s |= (size_t)parity_word(map->control[i] & x) << i;
        count += control_cap_satisfies(&test->output, x ^ map->masks[s]);
    }
    return count;
}

static RecurrenceWorkCap control_reference_cap(const ControlCountCase *test, bool enumerate)
{
    const size_t axes = test->map.n, k = test->map.k;
    const size_t contexts = (size_t)1 << k, assignments = (size_t)1 << axes;
    const size_t x_rows = test->input.rows, y_rows = test->output.rows;
    /* §02 mesh.work.v1 source-level ceilings. A parity visit on one packed
     * row takes at most axes iterations, with up to eight word operations
     * and branches per iteration. Each row or control test also allows 64
     * units for indexing, loop and result checks. Charge all possible tests
     * even when the implementation short-circuits a failed constraint. The
     * per-point allowance covers walking the assignments or contexts,
     * fetching the mask and accumulating the count. The fixed allowance
     * covers setup and writing the eight-byte scalar. No table is created. */
    const size_t row_work = 64 + 8 * axes;
    const size_t computation = enumerate ? assignments * (128 + (k + x_rows + y_rows) * row_work)
                                         : 32 * x_rows + contexts * (64 + x_rows * row_work);
    return (RecurrenceWorkCap){128 + computation + sizeof(int64_t), test->resident + 192 + sizeof(int64_t)};
}

static MeshApiStatus control_reference_at_cap(const ControlCountCase *test, bool enumerate,
                                               RecurrenceWorkCap required, RecurrenceWorkCap cap)
{
    if (cap.work < required.work || cap.bytes < required.bytes) return MESH_BUDGET;
    const int64_t count = enumerate ? control_cap_count_assignments(test) : control_cap_count_contexts(test);
    if (count != test->expected) exit(2);
    return MESH_OK;
}

static ControlCountTrial control_mesh_at_cap(const ControlCountCase *test, bool pinned, RecurrenceWorkCap cap,
                                             size_t output_bytes)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = output_bytes;
    MeshContext *ctx = NULL;
    MeshValue *values[3] = {0}, *result = NULL;
    ControlCountTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        const char *formats[] = {"bool.control_xor@1", "bool.constraints@1", "bool.constraints@1"};
        const char *stages[] = {"import_map", "import_input", "import_output"};
        const void *inputs[] = {&test->map, &test->input, &test->output};
        const size_t sizes[] = {sizeof test->map, sizeof test->input, sizeof test->output};
        for (size_t i = 0; i < 3 && trial.status == MESH_OK; ++i) {
            trial.stage = stages[i];
            trial.status = mesh_value_import(ctx, formats[i], inputs[i], sizes[i], &values[i]);
            if (trial.status != MESH_OK && values[i]) exit(2);
        }
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {values[0], values[1], values[2]};
        MeshValue *answer = values[0];
        const MeshAccounting before = mesh_context_usage(ctx);
        trial.stage = "count";
        trial.status = pinned ? mesh_call_specialist(ctx, "S12.control.count_constraints.v1", &test->request, args, 3, NULL, &answer)
                              : mesh_call(ctx, &test->request, args, 3, NULL, &answer);
        const MeshAccounting after = mesh_context_usage(ctx);
        trial.counting = after.charged_work - before.charged_work;
        if (trial.status == MESH_OK) result = answer;
        else if (answer != values[0] || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes) exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t count = -1;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, result, &count);
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (count != test->expected) exit(2);
            trial.stage = "complete";
        } else if (count != -1) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? sizeof(int64_t) : 0) ||
            mesh_context_diagnostic(ctx).code != trial.status) exit(2);
        mesh_value_release(result);
        for (size_t i = 3; i; --i) mesh_value_release(values[i - 1]);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t control_mesh_minimum(const ControlCountCase *test, bool pinned, RecurrenceWorkCap cap, bool by_bytes)
{
    size_t *limit = by_bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(control_mesh_at_cap(test, pinned, cap, sizeof(int64_t)).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (control_mesh_at_cap(test, pinned, cap, sizeof(int64_t)).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    *limit = hi;
    CHECK(control_mesh_at_cap(test, pinned, cap, sizeof(int64_t)).status);
    --*limit;
    if (control_mesh_at_cap(test, pinned, cap, sizeof(int64_t)).status != MESH_BUDGET) exit(2);
    return hi;
}

static void control_cap_comparisons(const char *label, const ControlCountCase *test, double construction)
{
    const RecurrenceWorkCap structured = control_reference_cap(test, false), explicit = control_reference_cap(test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, CONTROL_COUNT_SEARCH_BYTES};
    const size_t direct_min_work = control_mesh_minimum(test, true, search, false);
    const size_t routed_min_work = control_mesh_minimum(test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_min_work, routed_min_work),
                                           recurrence_cap_max(structured.work, explicit.work));
    const RecurrenceWorkCap work_only = {work, search.bytes};
    const size_t direct_min_bytes = control_mesh_minimum(test, true, work_only, true);
    const size_t routed_min_bytes = control_mesh_minimum(test, false, work_only, true);
    const RecurrenceWorkCap common = {work, recurrence_cap_max(recurrence_cap_max(direct_min_bytes, routed_min_bytes),
                                                              recurrence_cap_max(structured.bytes, explicit.bytes))};
    BenchSeries structured_times = {0}, explicit_times = {0}, direct_times = {0}, routed_times = {0};
    ControlCountTrial direct = {0}, routed = {0};
    MeshApiStatus status;
    MEASURE_SET(true,
        MEASURE_CHECKED(structured_times, status, control_reference_at_cap(test, false, structured, common), status),
        MEASURE_CHECKED(explicit_times, status, control_reference_at_cap(test, true, explicit, common), status),
        MEASURE_CHECKED(direct_times, direct, control_mesh_at_cap(test, true, common, sizeof(int64_t)), direct.status),
        MEASURE_CHECKED(routed_times, routed, control_mesh_at_cap(test, false, common, sizeof(int64_t)), routed.status));
    printf("work_caps_control_count %s model=mesh.work.v1 implementation=S12.control.count_constraints.v1"
           " work_cap=%zu byte_cap=%zu output=i64:8 result=%" PRId64 " structured=ok explicit=ok direct=ok routed=ok"
           " fixture_bytes=%zu construction_us=%.3f structured_upper_work=%zu explicit_upper_work=%zu"
           " structured_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
           " direct_import_work=%zu direct_count_work=%zu direct_decode_work=%zu"
           " routed_import_work=%zu routed_count_work=%zu routed_decode_work=%zu",
           label, common.work, common.bytes, test->expected, test->resident, construction * 1e6,
           structured.work, explicit.work, structured.bytes, explicit.bytes, direct_min_work, routed_min_work,
           CONTROL_COUNT_SEARCH_BYTES, direct_min_bytes, routed_min_bytes, direct.work, routed.work, direct.peak, routed.peak,
           direct.importing, direct.counting, direct.decoding, routed.importing, routed.counting, routed.decoding);
    report_series("structured", &structured_times);
    report_series("explicit", &explicit_times);
    report_series("direct_job", &direct_times);
    report_series("routed_job", &routed_times);
    putchar('\n');
    bench_timing_next_row();
    for (size_t edge = 0; edge < 2; ++edge) {
        RecurrenceWorkCap cap = {common.work - (edge == 0), common.bytes - (edge == 1)};
        const bool fixed = edge == 0 && bench_fixed_limits(&cap.work, &cap.bytes);
        direct = control_mesh_at_cap(test, true, cap, sizeof(int64_t));
        routed = control_mesh_at_cap(test, false, cap, sizeof(int64_t));
        const MeshApiStatus a = control_reference_at_cap(test, false, structured, cap);
        const MeshApiStatus b = control_reference_at_cap(test, true, explicit, cap);
        if (fixed) bench_finish_probe();
        if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
        printf("work_caps_control_count_adjacent %s limit=%s work_cap=%zu byte_cap=%zu structured=%s explicit=%s"
               " direct=%s routed=%s direct_stage=%s routed_stage=%s\n", label, edge ? "bytes" : "work",
               cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage);
    }
    direct = control_mesh_at_cap(test, true, common, sizeof(int64_t) - 1);
    routed = control_mesh_at_cap(test, false, common, sizeof(int64_t) - 1);
    if (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET ||
        strcmp(direct.stage, "decode") || strcmp(routed.stage, "decode")) exit(2);
    printf("work_caps_control_count_output %s output_pass_bytes=%zu output_refusal_bytes=%zu direct=budget routed=budget\n",
           label, sizeof(int64_t), sizeof(int64_t) - 1);
}

static void control_count_work_cap_case(size_t axes, size_t k, size_t shared, size_t extra, uint32_t seed)
{
    const size_t output_rows = shared + extra;
    if (!shared || !extra || k < 2 || k + output_rows >= axes || axes > 14) exit(2);
    const double start = now();
    const size_t contexts = (size_t)1 << k;
    const size_t words = axes + k + contexts + 2 * (shared + output_rows) + 2;
    uint64_t *storage = calloc(words, sizeof *storage);
    if (!storage) exit(1);
    uint64_t *axis_ids = storage, *control = axis_ids + axes, *masks = control + k;
    uint64_t *input_ids = masks + contexts, *output_ids = input_ids + shared;
    uint64_t *input_matrix = output_ids + output_rows, *output_matrix = input_matrix + shared;
    uint64_t *input_rhs = output_matrix + output_rows, *output_rhs = input_rhs + 1;
    uint32_t random = seed;
    const size_t rotation = (matrix_word(&random) >> 8) % axes;
    const uint64_t common_bit = UINT64_C(1) << ((axes - 1 + rotation) % axes);
    for (size_t i = 0; i < axes; ++i) axis_ids[i] = 13 + 5 * i;
    for (size_t i = 0; i < k; ++i) control[i] = (UINT64_C(1) << ((i + rotation) % axes)) | common_bit;
    for (size_t i = 0; i < shared; ++i) {
        input_ids[i] = 31 + 7 * i;
        input_matrix[i] = output_matrix[i] = (UINT64_C(1) << ((k + i + rotation) % axes)) | common_bit;
    }
    for (size_t i = 0; i < output_rows; ++i) output_ids[i] = 101 + 11 * i;
    for (size_t i = shared; i < output_rows; ++i)
        output_matrix[i] = (UINT64_C(1) << ((k + i + rotation) % axes)) | control[(i + seed) % k];
    *input_rhs = matrix_word(&random) & ((UINT64_C(1) << shared) - 1);
    *output_rhs = matrix_word(&random) & ((UINT64_C(1) << output_rows) - 1);
    const size_t good = seed == 1 ? contexts - 1 : seed == 2 ? contexts / 2 : k == 4 ? 0 : contexts / 4;
    const size_t stride = (matrix_word(&random) & (contexts - 1)) | 1;
    const size_t shift = matrix_word(&random) & (contexts - 1);
    for (size_t s = 0; s < contexts; ++s) {
        const bool reject = ((s * stride + shift) & (contexts - 1)) >= good;
        const size_t conflicting_row = (matrix_word(&random) >> 8) % shared;
        masks[s] = matrix_word(&random) & ((UINT64_C(1) << axes) - 1);
        for (size_t i = 0; i < shared; ++i) {
            const unsigned want = (unsigned)(((*input_rhs ^ *output_rhs) >> i) & 1u) ^ (reject && i == conflicting_row);
            if (parity_word(input_matrix[i] & masks[s]) != want) masks[s] ^= input_matrix[i] ^ common_bit;
        }
    }

    /* The context permutation selects exactly good compatible contexts.
     * Within each, every assignment of the unused axes uniquely fixes all
     * pivots from Lx=s, Ax=b and the additional target-only equations. */
    const size_t free_axes = axes - k - output_rows;
    const ControlCountCase test = {.map = {axes, k, axis_ids, control, masks},
                                   .input = {shared, axes, axis_ids, input_ids, input_matrix, input_rhs},
                                   .output = {output_rows, axes, axis_ids, output_ids, output_matrix, output_rhs},
                                   .request = {.operation_id = "map.count_constraints"},
                                   .resident = sizeof test + words * sizeof *storage,
                                   .expected = (int64_t)good * (INT64_C(1) << free_axes)};
    const double construction = now() - start;
    char label[256];
    snprintf(label, sizeof label, "axes=%zu assignments=%zu controls=%zu contexts=%zu shared_rows=%zu"
             " target_only=%zu free_axes=%zu feasible_contexts=%zu seed=%" PRIu32,
             axes, (size_t)1 << axes, k, contexts, shared, extra, free_axes, good, seed);
    control_cap_comparisons(label, &test, construction);
    free(storage);
}

static void run_control_count_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        control_count_work_cap_case(7, 2, 1, 1, seed);
        control_count_work_cap_case(10, 4, 2, 2, seed);
        control_count_work_cap_case(14, 5, 3, 3, seed);
    }
}
