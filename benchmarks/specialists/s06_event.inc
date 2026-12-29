typedef struct {
    LegacyDiscreteFixture fixture;
    size_t resident;
    int64_t expected;
} EventCountWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, summarizing, counting, decoding;
} EventCountWorkTrial;

static int64_t event_count_explicit(const LegacyDiscreteFixture *fixture)
{
    const MeshDynamicsInput *model = &fixture->model.events;
    const size_t points = (size_t)1 << fixture->width;
    int64_t count = 0;
    for (size_t i = 0; i < points; ++i) {
        /* XOR-fold the 3-bit coordinate groups of each explicit point.
         * The pivot update then gives the next context directly. */
        size_t p = i;
        p ^= p >> 12;
        p ^= p >> 6;
        p ^= p >> 3;
        size_t state = p & 7;
        for (uint64_t step = 0; step < fixture->horizon; ++step) {
            state = model->next[state];
            if ((model->events >> state) & 1u) {
                ++count;
                break;
            }
        }
    }
    return count;
}

static RecurrenceWorkCap event_count_reference_cap(const EventCountWorkCase *test, bool explicit)
{
    const LegacyDiscreteFixture *f = &test->fixture;
    const size_t horizon = (size_t)f->horizon;
    const size_t points = (size_t)1 << f->width;
    const size_t frontiers = horizon < MESH_DYNAMICS_CONTEXTS ? horizon : MESH_DYNAMICS_CONTEXTS;
    /* §02 mesh.work.v1 source ceilings. Both jobs validate the eight
     * transitions, width and horizon. Reverse reachability zeroes and
     * builds eight predecessor masks, then allows up to eight nonempty
     * layers. Each layer examines all eight states, reads a predecessor,
     * propagates masks and updates the frontier and visited states.
     * Explicit simulation charges each point for its folded parity and
     * loop control, then reserves every permitted transition, including
     * the event-mask test, count update and early exit. Each job writes
     * the requested i64 count. */
    const size_t structured = 8 * sizeof(unsigned) + 64 * MESH_DYNAMICS_CONTEXTS +
                              32 * MESH_DYNAMICS_CONTEXTS * frontiers;
    const size_t enumeration = points * (48 + 32 * horizon);
    const size_t scratch = explicit ? 0 : 8 * sizeof(unsigned) + sizeof(LegacyDiscreteAnswer);
    return (RecurrenceWorkCap){512 + (explicit ? enumeration : structured) + sizeof(int64_t),
                               test->resident + scratch + 256 + sizeof(int64_t)};
}

static MeshApiStatus event_count_reference_at_cap(const EventCountWorkCase *test, bool explicit, RecurrenceWorkCap bound,
                                                   RecurrenceWorkCap cap, int64_t *out)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    const LegacyDiscreteFixture *f = &test->fixture;
    if (f->kind != LEGACY_EVENT || f->width < 3 || f->width > 16 || f->horizon > 12 ||
        f->model.events.free_bits + 3 != f->width) exit(2);
    for (size_t i = 0; i < MESH_DYNAMICS_CONTEXTS; ++i)
        if (f->model.events.next[i] >= MESH_DYNAMICS_CONTEXTS) exit(2);
    if (explicit) *out = event_count_explicit(f);
    else {
        const LegacyDiscreteAnswer answer = legacy_discrete_conventional(f, NULL);
        *out = (int64_t)(answer.agreement << answer.exponent);
    }
    return MESH_OK;
}

static MeshApiStatus event_count_reference_trial(const EventCountWorkCase *test, bool explicit, RecurrenceWorkCap bound,
                                                  RecurrenceWorkCap cap)
{
    int64_t value = -1;
    const MeshApiStatus status = event_count_reference_at_cap(test, explicit, bound, cap, &value);
    if (value != (status == MESH_OK ? test->expected : -1)) exit(2);
    return status;
}

static MeshApiStatus event_count_mesh_call(MeshContext *ctx, bool pinned, const char *pin, const MeshRequest *request,
                                           MeshValue *operand, MeshValue **out)
{
    const MeshValue *operands[] = {operand};
    MeshValue *value = operand;
    const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, pin, request, operands, 1, NULL, &value)
                                       : mesh_call(ctx, request, operands, 1, NULL, &value);
    if (status == MESH_OK) *out = value;
    else if (value != operand) exit(2);
    return status;
}

static EventCountWorkTrial event_count_mesh_at_cap(const EventCountWorkCase *test, bool pinned, RecurrenceWorkCap cap)
{
    const MeshRequest summarize = {.operation_id = "dynamics.summarize"};
    const MeshAttr horizon = {.key = "horizon", .kind = MESH_ATTR_U64, .as.u64 = test->fixture.horizon};
    const MeshRequest count = {"dynamics.event_count", &horizon, 1};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *summary = NULL, *answer = NULL;
    EventCountWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        const MeshDynamicsInput *input = &test->fixture.model.events;
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "legacy.dynamics@1", input, sizeof *input, &model);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && model) exit(2);
    }
    if (trial.status == MESH_OK) {
        trial.stage = "summarize";
        trial.status = event_count_mesh_call(ctx, pinned, "S06.summarize.v1", &summarize, model, &summary);
        trial.summarizing = mesh_context_usage(ctx).charged_work - trial.importing;
        mesh_value_release(model);
        model = NULL;
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(summary, &info));
        if (info.guarantee != MESH_PRECISION_EXACT || strcmp(info.format_id, "legacy.dynamics_summary@1")) exit(2);
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "count";
        trial.status = event_count_mesh_call(ctx, pinned, "S06.event_count.v1", &count, summary, &answer);
        trial.counting = mesh_context_usage(ctx).charged_work - before;
        mesh_value_release(summary);
        summary = NULL;
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(answer, &info));
        if (info.domain != MESH_DOMAIN_Z || info.guarantee != MESH_PRECISION_EXACT ||
            strcmp(info.format_id, "count.dyadic_sparse@1")) exit(2);
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t decoded = -1;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, answer, &decoded);
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
        if (decoded != (trial.status == MESH_OK ? test->expected : -1)) exit(2);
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
        mesh_value_release(summary);
        mesh_value_release(model);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t event_count_mesh_minimum(const EventCountWorkCase *test, bool pinned, RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(event_count_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (event_count_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void event_count_work_cap_case(size_t width, size_t topology, uint32_t seed)
{
    static const char *const names[] = {"cycle", "tail_cycle", "split_cycles"};
    static const uint8_t next[][8] = {{1, 2, 3, 4, 5, 6, 7, 0}, {1, 2, 3, 4, 5, 3, 7, 7}, {1, 2, 3, 4, 0, 6, 7, 5}};
    const size_t horizon = topology == 0 ? (seed == 2 ? 0 : 1) : topology == 1 ? 3 : 12;
    EventCountWorkCase test = {.fixture = {.kind = LEGACY_EVENT, .width = width, .horizon = horizon},
                                .resident = sizeof test + 2 * sizeof(MeshRequest) + sizeof(MeshAttr)};
    MeshDynamicsInput *model = &test.fixture.model.events;
    uint8_t order[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    uint32_t state = seed;
    for (size_t i = 7; i; --i) {
        const size_t j = (matrix_word(&state) >> 10) % (i + 1);
        const uint8_t swap = order[i];
        order[i] = order[j];
        order[j] = swap;
    }
    model->free_bits = width - 3;
    for (size_t i = 0; i < 8; ++i) model->next[order[i]] = order[next[topology][i]];
    size_t event = seed, contexts = horizon;
    if (topology == 1) {
        /* The cycle reaches an event in three positive steps. A tail
         * vertex i reaches that event after event-i steps. */
        event = 3 + (seed + 1) % 3;
        contexts = 3 + (6 - event);
    } else if (topology == 2) {
        /* A horizon of twelve covers either cycle. Only the cycle with
         * the selected event contributes starting contexts. */
        event = seed == 2 ? 5 : seed;
        contexts = event >= 5 ? 3 : 5;
    }
    model->events = (uint8_t)(1u << order[event]);
    test.expected = (int64_t)(contexts << model->free_bits);

    const RecurrenceWorkCap structured = event_count_reference_cap(&test, false);
    const RecurrenceWorkCap explicit = event_count_reference_cap(&test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, 256 * 1024};
    const size_t reference_work = recurrence_cap_max(structured.work, explicit.work);
    const size_t initial_work = recurrence_cap_max(reference_work,
        recurrence_cap_max(event_count_mesh_minimum(&test, true, search, false),
                           event_count_mesh_minimum(&test, false, search, false)));
    const RecurrenceWorkCap fixed_work = {initial_work, search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(structured.bytes, explicit.bytes),
        recurrence_cap_max(event_count_mesh_minimum(&test, true, fixed_work, true),
                           event_count_mesh_minimum(&test, false, fixed_work, true)));
    const RecurrenceWorkCap fixed_bytes = {initial_work, bytes};
    const size_t work = recurrence_cap_max(reference_work,
        recurrence_cap_max(event_count_mesh_minimum(&test, true, fixed_bytes, false),
                           event_count_mesh_minimum(&test, false, fixed_bytes, false)));
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        EventCountWorkTrial direct = {.status = MESH_INTERNAL};
        EventCountWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, event_count_mesh_at_cap(&test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, event_count_mesh_at_cap(&test, false, cap)),
            MEASURE(samples.structured, a, event_count_reference_trial(&test, false, structured, cap)),
            MEASURE(samples.explicit_job, b, event_count_reference_trial(&test, true, explicit, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed) bench_finish_probe();
        if (!fixed && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_event_count%s width=%zu free_bits=%" PRIu64 " horizon=%zu topology=%s event_context=%u seed=%" PRIu32
               " model=mesh.work.v1 limit=%s work_cap=%zu byte_cap=%zu output=i64:8 matching_contexts=%zu result=%" PRId64
               " structured=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s"
               " structured_upper_work=%zu explicit_upper_work=%zu structured_upper_bytes=%zu explicit_upper_bytes=%zu"
               " direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_summary_work=%zu direct_count_work=%zu direct_decode_work=%zu"
               " routed_import_work=%zu routed_summary_work=%zu routed_count_work=%zu routed_decode_work=%zu\n",
               edge ? "_adjacent" : "", width, model->free_bits, horizon, names[topology], (unsigned)order[event], seed,
               edge == 1 ? "work" : edge == 2 ? "bytes" : "common", cap.work, cap.bytes, contexts, test.expected,
               recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage, structured.work, explicit.work,
               structured.bytes, explicit.bytes, direct.work, routed.work, direct.peak, routed.peak,
               direct.importing, direct.summarizing, direct.counting, direct.decoding,
               routed.importing, routed.summarizing, routed.counting, routed.decoding);
        if (!edge) bench_timing_next_row();
    }
}

static void run_event_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        event_count_work_cap_case(6, 0, seed);
        event_count_work_cap_case(11, 1, seed);
        event_count_work_cap_case(16, 2, seed);
    }
}
