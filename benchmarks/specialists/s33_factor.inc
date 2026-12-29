enum { FACTOR_CAP_AXES = 16, FACTOR_CAP_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct { size_t work, bytes; } FactorWorkCap;
typedef struct {
    const MeshFactorGraphInput *graph;
    size_t window;
    int64_t expected;
} FactorWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, summing, decoding;
} FactorWorkTrial;

static size_t factor_cap_resident(const FactorWorkCase *test)
{
    const MeshFactorGraphInput *graph = test->graph;
    const size_t entries = graph->factor_count * ((size_t)1 << test->window);
    return sizeof *test + sizeof *graph + sizeof(MeshRequest) +
           FACTOR_CAP_AXES * (sizeof(uint64_t) + 2 * sizeof(size_t) + sizeof(MeshFactorInput)) +
           entries * (sizeof(MeshNumberInput) + sizeof(uint32_t));
}

static void factor_cap_unpack(const FactorWorkCase *test, int64_t *weights)
{
    const MeshFactorGraphInput *graph = test->graph;
    const size_t cells = (size_t)1 << test->window, n = graph->axis_count;
    if ((graph->domain != MESH_DOMAIN_NAT && graph->domain != MESH_DOMAIN_BOOL) ||
        n < test->window || n > FACTOR_CAP_AXES || graph->factor_count != n - test->window + 1 ||
        graph->elimination_count != n || !graph->axis_ids || !graph->arities ||
        !graph->elimination_order || !graph->factors) exit(2);
    for (size_t i = 0; i < n; ++i)
        if (graph->axis_ids[i] != i || graph->arities[i] != 2 || graph->elimination_order[i] != i)
            exit(2);
    for (size_t f = 0; f < graph->factor_count; ++f) {
        const MeshFactorInput *factor = &graph->factors[f];
        if (factor->scope != ((uint64_t)cells - 1) << f ||
            factor->entry_count != cells || !factor->entries) exit(2);
        for (size_t i = 0; i < cells; ++i) {
            const int64_t weight = csr_work_integer(&factor->entries[i]);
            if (weight < 0 || (graph->domain == MESH_DOMAIN_BOOL && weight > 1)) exit(2);
            weights[f * cells + i] = weight;
        }
    }
}

static int64_t factor_cap_bool_transfer(const int64_t *weights, size_t n, size_t window)
{
    const size_t cells = (size_t)1 << window, mask = cells / 2 - 1;
    bool state[FACTOR_ENTRIES / 2] = {false};
    for (size_t i = 0; i < cells; ++i)
        state[i & mask] |= weights[i] != 0;
    for (size_t f = 1; f <= n - window; ++f) {
        bool next[FACTOR_ENTRIES / 2] = {false};
        for (size_t i = 0; i < cells; ++i)
            next[i & mask] |= state[i >> 1] && weights[f * cells + i] != 0;
        memcpy(state, next, sizeof state);
    }
    for (size_t i = 0; i <= mask; ++i)
        if (state[i]) return 1;
    return 0;
}

static int64_t factor_cap_bool_enumerate(const int64_t *weights, size_t n, size_t window)
{
    const size_t cells = (size_t)1 << window;
    for (uint64_t assignment = 0; assignment < (UINT64_C(1) << n); ++assignment) {
        size_t f = 0;
        for (; f <= n - window; ++f) {
            const size_t i = (size_t)(assignment >> (n - window - f)) & (cells - 1);
            if (!weights[f * cells + i]) break;
        }
        if (f > n - window) return 1;
    }
    return 0;
}

static FactorWorkCap factor_reference_cap(const FactorWorkCase *test, bool explicit)
{
    const size_t n = test->graph->axis_count, f = test->graph->factor_count;
    const size_t cells = (size_t)1 << test->window, assignments = (size_t)1 << n;
    const size_t table = f * cells * sizeof(int64_t), state = FACTOR_ENTRIES / 2 * sizeof(int64_t);
    /* §02 mesh.work.v1 source ceilings. Validate the original typed
     * scopes, arities, order and fixed-width entries and write their
     * decoded table by byte. Each transfer cell allows 64 units for
     * word operations, indexing and control, plus two byte-priced
     * state passes per factor for setup and updates. The explicit
     * ceiling includes every candidate and every factor read, even
     * in the Boolean case where assignments can short-circuit. Both
     * produce the same materialized i64 result. */
    const size_t unpack = 256 + 32 * n + 32 * f + 64 * f * cells + table;
    const size_t transfer = 128 + 64 * f * cells + 2 * f * state + 32 * cells;
    const size_t enumerate = 128 + assignments * (32 + 64 * f);
    return (FactorWorkCap){unpack + (explicit ? enumerate : transfer) + sizeof(int64_t),
                          factor_cap_resident(test) + table + (explicit ? 0 : 2 * state) + sizeof(int64_t) + 256};
}

static MeshApiStatus factor_reference_at_cap(const FactorWorkCase *test, bool explicit,
                                             FactorWorkCap bound, FactorWorkCap cap)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    const MeshFactorGraphInput *graph = test->graph;
    int64_t *weights = malloc(graph->factor_count * ((size_t)1 << test->window) * sizeof *weights);
    if (!weights) exit(1);
    factor_cap_unpack(test, weights);
    const size_t n = graph->axis_count, window = test->window;
    int64_t output;
    if (graph->domain == MESH_DOMAIN_BOOL)
        output = explicit ? factor_cap_bool_enumerate(weights, n, window) : factor_cap_bool_transfer(weights, n, window);
    else
        output = explicit ? factor_enumerate(weights, n, window) : factor_transfer(weights, n, window);
    if (output != test->expected) exit(2);
    free(weights);
    return MESH_OK;
}

static FactorWorkTrial factor_mesh_at_cap(const FactorWorkCase *test, bool pinned, FactorWorkCap cap)
{
    const MeshRequest request = {.operation_id = "function.sum"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = factor_cap_resident(test);
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *graph = NULL, *answer = NULL;
    FactorWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "factor.graph@1", test->graph, sizeof *test->graph, &graph);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && graph) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *operands[] = {graph};
        MeshValue *value = graph;
        trial.stage = "sum";
        trial.status = pinned ? mesh_call_specialist(ctx, "S33.factor_graph.sum.v1", &request, operands, 1, NULL, &value)
                              : mesh_call(ctx, &request, operands, 1, NULL, &value);
        trial.summing = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) answer = value;
        else if (value != graph) exit(2);
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(answer, &info));
        if (info.domain != test->graph->domain || info.guarantee != MESH_PRECISION_EXACT) exit(2);
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t decoded = INT64_MIN;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, answer, &decoded);
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (decoded != test->expected) exit(2);
            trial.stage = "complete";
        } else if (decoded != INT64_MIN) {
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
        mesh_value_release(answer);
        mesh_value_release(graph);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t factor_mesh_minimum(const FactorWorkCase *test, bool pinned, FactorWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(factor_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (factor_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void factor_cap_adjacent(const char *label, const FactorWorkCase *test, FactorWorkCap cap,
                                FactorWorkCap transfer, FactorWorkCap explicit, bool by_bytes)
{
    if (by_bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !by_bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const FactorWorkTrial direct = factor_mesh_at_cap(test, true, cap);
    const FactorWorkTrial routed = factor_mesh_at_cap(test, false, cap);
    const MeshApiStatus a = factor_reference_at_cap(test, false, transfer, cap);
    const MeshApiStatus b = factor_reference_at_cap(test, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_factor_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " transfer=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, by_bytes ? "bytes" : "work", cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b),
           recurrence_cap_status(direct.status), recurrence_cap_status(routed.status), direct.stage, routed.stage);
}

static int64_t factor_cap_oracle(const MeshFactorGraphInput *graph, const uint32_t *limbs, size_t cells)
{
    /* Enumerate using each actual scope and the public row-major convention.
     * Unlike the two optimized references, this loop never assumes that
     * a factor is a contiguous window or that adjacent scopes overlap. */
    int64_t total = 0;
    for (uint64_t assignment = 0; assignment < (UINT64_C(1) << graph->axis_count); ++assignment) {
        int64_t product = 1;
        for (size_t f = 0; f < graph->factor_count; ++f) {
            size_t index = 0;
            for (size_t axis = 0; axis < graph->axis_count; ++axis)
                if (graph->factors[f].scope & (UINT64_C(1) << axis))
                    index = 2 * index + (size_t)((assignment >> axis) & 1);
            product *= limbs[f * cells + index];
        }
        total += product;
    }
    return graph->domain == MESH_DOMAIN_BOOL ? total > 0 : total;
}

static void factor_work_cap_case(size_t n, size_t window, unsigned width, MeshDomain domain, uint32_t seed)
{
    /* Only the first NAT factor can have weights above one. The total is
     * bounded by (2^16)*31 and the complete result is exact in i64. */
    if (window < 2 || window > FACTOR_WINDOW || n <= window || n > FACTOR_CAP_AXES || !width || width > 5)
        exit(2);
    const size_t f = n - window + 1, cells = (size_t)1 << window;
    uint64_t axes[FACTOR_CAP_AXES];
    size_t arities[FACTOR_CAP_AXES], order[FACTOR_CAP_AXES];
    MeshFactorInput factors[FACTOR_CAP_AXES];
    uint32_t *limbs = malloc(f * cells * sizeof *limbs), state = seed;
    MeshNumberInput *typed = calloc(f * cells, sizeof *typed);
    if (!limbs || !typed) exit(1);
    for (size_t i = 0; i < n; ++i) {
        axes[i] = i;
        arities[i] = 2;
        order[i] = i;
    }
    const uint32_t leading = UINT32_C(1) << (width - 1);
    for (size_t k = 0; k < f; ++k) {
        factors[k] = (MeshFactorInput){((uint64_t)cells - 1) << k, cells, typed + k * cells};
        for (size_t j = 0; j < cells; ++j) {
            const uint32_t word = matrix_word(&state);
            uint32_t value;
            if (domain == MESH_DOMAIN_BOOL) {
                value = ((word >> 24) & 3u) == 0 || j + 1 == cells;
                /* Two successive windows on seed two require opposite
                 * values of the same shared axis. Other seeds plant
                 * an all-ones assignment. */
                if (seed == 2 && k == 0) value &= !(j & ((size_t)1 << (window - 2)));
                if (seed == 2 && k == 1) value &= !!(j & ((size_t)1 << (window - 1)));
            } else {
                value = k ? j == 0 || (word >> 29) != 0 : leading + ((word >> 16) & (leading - 1));
            }
            const size_t i = k * cells + j;
            limbs[i] = value;
            if (value) typed[i].numerator = (MeshIntegerInput){1, 1, &limbs[i]};
        }
    }
    const MeshFactorGraphInput graph = {domain, n, f, n, axes, arities, order, factors};
    const FactorWorkCase test = {&graph, window, factor_cap_oracle(&graph, limbs, cells)};
    if (domain == MESH_DOMAIN_BOOL && test.expected != (seed != 2)) exit(2);
    const FactorWorkCap transfer = factor_reference_cap(&test, false), explicit = factor_reference_cap(&test, true);
    const FactorWorkCap search = {UINT32_MAX, FACTOR_CAP_SEARCH_BYTES};
    const size_t direct_work = factor_mesh_minimum(&test, true, search, false);
    const size_t routed_work = factor_mesh_minimum(&test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_work, routed_work),
                                           recurrence_cap_max(transfer.work, explicit.work));
    const FactorWorkCap fixed_work = {work, search.bytes};
    const size_t direct_bytes = factor_mesh_minimum(&test, true, fixed_work, true);
    const size_t routed_bytes = factor_mesh_minimum(&test, false, fixed_work, true);
    const FactorWorkCap cap = {work, recurrence_cap_max(recurrence_cap_max(direct_bytes, routed_bytes),
                                                        recurrence_cap_max(transfer.bytes, explicit.bytes))};
    BenchTimes samples = {0};
    FactorWorkTrial direct = {.status = MESH_INTERNAL};
    FactorWorkTrial routed = {.status = MESH_INTERNAL};
    MeshApiStatus checked2 = MESH_INTERNAL;
    MeshApiStatus checked3 = MESH_INTERNAL;
    MEASURE_SET(true,
        MEASURE_TRIAL(samples.direct, direct, factor_mesh_at_cap(&test, true, cap)),
        MEASURE_TRIAL(samples.routed, routed, factor_mesh_at_cap(&test, false, cap)),
        MEASURE(samples.structured, checked2, factor_reference_at_cap(&test, false, transfer, cap)),
        MEASURE(samples.explicit_job, checked3, factor_reference_at_cap(&test, true, explicit, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(checked2);
    CHECK(checked3);
    char label[140];
    snprintf(label, sizeof label, "domain=%s axes=%zu window=%zu factors=%zu width=%u seed=%u assignments=%zu",
             domain == MESH_DOMAIN_BOOL ? "bool" : "nat", n, window, f, width, (unsigned)seed, (size_t)1 << n);
    print_times(&samples, true);
    printf("work_caps_factor %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=i64:%zu result=%" PRId64
           " transfer=ok explicit=ok direct=ok routed=ok transfer_upper_work=%zu explicit_upper_work=%zu"
           " transfer_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_import_work=%zu direct_sum_work=%zu direct_decode_work=%zu"
           " routed_import_work=%zu routed_sum_work=%zu routed_decode_work=%zu"
           " direct_peak_bytes=%zu routed_peak_bytes=%zu\n",
           label, cap.work, cap.bytes, sizeof test.expected, test.expected, transfer.work, explicit.work, transfer.bytes, explicit.bytes,
           direct_work, routed_work, FACTOR_CAP_SEARCH_BYTES, direct_bytes, routed_bytes, direct.work, routed.work,
           direct.importing, direct.summing, direct.decoding, routed.importing, routed.summing, routed.decoding, direct.peak, routed.peak);
    bench_timing_next_row();
    factor_cap_adjacent(label, &test, cap, transfer, explicit, false);
    factor_cap_adjacent(label, &test, cap, transfer, explicit, true);
    free(typed);
    free(limbs);
}

static void run_factor_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        factor_work_cap_case(6, 2, 2, MESH_DOMAIN_NAT, seed);
        factor_work_cap_case(12, 4, 1, MESH_DOMAIN_BOOL, seed);
        factor_work_cap_case(16, 3, 5, MESH_DOMAIN_NAT, seed);
    }
}
