enum { LP_CAP_GROUPS = 16, LP_CAP_ACTIVE = 3 };

typedef struct {
    LpFixture fixture;
    double expected[2];
    unsigned width;
    uint32_t seed;
    size_t resident, output;
} ProbabilityWorkCase;

static RecurrenceWorkCap probability_reference_cap(const ProbabilityWorkCase *test, bool explicit)
{
    const LpFixture *fixture = &test->fixture;
    const size_t columns = fixture->parity ? 1 : 2;
    const size_t expanded = explicit ? (size_t)fixture->trials * columns * sizeof(double) : 0;
    size_t work = 256 + test->output + expanded;
    work += explicit ? 128 * (size_t)fixture->trials : 128 * fixture->groups;
    if (fixture->parity && !explicit)
        for (size_t i = 0; i < fixture->groups; ++i)
            for (uint64_t count = fixture->parity[i].count; count; count >>= 1)
                work += 48;
    /* Allow per-record checked indices, arithmetic and branches, and
     * copies of each trial and output endpoint. Both baselines reserve the
     * result accumulator and both interval slots used by the common code. */
    return (RecurrenceWorkCap){work, test->resident + expanded + sizeof(LpAnswer) + 2 * sizeof(MeshInterval)};
}

static LpAnswer probability_powered_parity(const LpFixture *fixture)
{
    long double product = 1;
    for (size_t i = 0; i < fixture->groups; ++i) {
        long double factor = 1 - 2 * (long double)fixture->parity[i].probability;
        for (uint64_t count = fixture->parity[i].count; count; count >>= 1) {
            if (count & 1u) product *= factor;
            if (count > 1) factor *= factor;
        }
    }
    return (LpAnswer){{(1 - product) / 2, 0}, {0, 0}};
}

static MeshApiStatus probability_reference_at_cap(const ProbabilityWorkCase *test, bool explicit,
                                                  RecurrenceWorkCap cap)
{
    const RecurrenceWorkCap needed = probability_reference_cap(test, explicit);
    if (cap.work < needed.work || cap.bytes < needed.bytes) return MESH_BUDGET;
    const LpFixture *fixture = &test->fixture;
    const size_t outputs = fixture->parity ? 1 : 2;
    LpAnswer answer;
    if (explicit) {
        const size_t trials = (size_t)fixture->trials;
        double *storage = malloc(trials * outputs * sizeof *storage);
        if (!storage) exit(1);
        const LpTrials expanded = {storage, outputs == 2 ? storage + trials : NULL};
        lp_expand_trials(fixture, &expanded);
        answer = lp_expanded_scan(fixture, &expanded);
        free(storage);
    } else {
        answer = fixture->parity ? probability_powered_parity(fixture) : lp_grouped_moments(fixture);
    }
    MeshInterval output[2];
    for (size_t i = 0; i < outputs; ++i) {
        /* Every intermediate of these finite dyadic fixtures fits in 53
         * significand bits. The reference output is a point enclosure. */
        output[i] = (MeshInterval){(double)answer.result[i], (double)answer.result[i]};
        if (answer.result[i] != test->expected[i] || output[i].lower != test->expected[i] ||
            output[i].upper != test->expected[i]) exit(2);
    }
    return MESH_OK;
}

static RecurrenceWorkTrial probability_mesh_at_cap(const ProbabilityWorkCase *test, bool pinned,
                                                    RecurrenceWorkCap cap, size_t emission)
{
    const LpFixture *fixture = &test->fixture;
    const bool parity = fixture->parity != NULL;
    const MeshGroupedBernoulliInput moments = {fixture->bias, fixture->moments, fixture->groups};
    const MeshProbabilityModel model = {fixture->parity, fixture->groups};
    const MeshRequest request = {parity ? "distribution.parity_odd" : "distribution.moments12", NULL, 0};
    const char *implementation = parity ? "S05.parity.v1" : "S02.moments.v1";
    MeshConfig cfg = mesh_config_default();
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.resident_bytes = test->resident;
    cfg.budget.work_units = cap.work;
    cfg.budget.output_bytes = emission;
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *result = NULL;
    RecurrenceWorkTrial trial = {.status = mesh_context_create(&cfg, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = parity ? mesh_value_import(ctx, "legacy.parity_groups@1", &model, sizeof model, &input)
                              : mesh_value_import(ctx, "legacy.fp_groups@1", &moments, sizeof moments, &input);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && input) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {input};
        trial.stage = "aggregate";
        trial.status = pinned ? mesh_call_specialist(ctx, implementation, &request, args, 1, &policy, &result)
                              : mesh_call(ctx, &request, args, 1, &policy, &result);
        trial.evaluating = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status != MESH_OK && result) exit(2);
    }
    size_t emitted = 0;
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        const size_t outputs = parity ? 1 : 2;
        for (size_t i = 0; i < outputs && trial.status == MESH_OK; ++i) {
            MeshValue *component = NULL;
            trial.stage = i ? "variance" : parity ? "odd" : "mean";
            if (!parity) trial.status = mesh_tuple_get(ctx, result, i, &component);
            MeshInterval box = {2, 3};
            if (trial.status == MESH_OK)
                trial.status = mesh_value_get_interval(ctx, parity ? result : component, &box);
            if (trial.status == MESH_OK) {
                const double expected = test->expected[i];
                const double scale = parity ? fmax(expected, 1 - expected) : fmax(1, fabs(expected));
                const double width = 256 * DBL_EPSILON * (fixture->groups + 1) * scale;
                if (!isfinite(box.lower) || !isfinite(box.upper) || box.lower > expected || box.upper < expected ||
                    box.upper - box.lower > width || (parity && (box.lower < 0 || box.upper > 1)) ||
                    (i && box.lower < 0)) exit(2);
                emitted += sizeof box;
            } else if (box.lower != 2 || box.upper != 3) {
                exit(2);
            }
            mesh_value_release(component);
        }
        trial.exporting = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) trial.stage = "complete";
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting usage = mesh_context_usage(ctx);
        trial.work = usage.charged_work;
        trial.peak = usage.peak_bytes;
        if (strcmp(usage.work_model, "mesh.work.v1") || usage.emitted_bytes != emitted ||
            (trial.status == MESH_OK && emitted != test->output) || trial.work > cap.work || trial.peak > cap.bytes)
            exit(2);
        mesh_value_release(result);
        mesh_value_release(input);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t probability_mesh_minimum(const ProbabilityWorkCase *test, bool pinned, RecurrenceWorkCap cap,
                                       bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    CHECK(probability_mesh_at_cap(test, pinned, cap, test->output).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (probability_mesh_at_cap(test, pinned, cap, test->output).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void probability_compare_caps(const ProbabilityWorkCase *test)
{
    const RecurrenceWorkCap grouped = probability_reference_cap(test, false);
    const RecurrenceWorkCap explicit = probability_reference_cap(test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, 2 * 1024 * 1024};
    const size_t work = recurrence_cap_max(recurrence_cap_max(grouped.work, explicit.work),
        recurrence_cap_max(probability_mesh_minimum(test, true, search, false),
                           probability_mesh_minimum(test, false, search, false)));
    const RecurrenceWorkCap fixed = {work, search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(grouped.bytes, explicit.bytes),
        recurrence_cap_max(probability_mesh_minimum(test, true, fixed, true),
                           probability_mesh_minimum(test, false, fixed, true)));
    const LpFixture *fixture = &test->fixture;
    for (size_t edge = 0; edge < 4; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed_probe = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        const size_t emission = test->output - (edge == 3);
        BenchTimes samples = {0};
        RecurrenceWorkTrial direct = {.status = MESH_INTERNAL};
        RecurrenceWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, probability_mesh_at_cap(test, true, cap, emission)),
            MEASURE_TRIAL(samples.routed, routed, probability_mesh_at_cap(test, false, cap, emission)),
            MEASURE(samples.structured, a, emission < test->output ? MESH_BUDGET : probability_reference_at_cap(test, false, cap)),
            MEASURE(samples.explicit_job, b, emission < test->output ? MESH_BUDGET : probability_reference_at_cap(test, true, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed_probe) bench_finish_probe();
        if ((!fixed_probe && all != (edge == 0)) || (edge == 3 && (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET))) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_grouped_probability%s implementation=%s model=mesh.work.v1 groups=%zu trials=%" PRIu64
               " probability_bits=%u seed=%" PRIu32 " limit=%s work_cap=%zu byte_cap=%zu output=interval:%zu"
               " expected_first=%a expected_second=%a grouped=%s explicit=%s direct=%s routed=%s"
               " grouped_upper_work=%zu explicit_upper_work=%zu grouped_upper_bytes=%zu explicit_upper_bytes=%zu"
               " direct_stage=%s routed_stage=%s direct_import_work=%zu direct_eval_work=%zu direct_export_work=%zu"
               " routed_import_work=%zu routed_eval_work=%zu routed_export_work=%zu direct_peak=%zu routed_peak=%zu\n",
               edge ? "_adjacent" : "", fixture->parity ? "S05.parity.v1" : "S02.moments.v1", fixture->groups,
               fixture->trials, test->width, test->seed, edge == 1 ? "work" : edge == 2 ? "bytes" : edge == 3 ? "output" : "common",
               cap.work, cap.bytes, emission, test->expected[0], test->expected[1], recurrence_cap_status(a),
               recurrence_cap_status(b), recurrence_cap_status(direct.status), recurrence_cap_status(routed.status),
               grouped.work, explicit.work, grouped.bytes, explicit.bytes, direct.stage, routed.stage, direct.importing,
               direct.evaluating, direct.exporting, routed.importing, routed.evaluating, routed.exporting,
               direct.peak, routed.peak);
        if (!edge) bench_timing_next_row();
    }
}

static void probability_work_cap_case(size_t groups, uint64_t repeats, unsigned width, uint32_t seed)
{
    if (groups < LP_CAP_ACTIVE || groups > LP_CAP_GROUPS || width < 2 || width > 13 || repeats > 1024) exit(2);
    MeshGroupedBernoulli moments[LP_CAP_GROUPS];
    MeshProbabilityGroup parity[LP_CAP_GROUPS];
    uint64_t draws[LP_CAP_ACTIVE], trials = 0;
    const int64_t denominator = INT64_C(1) << width;
    int64_t mean = -(int64_t)seed * denominator, variance = 0;
    unsigned deterministic_parity = 0;
    uint32_t random = seed;
    for (size_t i = 0; i < groups; ++i) {
        const uint32_t word = matrix_word(&random);
        const bool active = i < LP_CAP_ACTIVE;
        const int64_t p = active ? 1 + (word >> 4) % (denominator - 1) : (word & 1u) * denominator;
        const int64_t weight = (int64_t)(matrix_word(&random) % 63) - 31;
        const uint64_t number = active ? 1 : repeats + (i & 1u);
        const double chance = ldexp((double)p, -(int)width);
        moments[i] = (MeshGroupedBernoulli){number, (double)weight, chance};
        parity[i] = (MeshProbabilityGroup){number, chance};
        mean += (int64_t)number * weight * p;
        variance += (int64_t)number * weight * weight * p * (denominator - p);
        trials += number;
        if (active) draws[i] = (uint64_t)p;
        else if (p) deterministic_parity ^= (unsigned)(number & 1u);
    }
    /* Independently enumerate the eight stochastic outcomes as integers.
     * Deterministic trials can only flip the parity by their fixed count. */
    uint64_t odd = 0, total = 0;
    for (unsigned bits = 0; bits < (1u << LP_CAP_ACTIVE); ++bits) {
        uint64_t mass = 1;
        unsigned sign = deterministic_parity;
        for (size_t j = 0; j < LP_CAP_ACTIVE; ++j) {
            const unsigned hit = (bits >> j) & 1u;
            mass *= hit ? draws[j] : (uint64_t)denominator - draws[j];
            sign ^= hit;
        }
        total += mass;
        if (sign) odd += mass;
    }
    if (total != (UINT64_C(1) << (LP_CAP_ACTIVE * width))) exit(2);
    const size_t shared = sizeof moments + sizeof parity + sizeof(ProbabilityWorkCase) +
        sizeof(MeshGroupedBernoulliInput) + sizeof(MeshProbabilityModel);
    const ProbabilityWorkCase cases[] = {
        {{groups, trials, -(double)seed, moments, NULL},
         {ldexp((double)mean, -(int)width), ldexp((double)variance, -2 * (int)width)},
         width, seed, shared, 2 * sizeof(MeshInterval)},
        {{groups, trials, 0, NULL, parity}, {ldexp((double)odd, -LP_CAP_ACTIVE * (int)width), 0},
         width, seed, shared, sizeof(MeshInterval)},
    };
    probability_compare_caps(&cases[variant]);
}

static void run_probability_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        probability_work_cap_case(3, 2, 3, seed);
        probability_work_cap_case(8, 64, 7, seed);
        probability_work_cap_case(16, 1024, 13, seed);
    }
}
