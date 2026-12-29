enum { AUTOMATON_CAP_SEARCH_BYTES = 128 * 1024 };

typedef struct { size_t work, bytes; } AutomatonWorkLimit;

typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, applying, decoding;
} AutomatonWorkTrial;

static size_t automaton_cap_resident(const AutomatonFixture *fixture, const MeshDeterministicAutomatonInput *model)
{
    /* Shared transition table, flags, word, descriptors and oracle scalar.
     * Generation and result verification are outside each budgeted job. */
    return sizeof *fixture + sizeof *model + sizeof(MeshRequest) + 2 * sizeof(MeshAttr) +
           model->states * (model->alphabet * sizeof(size_t) + sizeof(uint8_t)) +
           fixture->length * sizeof(uint64_t) + sizeof(int64_t);
}

static size_t automaton_cycle_steps_upper(const AutomatonFixture *f)
{
    if (f->repeats <= f->states) return (size_t)f->repeats;
    /* The prefix and cycle together have at most states vertices.
     * Floyd's meeting phase takes at most 3*states+2 word evaluations.
     * Finding the prefix takes at most 2*states, finding the period at
     * most states, and the final reduced walk fewer than states. */
    return 7 * f->states + 2;
}

/* §02 mesh.work.v1 ceilings for the existing stepping and cycle references.
 * A symbol visit allows 64 units for byte-priced word/table/state moves,
 * index and fixed-width arithmetic, and loop tests and increments. Each
 * word evaluation allows another 32 for the caller's work, including state
 * updates, cycle comparisons and counter changes. Fixed setup, the final
 * modulo, acceptance lookup and i64 materialization allow 128+8. These are
 * conservative source-level precharges. */
static AutomatonWorkLimit automaton_reference_cap(const AutomatonFixture *f, const MeshDeterministicAutomatonInput *model,
                                                  bool explicit)
{
    const size_t words = explicit ? (size_t)f->repeats : automaton_cycle_steps_upper(f);
    const size_t scratch = (explicit ? 4 : 12) * sizeof(size_t) + 2 * sizeof(uint64_t) + sizeof(int64_t);
    return (AutomatonWorkLimit){words * (64 * f->length + 32) + 128 + sizeof(int64_t),
                                automaton_cap_resident(f, model) + scratch};
}

static MeshApiStatus automaton_reference_at_cap(const AutomatonFixture *f, int64_t expected, bool explicit,
                                                AutomatonWorkLimit needed, AutomatonWorkLimit cap)
{
    if (cap.work < needed.work || cap.bytes < needed.bytes) return MESH_BUDGET;
    const int64_t result = explicit ? automaton_explicit(f, f->states, 0) : automaton_cycle(f, f->states, 0);
    if (result != expected) exit(2);
    return MESH_OK;
}

static AutomatonWorkTrial automaton_mesh_at_cap(const AutomatonFixture *f, const MeshDeterministicAutomatonInput *model,
                                                const MeshRequest *request, int64_t expected, bool pinned, AutomatonWorkLimit cap)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.resident_bytes = automaton_cap_resident(f, model) + sizeof(int64_t);
    cfg.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *value = NULL, *answer = NULL;
    AutomatonWorkTrial trial = {.status = mesh_context_create(&cfg, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "automata.weighted@1", model, sizeof *model, &value);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && value) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *inputs[] = {value};
        trial.stage = "repeat";
        trial.status = pinned ? mesh_call_specialist(ctx, "S31.dfa.repeat_word.v1", request, inputs, 1, NULL, &answer)
                              : mesh_call(ctx, request, inputs, 1, NULL, &answer);
        trial.applying = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status != MESH_OK && answer) exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t decoded = INT64_MIN;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, answer, &decoded);
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (decoded != expected) exit(2);
            trial.stage = "complete";
        } else if (decoded != INT64_MIN) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting usage = mesh_context_usage(ctx);
        trial.work = usage.charged_work;
        trial.peak = usage.peak_bytes;
        if (strcmp(usage.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            usage.emitted_bytes != (trial.status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(answer);
        mesh_value_release(value);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t automaton_mesh_minimum(const AutomatonFixture *f, const MeshDeterministicAutomatonInput *model,
                                     const MeshRequest *request, int64_t expected, bool pinned, AutomatonWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(automaton_mesh_at_cap(f, model, request, expected, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (automaton_mesh_at_cap(f, model, request, expected, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static size_t automaton_cap_max(size_t a, size_t b)
{
    return a > b ? a : b;
}

static const char *automaton_cap_status(MeshApiStatus status)
{
    return status == MESH_OK ? "ok" : "budget";
}

static void automaton_cap_adjacent(const char *label, const AutomatonFixture *f, const MeshDeterministicAutomatonInput *model,
                                   const MeshRequest *request, int64_t expected, AutomatonWorkLimit cap,
                                   AutomatonWorkLimit cycle, AutomatonWorkLimit explicit, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const AutomatonWorkTrial direct = automaton_mesh_at_cap(f, model, request, expected, true, cap);
    const AutomatonWorkTrial routed = automaton_mesh_at_cap(f, model, request, expected, false, cap);
    const MeshApiStatus a = automaton_reference_at_cap(f, expected, false, cycle, cap);
    const MeshApiStatus b = automaton_reference_at_cap(f, expected, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_automaton_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " cycle=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, automaton_cap_status(a), automaton_cap_status(b),
           automaton_cap_status(direct.status), automaton_cap_status(routed.status), direct.stage, routed.stage);
}

static void automaton_work_cap_case(size_t states, size_t alphabet, size_t length, uint64_t repeats, uint32_t seed)
{
    uint64_t *word = malloc(length * sizeof *word);
    size_t *transitions = malloc(states * alphabet * sizeof *transitions);
    uint8_t *accept = malloc(states * sizeof *accept);
    if (!word || !transitions || !accept) exit(1);
    uint32_t random = seed;
    for (size_t symbol = 0; symbol < alphabet; ++symbol) {
        size_t *map = transitions + symbol * states;
        for (size_t i = 0; i < states; ++i) map[i] = i;
        for (size_t remaining = states; remaining > 1; --remaining) {
            const size_t j = (matrix_word(&random) >> 8) % remaining;
            const size_t last = map[remaining - 1];
            map[remaining - 1] = map[j];
            map[j] = last;
        }
    }
    for (size_t i = 0; i < states; ++i) accept[i] = (matrix_word(&random) >> 17) & 1u;
    for (size_t j = 0; j < length; ++j) word[j] = (matrix_word(&random) >> 17) % alphabet;
    const size_t start = (matrix_word(&random) >> 8) % states;
    const AutomatonFixture f = {transitions, accept, word, states, start, length, repeats};
    const MeshDeterministicAutomatonInput model = {states, alphabet, start, transitions, accept};
    const MeshAttr attrs[] = {{.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, length}},
                              {.key = "repeat", .kind = MESH_ATTR_U64, .as.u64 = repeats}};
    const MeshRequest request = {"automata.repeat_word", attrs, 2};
    const int64_t expected = automaton_cycle(&f, states, 0);
    const AutomatonWorkLimit cycle = automaton_reference_cap(&f, &model, false), explicit = automaton_reference_cap(&f, &model, true);
    const AutomatonWorkLimit search = {UINT32_MAX, AUTOMATON_CAP_SEARCH_BYTES};
    const size_t direct_min_work = automaton_mesh_minimum(&f, &model, &request, expected, true, search, false);
    const size_t routed_min_work = automaton_mesh_minimum(&f, &model, &request, expected, false, search, false);
    const size_t work = automaton_cap_max(automaton_cap_max(direct_min_work, routed_min_work), automaton_cap_max(cycle.work, explicit.work));
    const AutomatonWorkLimit fixed_work = {work, search.bytes};
    const size_t direct_min_bytes = automaton_mesh_minimum(&f, &model, &request, expected, true, fixed_work, true);
    const size_t routed_min_bytes = automaton_mesh_minimum(&f, &model, &request, expected, false, fixed_work, true);
    const AutomatonWorkLimit cap = {work, automaton_cap_max(automaton_cap_max(direct_min_bytes, routed_min_bytes),
                                                          automaton_cap_max(cycle.bytes, explicit.bytes))};
    BenchTimes samples = {0};
    AutomatonWorkTrial direct = {.status = MESH_INTERNAL};
    AutomatonWorkTrial routed = {.status = MESH_INTERNAL};
    MeshApiStatus checked2 = MESH_INTERNAL;
    MeshApiStatus checked3 = MESH_INTERNAL;
    MEASURE_SET(true,
        MEASURE_TRIAL(samples.direct, direct, automaton_mesh_at_cap(&f, &model, &request, expected, true, cap)),
        MEASURE_TRIAL(samples.routed, routed, automaton_mesh_at_cap(&f, &model, &request, expected, false, cap)),
        MEASURE(samples.structured, checked2, automaton_reference_at_cap(&f, expected, false, cycle, cap)),
        MEASURE(samples.explicit_job, checked3, automaton_reference_at_cap(&f, expected, true, explicit, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(checked2);
    CHECK(checked3);
    char label[160];
    snprintf(label, sizeof label, "states=%zu alphabet=%zu word=%zu repeats=%" PRIu64 " seed=%u logical_symbols=%" PRIu64,
             states, alphabet, length, repeats, (unsigned)seed, repeats * length);
    print_times(&samples, true);
    printf("work_caps_automaton %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=i64:%zu result=%" PRId64
           " cycle=ok explicit=ok direct=ok routed=ok cycle_steps_upper=%zu cycle_upper_work=%zu explicit_upper_work=%zu"
           " cycle_peak_bytes=%zu explicit_peak_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_import_work=%zu direct_repeat_work=%zu direct_decode_work=%zu"
           " routed_import_work=%zu routed_repeat_work=%zu routed_decode_work=%zu direct_peak_bytes=%zu routed_peak_bytes=%zu\n",
           label, cap.work, cap.bytes, sizeof expected, expected, automaton_cycle_steps_upper(&f), cycle.work, explicit.work,
           cycle.bytes, explicit.bytes, direct_min_work, routed_min_work, AUTOMATON_CAP_SEARCH_BYTES, direct_min_bytes, routed_min_bytes,
           direct.work, routed.work, direct.importing, direct.applying, direct.decoding, routed.importing, routed.applying,
           routed.decoding, direct.peak, routed.peak);
    bench_timing_next_row();
    automaton_cap_adjacent(label, &f, &model, &request, expected, cap, cycle, explicit, false);
    automaton_cap_adjacent(label, &f, &model, &request, expected, cap, cycle, explicit, true);
    free(accept);
    free(transitions);
    free(word);
}

static void run_automaton_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        automaton_work_cap_case(16, 2, 3, 128, seed);
        automaton_work_cap_case(128, 4, 5, 8192, seed);
    }
}
