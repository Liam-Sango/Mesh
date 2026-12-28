enum { MARKOV_REWARD_STATES = 5, MARKOV_REWARD_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct {
    MeshMarkovRationalInput model;
    MeshAttr attributes[4];
    MeshRequest request;
    size_t steps, support, scale, reward_shift, resident, output_bytes;
    char expected[CANONICAL_BYTES];
} MarkovRewardCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, expectation, exporting;
} MarkovRewardTrial;

static int64_t markov_cap_reward(const MarkovRewardCase *test, size_t state)
{
    const uint64_t magnitude = test->attributes[1].as.u64_list.data[state];
    const uint64_t denominator = test->attributes[2].as.u64_list.data[state];
    const int64_t scaled = (int64_t)(magnitude * ((UINT64_C(1) << test->reward_shift) / denominator));
    return test->attributes[3].as.u64_list.data[state] ? -scaled : scaled;
}

static int64_t markov_cap_row_propagation(const MarkovRewardCase *test)
{
    const MeshMarkovRationalInput *input = &test->model;
    const size_t states = input->states, row_bytes = states * sizeof(uint64_t);
    uint64_t row[MARKOV_REWARD_STATES], next[MARKOV_REWARD_STATES];
    memcpy(row, input->initial_numerators, row_bytes);
    for (size_t step = 0; step < test->steps; ++step) {
        memset(next, 0, row_bytes);
        for (size_t i = 0; i < states; ++i)
            for (size_t j = 0; j < states; ++j)
                next[j] += row[i] * input->transition_numerators[i * states + j];
        memcpy(row, next, row_bytes);
    }
    int64_t result = 0;
    for (size_t i = 0; i < states; ++i)
        result += (int64_t)row[i] * markov_cap_reward(test, i);
    return result;
}

static void markov_cap_visit_paths(const MarkovRewardCase *test, size_t state, size_t remaining,
                                   uint64_t weight, int64_t *total)
{
    if (!remaining) {
        *total += (int64_t)weight * markov_cap_reward(test, state);
        return;
    }
    const size_t states = test->model.states;
    const uint64_t *edges = test->model.transition_numerators + state * states;
    for (size_t to = 0; to < states; ++to)
        if (edges[to]) markov_cap_visit_paths(test, to, remaining - 1, weight * edges[to], total);
}

static int64_t markov_cap_path_enumeration(const MarkovRewardCase *test)
{
    int64_t result = 0;
    for (size_t i = 0; i < test->model.states; ++i)
        markov_cap_visit_paths(test, i, test->steps, test->model.initial_numerators[i], &result);
    return result;
}

static int64_t markov_cap_backward_oracle(const MarkovRewardCase *test)
{
    const size_t states = test->model.states;
    int64_t terminal[MARKOV_REWARD_STATES], before[MARKOV_REWARD_STATES];
    for (size_t i = 0; i < states; ++i) terminal[i] = markov_cap_reward(test, i);
    /* Work back from the terminal rewards. Each entry is the conditional
     * expected reward from its state, scaled by one more power of the
     * transition denominator at each step. Apply the initial law last. */
    for (size_t step = 0; step < test->steps; ++step) {
        for (size_t i = 0; i < states; ++i) {
            before[i] = 0;
            for (size_t j = 0; j < states; ++j)
                before[i] += (int64_t)test->model.transition_numerators[i * states + j] * terminal[j];
        }
        memcpy(terminal, before, states * sizeof *terminal);
    }
    int64_t expected = 0;
    for (size_t i = 0; i < states; ++i) expected += (int64_t)test->model.initial_numerators[i] * terminal[i];
    return expected;
}

static size_t markov_cap_path_counts(const MarkovRewardCase *test, size_t *internal)
{
    size_t leaves = test->model.states;
    *internal = 0;
    for (size_t step = 0; step < test->steps; ++step) {
        *internal += leaves;
        leaves *= test->support;
    }
    return leaves;
}

static RecurrenceWorkCap markov_reward_reference_cap(const MarkovRewardCase *test, bool enumerate)
{
    const size_t states = test->model.states, row_bytes = states * sizeof(uint64_t);
    size_t internal;
    const size_t paths = markov_cap_path_counts(test, &internal);
    /* §02 mesh.work.v1 source-level ceilings. Row propagation accounts
     * for row copies/zeroing by byte. Allow 64 units per matrix entry for
     * indexing, loads, multiply/add and loop control. Explicit traversal
     * visits every positive prefix. Allow 64 units per tested successor,
     * including zeros, and 128 per frame for control and leaf reward
     * arithmetic. A leaf's reward lift uses exact fixed-width operations.
     * The final allowance covers the dyadic reduction, both decimal digit
     * sequences, and the actual canonical scalar bytes. */
    const size_t propagation = row_bytes + test->steps * (64 * states * states + 2 * row_bytes + 64) + 128 * states;
    const size_t traversal = 128 * (paths + internal) + 64 * internal * states + 128 * states;
    const size_t workspace = enumerate ? 192 * (test->steps + 2) : 2 * MARKOV_REWARD_STATES * sizeof(uint64_t) + 192;
    return (RecurrenceWorkCap){4096 + (enumerate ? traversal : propagation) + test->output_bytes,
                               test->resident + workspace + CANONICAL_BYTES};
}

static MeshApiStatus markov_reward_reference_at_cap(const MarkovRewardCase *test, bool enumerate,
                                                     RecurrenceWorkCap required, RecurrenceWorkCap cap)
{
    if (cap.work < required.work || cap.bytes < required.bytes) return MESH_BUDGET;
    const int64_t numerator = enumerate ? markov_cap_path_enumeration(test) : markov_cap_row_propagation(test);
    char text[CANONICAL_BYTES];
    const size_t length = recurrence_cap_write_fraction(text, numerator, test->scale - 1);
    if (length != test->output_bytes || memcmp(text, test->expected, length)) exit(2);
    return MESH_OK;
}

static MarkovRewardTrial markov_reward_mesh_at_cap(const MarkovRewardCase *test, bool pinned,
                                                  RecurrenceWorkCap cap, size_t output_bytes)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = output_bytes;
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *result = NULL;
    MeshBlob blob = {0};
    MarkovRewardTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "distribution.markov@1", &test->model, sizeof test->model, &input);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && input) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {input};
        MeshValue *answer = input;
        const MeshAccounting before = mesh_context_usage(ctx);
        trial.stage = "expectation";
        trial.status = pinned ? mesh_call_specialist(ctx, "S37.markov.expectation.v1", &test->request, args, 1, NULL, &answer)
                              : mesh_call(ctx, &test->request, args, 1, NULL, &answer);
        const MeshAccounting after = mesh_context_usage(ctx);
        trial.expectation = after.charged_work - before.charged_work;
        if (trial.status == MESH_OK) result = answer;
        else if (answer != input || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshAccounting before = mesh_context_usage(ctx);
        trial.stage = "export";
        trial.status = mesh_value_export(ctx, result, "text/canonical", NULL, 0, &blob);
        const MeshAccounting after = mesh_context_usage(ctx);
        trial.exporting = after.charged_work - before.charged_work;
        if (trial.status == MESH_OK) {
            if (blob.size != test->output_bytes || memcmp(blob.data, test->expected, blob.size)) exit(2);
            trial.stage = "complete";
        } else if (blob.data || blob.size || blob._owned || after.live_bytes != before.live_bytes ||
                   after.emitted_bytes != before.emitted_bytes) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? test->output_bytes : 0) ||
            mesh_context_diagnostic(ctx).code != trial.status) exit(2);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(result);
        mesh_value_release(input);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t markov_reward_mesh_minimum(const MarkovRewardCase *test, bool pinned, RecurrenceWorkCap cap, bool by_bytes)
{
    size_t *limit = by_bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(markov_reward_mesh_at_cap(test, pinned, cap, test->output_bytes).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (markov_reward_mesh_at_cap(test, pinned, cap, test->output_bytes).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    *limit = hi;
    CHECK(markov_reward_mesh_at_cap(test, pinned, cap, test->output_bytes).status);
    --*limit;
    if (markov_reward_mesh_at_cap(test, pinned, cap, test->output_bytes).status != MESH_BUDGET) exit(2);
    return hi;
}

static void markov_reward_cap_comparisons(const char *label, const MarkovRewardCase *test, double construction)
{
    const RecurrenceWorkCap row = markov_reward_reference_cap(test, false), explicit = markov_reward_reference_cap(test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, MARKOV_REWARD_SEARCH_BYTES};
    const size_t direct_min_work = markov_reward_mesh_minimum(test, true, search, false);
    const size_t routed_min_work = markov_reward_mesh_minimum(test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_min_work, routed_min_work),
                                           recurrence_cap_max(row.work, explicit.work));
    const RecurrenceWorkCap work_only = {work, search.bytes};
    const size_t direct_min_bytes = markov_reward_mesh_minimum(test, true, work_only, true);
    const size_t routed_min_bytes = markov_reward_mesh_minimum(test, false, work_only, true);
    const RecurrenceWorkCap common = {work, recurrence_cap_max(recurrence_cap_max(direct_min_bytes, routed_min_bytes),
                                                              recurrence_cap_max(row.bytes, explicit.bytes))};
    BenchSeries row_times = {0}, explicit_times = {0}, direct_times = {0}, routed_times = {0};
    MarkovRewardTrial direct = {0}, routed = {0};
    MeshApiStatus status;
    MEASURE_SET(true,
        MEASURE_CHECKED(row_times, status, markov_reward_reference_at_cap(test, false, row, common), status),
        MEASURE_CHECKED(explicit_times, status, markov_reward_reference_at_cap(test, true, explicit, common), status),
        MEASURE_CHECKED(direct_times, direct, markov_reward_mesh_at_cap(test, true, common, test->output_bytes), direct.status),
        MEASURE_CHECKED(routed_times, routed, markov_reward_mesh_at_cap(test, false, common, test->output_bytes), routed.status));
    printf("work_caps_markov_reward %s model=mesh.work.v1 implementation=S37.markov.expectation.v1"
           " work_cap=%zu byte_cap=%zu output=canonical_q:%zu result=%s row=ok explicit=ok direct=ok routed=ok"
           " fixture_bytes=%zu construction_us=%.3f row_upper_work=%zu explicit_upper_work=%zu"
           " row_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
           " direct_import_work=%zu direct_expectation_work=%zu direct_export_work=%zu"
           " routed_import_work=%zu routed_expectation_work=%zu routed_export_work=%zu",
           label, common.work, common.bytes, test->output_bytes, test->expected, test->resident, construction * 1e6,
           row.work, explicit.work, row.bytes, explicit.bytes, direct_min_work, routed_min_work,
           MARKOV_REWARD_SEARCH_BYTES, direct_min_bytes, routed_min_bytes, direct.work, routed.work, direct.peak, routed.peak,
           direct.importing, direct.expectation, direct.exporting, routed.importing, routed.expectation, routed.exporting);
    report_series("row", &row_times);
    report_series("explicit", &explicit_times);
    report_series("direct_job", &direct_times);
    report_series("routed_job", &routed_times);
    putchar('\n');
    bench_timing_next_row();
    for (size_t edge = 0; edge < 2; ++edge) {
        RecurrenceWorkCap cap = {common.work - (edge == 0), common.bytes - (edge == 1)};
        const bool fixed = edge == 0 && bench_fixed_limits(&cap.work, &cap.bytes);
        direct = markov_reward_mesh_at_cap(test, true, cap, test->output_bytes);
        routed = markov_reward_mesh_at_cap(test, false, cap, test->output_bytes);
        const MeshApiStatus a = markov_reward_reference_at_cap(test, false, row, cap);
        const MeshApiStatus b = markov_reward_reference_at_cap(test, true, explicit, cap);
        if (fixed) bench_finish_probe();
        if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
        printf("work_caps_markov_reward_adjacent %s limit=%s work_cap=%zu byte_cap=%zu row=%s explicit=%s"
               " direct=%s routed=%s direct_stage=%s routed_stage=%s\n", label, edge ? "bytes" : "work",
               cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage);
    }
    direct = markov_reward_mesh_at_cap(test, true, common, test->output_bytes - 1);
    routed = markov_reward_mesh_at_cap(test, false, common, test->output_bytes - 1);
    if (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET ||
        strcmp(direct.stage, "export") || strcmp(routed.stage, "export")) exit(2);
    printf("work_caps_markov_reward_output %s output_pass_bytes=%zu output_refusal_bytes=%zu direct=budget routed=budget\n",
           label, test->output_bytes, test->output_bytes - 1);
}

static uint64_t markov_cap_split_mass(uint32_t *random, uint64_t mass, size_t more)
{
    return more ? 1 + (matrix_word(random) >> 12) % (mass - more) : mass;
}

static void markov_reward_work_cap_case(size_t states, size_t support, size_t steps, unsigned probability_bits,
                                        unsigned reward_bits, size_t reward_shift, uint32_t seed)
{
    /* All path masses and row partial sums are bounded by their dyadic
     * scale. Every reward has absolute numerator below 2^reward_bits
     * before lifting to 2^reward_shift. The absolute sum of weighted
     * rewards fits in int64_t even before cancellation. */
    if (states < 2 || states > MARKOV_REWARD_STATES || support < 2 || support > states ||
        !steps || steps > 7 || probability_bits > 4 || !reward_bits || reward_bits > 15 ||
        !reward_shift || reward_shift > states) exit(2);
    const size_t scale = (steps + 1) * probability_bits + reward_shift;
    const uint64_t probability_den = UINT64_C(1) << probability_bits;
    if (probability_den < states) exit(2);
    const double start = now();
    const size_t cells = states * states, words = 2 * cells + 5 * states;
    uint64_t *storage = calloc(words, sizeof *storage);
    if (!storage) exit(1);
    uint64_t *initial = storage, *initial_den = initial + states;
    uint64_t *matrix = initial_den + states, *matrix_den = matrix + cells;
    uint64_t *reward = matrix_den + cells, *reward_den = reward + states, *negative = reward_den + states;
    uint64_t mass = probability_den;
    uint32_t random = seed;
    const size_t rotation = (matrix_word(&random) >> 12) % states;
    for (size_t i = 0; i < states; ++i) {
        const size_t slot = (i + rotation) % states;
        initial[slot] = markov_cap_split_mass(&random, mass, states - i - 1);
        initial_den[slot] = probability_den;
        mass -= initial[slot];
    }
    for (size_t i = 0; i < cells; ++i) matrix_den[i] = probability_den;
    for (size_t i = 0; i < states; ++i) {
        mass = probability_den;
        const size_t edge_offset = (i + (matrix_word(&random) >> 8) % states) % states;
        for (size_t j = 0; j < support; ++j) {
            const uint64_t weight = markov_cap_split_mass(&random, mass, support - j - 1);
            matrix[i * states + (edge_offset + j) % states] = weight;
            mass -= weight;
        }
        const uint64_t high = UINT64_C(1) << (reward_bits - 1);
        reward[i] = (high + (matrix_word(&random) >> 10) % high) | 1u;
        reward_den[i] = UINT64_C(1) << (i % reward_shift + 1);
        negative[i] = (i + seed) % 2;
    }

    MarkovRewardCase test = {.model = {states, initial, initial_den, matrix, matrix_den},
                             .attributes = {{.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = steps},
                                            {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {reward, states}},
                                            {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {reward_den, states}},
                                            {.key = "negative", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {negative, states}}},
                             .steps = steps, .support = support, .scale = scale, .reward_shift = reward_shift,
                             .resident = sizeof test + words * sizeof *storage};
    test.request = (MeshRequest){"distribution.expectation", test.attributes, 4};
    const double construction = now() - start;
    const int64_t expected = markov_cap_backward_oracle(&test);
    fraction_text(test.expected, expected, UINT64_C(1) << scale);
    test.output_bytes = strlen(test.expected);
    size_t internal;
    const size_t paths = markov_cap_path_counts(&test, &internal);
    char label[320];
    snprintf(label, sizeof label, "states=%zu steps=%zu support=%zu path_leaves=%zu internal_prefixes=%zu"
             " probability_bits=%u reward_bits=%u reward_shift=%zu seed=%" PRIu32,
             states, steps, support, paths, internal, probability_bits, reward_bits, reward_shift, seed);
    markov_reward_cap_comparisons(label, &test, construction);
    free(storage);
}

static void run_markov_reward_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        markov_reward_work_cap_case(2, 2, 3, 2, 4, 2, seed);
        markov_reward_work_cap_case(3, 2, 5, 3, 8, 3, seed);
        markov_reward_work_cap_case(5, 3, 7, 4, 15, 5, seed);
    }
}
