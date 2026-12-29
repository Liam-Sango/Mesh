enum { RESPONSE_CAP_PARAMETERS = 6 };

typedef struct {
    MeshRankOneFamilyInput model;
    MeshNumericVectorInput observer;
    ResponseFixture fixture;
    const int64_t *lower;
    uint64_t configuration[RESPONSE_CAP_PARAMETERS];
    size_t resident;
    int64_t expected, selected_update;
} ResponseWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, solving, observing, evaluating, decoding;
} ResponseWorkTrial;

static int64_t response_work_update(const ResponseWorkCase *test)
{
    int64_t update = test->fixture.offset;
    for (size_t i = 0; i < test->model.parameter_count; ++i) {
        if (test->configuration[i] > 1) exit(2);
        const int64_t w = test->fixture.weights[i];
        update += test->configuration[i] ? w : -w;
    }
    return update;
}

static int64_t response_work_dense(const ResponseWorkCase *test, int64_t update)
{
    const size_t n = test->model.dimension;
    if (!n || n > 3) exit(2);
    const ResponseFixture *f = &test->fixture;
    int64_t *matrix = malloc((n * n + n) * sizeof *matrix);
    if (!matrix) exit(1);
    int64_t *solution = matrix + n * n;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) {
            const size_t row = i > j ? i : j, col = i > j ? j : i;
            matrix[i * n + j] = test->lower[row * (row + 1) / 2 + col] + update * f->direction[i] * f->direction[j];
        }
    certified_dense_solve(matrix, f->forcing, n, solution);
    int64_t observation = 0;
    for (size_t i = 0; i < n; ++i) observation += f->direction[i] * solution[i];
    free(matrix);
    return observation;
}

static RecurrenceWorkCap response_work_reference_cap(const ResponseWorkCase *test, bool dense)
{
    const size_t n = test->model.dimension, k = test->model.parameter_count;
    const size_t augmented = n * (n + 1), matrix = n * n + n;
    /* §02 mesh.work.v1 source ceilings. Both jobs validate the identity
     * triangle and evaluate the signed selected update. The conventional
     * reference computes the two rank-one dots, then the exact quotient.
     * The dense method expands every matrix cell and converts each rhs
     * and matrix entry into the augmented system. Reserve full cubic
     * elimination, quadratic pivot scans and swaps, back substitution,
     * rounded proposals followed by a full exact residual, and the final
     * observation dot. Allow 128 per candidate arithmetic, copy or
     * indexed loop visit, with additional fixed proposal/rounding work.
     * Both jobs write the same i64 scalar. */
    const size_t validation = 512 + 48 * (n * (n + 1) / 2 + k);
    const size_t conventional = 96 * n + 128;
    const size_t explicit = 2048 + 128 * (n * n * n + 6 * augmented) + 256 * n;
    const size_t scratch = dense ? matrix * sizeof(int64_t) + augmented * sizeof(double) : 0;
    return (RecurrenceWorkCap){validation + (dense ? explicit : conventional) + sizeof(int64_t),
                               test->resident + scratch + 256 + sizeof(int64_t)};
}

static MeshApiStatus response_work_reference_at_cap(const ResponseWorkCase *test, bool dense, RecurrenceWorkCap bound,
                                                     RecurrenceWorkCap cap, int64_t *out)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    const size_t n = test->model.dimension;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j <= i; ++j)
            if (test->lower[i * (i + 1) / 2 + j] != (i == j)) exit(2);
    const int64_t update = response_work_update(test);
    if (update != test->selected_update || update <= 0) exit(2);
    *out = dense ? response_work_dense(test, update) : response_observation(&test->fixture, n, update);
    return MESH_OK;
}

static MeshApiStatus response_work_reference_trial(const ResponseWorkCase *test, bool dense, RecurrenceWorkCap bound,
                                                    RecurrenceWorkCap cap)
{
    int64_t value = INT64_MIN;
    const MeshApiStatus status = response_work_reference_at_cap(test, dense, bound, cap, &value);
    if (value != (status == MESH_OK ? test->expected : INT64_MIN)) exit(2);
    return status;
}

static MeshApiStatus response_work_mesh_call(MeshContext *ctx, bool pinned, const char *pin, const MeshRequest *request,
                                             MeshValue *first, MeshValue *second, MeshValue **out)
{
    const MeshValue *operands[] = {first, second};
    const size_t count = second ? 2 : 1;
    MeshValue *value = first;
    const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, pin, request, operands, count, NULL, &value)
                                       : mesh_call(ctx, request, operands, count, NULL, &value);
    if (status == MESH_OK) *out = value;
    else if (value != first) exit(2);
    return status;
}

static ResponseWorkTrial response_work_mesh_at_cap(const ResponseWorkCase *test, bool pinned, RecurrenceWorkCap cap)
{
    const MeshRequest solve = {.operation_id = "system.solve_family"}, observe = {.operation_id = "system.observe"};
    const MeshAttr point = {.key = "configuration", .kind = MESH_ATTR_U64_LIST,
                            .as.u64_list = {test->configuration, test->model.parameter_count}};
    const MeshRequest evaluate = {"function.evaluate", &point, 1};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *family = NULL, *row = NULL, *response = NULL, *observed = NULL, *answer = NULL;
    ResponseWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import_family";
        trial.status = mesh_value_import(ctx, "system.rank1_family@1", &test->model, sizeof test->model, &family);
        if (trial.status != MESH_OK && family) exit(2);
        if (trial.status == MESH_OK) {
            trial.stage = "import_observer";
            trial.status = mesh_value_import(ctx, "vector.number@1", &test->observer, sizeof test->observer, &row);
            if (trial.status != MESH_OK && row) exit(2);
        }
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        trial.stage = "solve";
        trial.status = response_work_mesh_call(ctx, pinned, "S27.solve.v1", &solve, family, NULL, &response);
        trial.solving = mesh_context_usage(ctx).charged_work - trial.importing;
        mesh_value_release(family);
        family = NULL;
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "observe";
        trial.status = response_work_mesh_call(ctx, pinned, "S27.observe.v1", &observe, response, row, &observed);
        trial.observing = mesh_context_usage(ctx).charged_work - before;
        mesh_value_release(response);
        mesh_value_release(row);
        response = row = NULL;
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "evaluate";
        trial.status = response_work_mesh_call(ctx, pinned, "S27.observation.evaluate.v1", &evaluate, observed, NULL, &answer);
        trial.evaluating = mesh_context_usage(ctx).charged_work - before;
        mesh_value_release(observed);
        observed = NULL;
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(answer, &info));
        if (info.guarantee != MESH_PRECISION_EXACT || info.domain != MESH_DOMAIN_Q ||
            strcmp(info.format_id, "scalar.rational@1")) exit(2);
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t value = INT64_MIN;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, answer, &value);
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
        if (value != (trial.status == MESH_OK ? test->expected : INT64_MIN)) exit(2);
        if (trial.status == MESH_OK) trial.stage = "complete";
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(answer);
        mesh_value_release(observed);
        mesh_value_release(response);
        mesh_value_release(row);
        mesh_value_release(family);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t response_work_mesh_minimum(const ResponseWorkCase *test, bool pinned, RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(response_work_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (response_work_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void response_observation_work_cap_case(size_t n, size_t k, unsigned width, uint32_t seed)
{
    if (!n || n > 3 || k < 2 || k > RESPONSE_CAP_PARAMETERS || !width || width > 7) exit(2);
    const size_t lower = n * (n + 1) / 2, direction = lower, forcing = direction + n, weights = forcing + n;
    const size_t offset = weights + k, entries = offset + 1;
    MatrixInput input = matrix_input(entries);
    for (size_t i = 1, end = 0; i <= n; ++i) {
        end += i;
        matrix_assign(input, end - 1, 1);
    }
    ResponseWorkCase test = {.lower = input.raw,
                              .resident = sizeof test + 3 * sizeof(MeshRequest) + sizeof(MeshAttr) +
                                          entries * (sizeof *input.raw + sizeof *input.entries + sizeof *input.magnitudes)};
    uint32_t state = seed;
    const uint32_t leading = UINT32_C(1) << (width - 1), largest = 2 * leading - 1;
    int64_t radius = 0;
    for (size_t i = 0; i < k; ++i) {
        const uint32_t draw = matrix_word(&state);
        const int64_t magnitude = i == 0 ? leading + (draw >> 16) % leading : i == 1 ? 1 : 1 + (draw >> 16) % largest;
        const int64_t weight = draw & 128u ? -magnitude : magnitude;
        matrix_assign(input, weights + i, weight);
        test.configuration[i] = (weight < 0) ^ (i == 1 && seed != 2);
        radius += magnitude;
    }
    matrix_assign(input, offset, radius + 1);
    test.selected_update = seed == 2 ? 1 : 3;
    const uint32_t draw = matrix_word(&state);
    const int64_t magnitude = n == 3 && test.selected_update == 3 ? 1 : 1 + (draw >> 16) % 3;
    const int64_t amplitude = seed == 2 ? magnitude : -magnitude;
    const int64_t scale = 1 + (int64_t)n * test.selected_update;
    for (size_t i = 0; i < n; ++i) {
        const int sign = matrix_word(&state) & 128u ? -1 : 1;
        matrix_assign(input, direction + i, sign);
        matrix_assign(input, forcing + i, sign * amplitude * scale);
    }
    test.model = (MeshRankOneFamilyInput){MESH_DOMAIN_Q, n, k, input.entries, input.entries + direction,
                                          input.entries + forcing, input.entries + weights, input.entries[offset]};
    test.observer = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, input.entries + direction};
    test.fixture = (ResponseFixture){input.raw + weights, input.raw + direction, input.raw + forcing, input.raw[offset]};
    /* At the chosen update the signed solution is amplitude*u, because
     * (I+t*u*u^T)u=(1+t*n)u. Its whole observed value is amplitude*n.
     * Offset exceeds the radius, so all configurations are admitted SPD. */
    test.expected = amplitude * (int64_t)n;

    const RecurrenceWorkCap conventional = response_work_reference_cap(&test, false);
    const RecurrenceWorkCap dense = response_work_reference_cap(&test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, 2 * 1024 * 1024};
    const size_t reference_work = recurrence_cap_max(conventional.work, dense.work);
    const size_t initial_work = recurrence_cap_max(reference_work,
        recurrence_cap_max(response_work_mesh_minimum(&test, true, search, false),
                           response_work_mesh_minimum(&test, false, search, false)));
    const RecurrenceWorkCap fixed_work = {initial_work, search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(conventional.bytes, dense.bytes),
        recurrence_cap_max(response_work_mesh_minimum(&test, true, fixed_work, true),
                           response_work_mesh_minimum(&test, false, fixed_work, true)));
    const RecurrenceWorkCap fixed_bytes = {initial_work, bytes};
    const size_t work = recurrence_cap_max(reference_work,
        recurrence_cap_max(response_work_mesh_minimum(&test, true, fixed_bytes, false),
                           response_work_mesh_minimum(&test, false, fixed_bytes, false)));
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        ResponseWorkTrial direct = {.status = MESH_INTERNAL};
        ResponseWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, response_work_mesh_at_cap(&test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, response_work_mesh_at_cap(&test, false, cap)),
            MEASURE(samples.structured, a, response_work_reference_trial(&test, false, conventional, cap)),
            MEASURE(samples.explicit_job, b, response_work_reference_trial(&test, true, dense, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed) bench_finish_probe();
        if (!fixed && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_response_observation%s dimension=%zu parameters=%zu weight_width=%u seed=%" PRIu32
               " update=%" PRId64 " model=mesh.work.v1 limit=%s work_cap=%zu byte_cap=%zu output=i64:8 result=%" PRId64
               " rank_one=%s dense=%s direct=%s routed=%s direct_stage=%s routed_stage=%s"
               " rank_one_upper_work=%zu dense_upper_work=%zu rank_one_upper_bytes=%zu dense_upper_bytes=%zu"
               " direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_solve_work=%zu direct_observe_work=%zu direct_evaluate_work=%zu direct_decode_work=%zu"
               " routed_import_work=%zu routed_solve_work=%zu routed_observe_work=%zu routed_evaluate_work=%zu routed_decode_work=%zu\n",
               edge ? "_adjacent" : "", n, k, width, seed, test.selected_update,
               edge == 1 ? "work" : edge == 2 ? "bytes" : "common", cap.work, cap.bytes, test.expected,
               recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage, conventional.work, dense.work,
               conventional.bytes, dense.bytes, direct.work, routed.work, direct.peak, routed.peak,
               direct.importing, direct.solving, direct.observing, direct.evaluating, direct.decoding,
               routed.importing, routed.solving, routed.observing, routed.evaluating, routed.decoding);
        if (!edge) bench_timing_next_row();
    }
    release_matrix_input(input);
}

static void run_response_observation_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        response_observation_work_cap_case(1, 2, 3, seed);
        response_observation_work_cap_case(2, 6, 7, seed);
        response_observation_work_cap_case(3, 4, 2, seed);
    }
}
