enum { RELATION_CAP_STATES = 16, RELATION_CAP_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct {
    const RelationFixture *source;
    const MeshRelationInput *model;
    MeshRequest power, endpoint;
    size_t source_bytes, encoded_bytes, encoding_work;
    int64_t expected;
} RelationWorkCase;

typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, import_work, power_work, endpoint_work, decode_work;
} RelationWorkTrial;

static RecurrenceWorkCap relation_reference_cap(const RelationWorkCase *test, bool explicit)
{
    const RelationFixture *f = test->source;
    const size_t length = (size_t)f->length;
    const size_t scratch = explicit ? 0 : 2 * f->states * sizeof(int64_t);
    /* Fixed-width, nonnegative inputs fit in i64 for every fixture.
     * Charge scratch initialization by byte. Each scan includes indices,
     * loop control, branches and fixed-width multiply/add and load/store. */
    const size_t computation = explicit ? ((size_t)1 << length) * (32 + 64 * length)
        : scratch + 16 * f->states + length * (32 * f->states + 64 * f->states * f->fanout);
    return (RecurrenceWorkCap){128 + computation + sizeof(int64_t),
                               test->source_bytes + scratch + sizeof(int64_t)};
}

static MeshApiStatus relation_reference_at_cap(const RelationWorkCase *test, bool explicit, RecurrenceWorkCap cap)
{
    const RecurrenceWorkCap needed = relation_reference_cap(test, explicit);
    if (cap.work < needed.work || cap.bytes < needed.bytes) return MESH_BUDGET;
    const RelationFixture *f = test->source;
    int64_t result = 0;
    if (explicit) {
        for (size_t path = 0; path < ((size_t)1 << f->length); ++path) {
            int64_t weight = 1;
            size_t vertex = f->source;
            for (uint64_t i = 0; i < f->length; ++i) {
                const size_t edge = 2 * vertex + ((path >> i) & 1u);
                weight *= f->weights[edge];
                vertex = f->destinations[edge];
            }
            if (vertex == f->target) result += weight;
        }
    } else {
        result = relation_benchmark_frontier(f);
    }
    if (result != test->expected) exit(2);
    return MESH_OK;
}

static RelationWorkTrial relation_mesh_at_cap(const RelationWorkCase *test, bool pin, RecurrenceWorkCap cap)
{
    RelationWorkTrial trial = {.status = MESH_BUDGET, .stage = "encoding"};
    const size_t resident = test->source_bytes + test->encoded_bytes;
    if (cap.work < test->encoding_work || cap.bytes < resident) return trial;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work - test->encoding_work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = resident;
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *source = NULL, *powered = NULL, *answer = NULL;
    trial.stage = "context";
    trial.status = mesh_context_create(&config, &ctx);
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "relation.chain@1", test->model, sizeof *test->model, &source);
        trial.import_work = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && source) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {source};
        trial.stage = "power";
        trial.status = pin ? mesh_call_specialist(ctx, "S14.relation.power.v1", &test->power, args, 1, NULL, &powered)
                           : mesh_call(ctx, &test->power, args, 1, NULL, &powered);
        trial.power_work = mesh_context_usage(ctx).charged_work - trial.import_work;
        if (trial.status != MESH_OK && powered) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {powered};
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "endpoint";
        trial.status = pin ? mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &test->endpoint, args, 1, NULL, &answer)
                           : mesh_call(ctx, &test->endpoint, args, 1, NULL, &answer);
        trial.endpoint_work = mesh_context_usage(ctx).charged_work - before;
        if (trial.status != MESH_OK && answer) exit(2);
    }
    if (trial.status == MESH_OK) {
        int64_t decoded = -1;
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, answer, &decoded);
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
        trial.work = test->encoding_work + used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(answer);
        mesh_value_release(powered);
        mesh_value_release(source);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t relation_mesh_minimum(const RelationWorkCase *test, bool pin, RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(relation_mesh_at_cap(test, pin, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (relation_mesh_at_cap(test, pin, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static int64_t relation_dense_oracle(const RelationFixture *f)
{
    int64_t dense[RELATION_CAP_STATES][RELATION_CAP_STATES] = {0};
    int64_t power[RELATION_CAP_STATES][RELATION_CAP_STATES] = {0};
    for (size_t i = 0; i < f->states; ++i) {
        power[i][i] = 1;
        for (size_t j = 0; j < 2; ++j)
            dense[i][f->destinations[2 * i + j]] = f->weights[2 * i + j];
    }
    for (uint64_t step = 0; step < f->length; ++step) {
        int64_t next[RELATION_CAP_STATES][RELATION_CAP_STATES] = {0};
        for (size_t i = 0; i < f->states; ++i)
            for (size_t j = 0; j < f->states; ++j)
                for (size_t k = 0; k < f->states; ++k)
                    next[i][j] += power[i][k] * dense[k][j];
        memcpy(power, next, sizeof power);
    }
    return power[f->source][f->target];
}

static void relation_work_cap_case(size_t states, uint64_t length, unsigned width, uint32_t seed)
{
    /* At most 2^6 paths with at most six 4-bit weights gives a result below 2^30. */
    if (states < 2 || states > RELATION_CAP_STATES || length > 6 || !width || width > 4) exit(2);
    size_t next[2 * RELATION_CAP_STATES];
    int64_t weights[2 * RELATION_CAP_STATES];
    uint64_t labels[RELATION_CAP_STATES];
    uint32_t magnitude[2 * RELATION_CAP_STATES], rng = seed;
    MeshNumberInput entries[RELATION_CAP_STATES * RELATION_CAP_STATES] = {0};
    const uint32_t high = UINT32_C(1) << (width - 1);
    for (size_t i = 0; i < states; ++i) {
        labels[i] = 100 + 7 * i;
        const size_t first = (matrix_word(&rng) >> 8) % states;
        next[2 * i] = first;
        next[2 * i + 1] = (first + 1 + (matrix_word(&rng) >> 9) % (states - 1)) % states;
        for (size_t j = 0; j < 2; ++j) {
            const size_t edge = 2 * i + j;
            weights[edge] = magnitude[edge] = high + ((matrix_word(&rng) >> 8) % high);
            entries[i * states + next[edge]].numerator = (MeshIntegerInput){1, 1, &magnitude[edge]};
        }
    }
    const size_t source = seed % states;
    size_t target = source;
    for (uint64_t i = 0; i < length; ++i) target = next[2 * target];
    const RelationFixture f = {MESH_DOMAIN_NAT, states, 2, source, target, length, 1, next, weights};
    const MeshRelationInput model = {MESH_DOMAIN_NAT, states, states, labels, labels, entries};
    const MeshAttr power = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = length};
    const MeshAttr at[] = {{.key = "row", .kind = MESH_ATTR_U64, .as.u64 = source},
                           {.key = "col", .kind = MESH_ATTR_U64, .as.u64 = target}};
    const size_t source_bytes = sizeof f + sizeof next + sizeof weights;
    const size_t encoded_bytes = sizeof model + sizeof labels + sizeof magnitude + sizeof entries + sizeof power + sizeof at;
    const size_t encoding_work = encoded_bytes + 128 * states;
    const RelationWorkCase test = {&f, &model, {"relation.power", &power, 1}, {"relation.endpoint", at, 2},
                                   source_bytes, encoded_bytes, encoding_work, relation_dense_oracle(&f)};
    const RecurrenceWorkCap search = {UINT32_MAX, RELATION_CAP_SEARCH_BYTES};
    const RecurrenceWorkCap structured = relation_reference_cap(&test, false);
    const RecurrenceWorkCap explicit = relation_reference_cap(&test, true);
    /* Fit each Mesh path with one limit held high, then confirm both at the common caps. */
    const size_t work = recurrence_cap_max(recurrence_cap_max(structured.work, explicit.work),
        recurrence_cap_max(relation_mesh_minimum(&test, true, search, false),
                           relation_mesh_minimum(&test, false, search, false)));
    const RecurrenceWorkCap fixed = {work, search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(structured.bytes, explicit.bytes),
        recurrence_cap_max(relation_mesh_minimum(&test, true, fixed, true),
                           relation_mesh_minimum(&test, false, fixed, true)));
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed_probe = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        RelationWorkTrial direct = {.status = MESH_INTERNAL};
        RelationWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus frontier = MESH_INTERNAL;
        MeshApiStatus paths = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, relation_mesh_at_cap(&test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, relation_mesh_at_cap(&test, false, cap)),
            MEASURE(samples.structured, frontier, relation_reference_at_cap(&test, false, cap)),
            MEASURE(samples.explicit_job, paths, relation_reference_at_cap(&test, true, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && frontier == MESH_OK && paths == MESH_OK;
        if (fixed_probe) bench_finish_probe();
        if (!fixed_probe && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_relation%s states=%zu length=%" PRIu64 " width=%u seed=%u model=mesh.work.v1"
               " limit=%s work_cap=%zu byte_cap=%zu output=i64:8 result=%" PRId64
               " frontier=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s"
               " frontier_upper_work=%zu explicit_upper_work=%zu frontier_upper_bytes=%zu explicit_upper_bytes=%zu"
               " encoding_work=%zu direct_charged_work=%zu routed_charged_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_power_work=%zu direct_endpoint_work=%zu direct_decode_work=%zu"
               " routed_import_work=%zu routed_power_work=%zu routed_endpoint_work=%zu routed_decode_work=%zu\n",
               edge ? "_adjacent" : "", states, length, width, (unsigned)seed,
               edge == 1 ? "work" : edge == 2 ? "bytes" : "common", cap.work, cap.bytes, test.expected,
               recurrence_cap_status(frontier), recurrence_cap_status(paths), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage, structured.work, explicit.work,
               structured.bytes, explicit.bytes, test.encoding_work, direct.work, routed.work, direct.peak, routed.peak,
               direct.import_work, direct.power_work, direct.endpoint_work, direct.decode_work,
               routed.import_work, routed.power_work, routed.endpoint_work, routed.decode_work);
        if (!edge) bench_timing_next_row();
    }
}

static void run_relation_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        relation_work_cap_case(4, 4, 2, seed);
        relation_work_cap_case(8, 5, 3, seed);
        relation_work_cap_case(16, 6, 4, seed);
    }
}
