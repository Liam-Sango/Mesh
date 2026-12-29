enum { REACHABILITY_CAP_SEARCH_BYTES = 256 * 1024 };

typedef struct { size_t work, bytes; } ReachabilityCap;
typedef struct {
    const MeshRequest *request;
    ReachabilityFixture fixture;
    const uint64_t *expected;
    size_t reachable;
} ReachabilityCapCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, traversing, exporting;
} ReachabilityCapTrial;

static size_t reachability_cap_resident(const ReachabilityCapCase *test)
{
    const MeshGraphCsrInput *graph = test->fixture.graph;
    /* Starting CSR, typed descriptors, source and full comparison bitset
     * are shared. Fixture generation and result comparison are outside
     * the jobs. */
    return (graph->vertex_count + 1 + graph->edge_count) * sizeof(size_t) +
           sizeof *graph + sizeof *test + sizeof(MeshRequest) + sizeof(MeshAttr) +
           test->fixture.words * sizeof(uint64_t);
}

static ReachabilityCap reachability_reference_cap(const ReachabilityCapCase *test, bool dense)
{
    const MeshGraphCsrInput *graph = test->fixture.graph;
    const size_t n = graph->vertex_count, e = graph->edge_count, r = test->reachable;
    const size_t output = test->fixture.words * sizeof(uint64_t);
    /* §02 mesh.work.v1 conservative precharges for validated CSR input.
     * Validation covers two offset reads and bounds checks per vertex
     * (24 units), and one destination check per edge (12). Both BFS jobs
     * zero the output by byte and allow 48 units per dequeued vertex for
     * row lookup, terminal tests and queue control. Each CSR edge allows
     * 32 units for lookups, packed test-and-set, possible enqueue and
     * loop control. The dense BFS allows that amount for every tested
     * cell, even when absent, plus the complete matrix initialization
     * and construction. Fixture cycles and component isolation bound the
     * number of dequeued vertices by r. Queue visits materialize the same
     * packed bitset. No data-dependent work is charged as a single unit. */
    const size_t matrix = dense ? n * n : 0;
    const size_t traversal = dense ? 32 * r * n + 24 * e + 16 * n : 32 * e;
    return (ReachabilityCap){256 + 24 * n + 12 * e + output + 48 * r + matrix + traversal,
                             reachability_cap_resident(test) + n * sizeof(size_t) + output + matrix + 256};
}

static bool reachability_reference_input_valid(const MeshGraphCsrInput *graph)
{
    const size_t n = graph->vertex_count, e = graph->edge_count;
    if (!graph->offsets || (e && !graph->destinations) || graph->offsets[0] || graph->offsets[n] != e)
        return false;
    for (size_t i = 0; i < n; ++i)
        if (graph->offsets[i] > graph->offsets[i + 1] || graph->offsets[i + 1] > e)
            return false;
    for (size_t i = 0; i < e; ++i)
        if (graph->destinations[i] >= n)
            return false;
    return true;
}

static MeshApiStatus reachability_reference_at_cap(const ReachabilityCapCase *test, bool dense,
                                                    ReachabilityCap bound, ReachabilityCap cap)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    if (!reachability_reference_input_valid(test->fixture.graph)) exit(2);
    const size_t bytes = test->fixture.words * sizeof *test->expected;
    uint64_t *bits = malloc(bytes);
    if (!bits) exit(1);
    if (dense) reach_dense(&test->fixture, bits);
    else reach_sparse(&test->fixture, bits);
    if (memcmp(bits, test->expected, bytes)) exit(2);
    free(bits);
    return MESH_OK;
}

static ReachabilityCapTrial reachability_mesh_at_cap(const ReachabilityCapCase *test, bool pinned, ReachabilityCap cap)
{
    const size_t bytes = test->fixture.words * sizeof *test->expected;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = reachability_cap_resident(test);
    config.budget.output_bytes = bytes;
    MeshContext *ctx = NULL;
    MeshValue *graph = NULL, *answer = NULL;
    MeshBlob blob = {0};
    ReachabilityCapTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        const MeshGraphCsrInput *input = test->fixture.graph;
        trial.status = mesh_value_import(ctx, "graph.csr@1", input, sizeof *input, &graph);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && graph) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *operands[] = {graph};
        MeshValue *value = graph;
        trial.stage = "reach";
        trial.status = pinned ? mesh_call_specialist(ctx, "S36.csr.reachability.v1", test->request, operands, 1, NULL, &value)
                              : mesh_call(ctx, test->request, operands, 1, NULL, &value);
        trial.traversing = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) answer = value;
        else if (value != graph) exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "export";
        trial.status = mesh_value_export(ctx, answer, "array/row-major-u64", NULL, 0, &blob);
        trial.exporting = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (blob.size != bytes || memcmp(blob.data, test->expected, bytes)) exit(2);
            trial.stage = "complete";
        } else if (blob.data || blob.size || blob._owned) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? bytes : 0)) exit(2);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(answer);
        mesh_value_release(graph);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t reachability_mesh_minimum(const ReachabilityCapCase *test, bool pinned, ReachabilityCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(reachability_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (reachability_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static size_t reachability_cap_max(size_t a, size_t b)
{
    return a > b ? a : b;
}

static const char *reachability_cap_status(MeshApiStatus status)
{
    return status == MESH_OK ? "ok" : "budget";
}

static void reachability_cap_adjacent(const char *label, const ReachabilityCapCase *test, ReachabilityCap cap,
                                      ReachabilityCap sparse, ReachabilityCap dense, bool by_bytes)
{
    if (by_bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !by_bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const ReachabilityCapTrial direct = reachability_mesh_at_cap(test, true, cap);
    const ReachabilityCapTrial routed = reachability_mesh_at_cap(test, false, cap);
    const MeshApiStatus a = reachability_reference_at_cap(test, false, sparse, cap);
    const MeshApiStatus b = reachability_reference_at_cap(test, true, dense, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_reachability_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " csr=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, by_bytes ? "bytes" : "work", cap.work, cap.bytes, reachability_cap_status(a), reachability_cap_status(b),
           reachability_cap_status(direct.status), reachability_cap_status(routed.status), direct.stage, routed.stage);
}

static void reachability_work_cap_case(size_t n, size_t groups, size_t fanout, uint32_t seed)
{
    const size_t e = n * fanout, block = n / groups, words = (n + 63) / 64;
    size_t *csr = malloc((n + 1 + e) * sizeof *csr), *order = malloc(n * sizeof *order);
    uint64_t *expected = calloc(words, sizeof *expected);
    if (!csr || !order || !expected) exit(1);
    size_t *destinations = csr + n + 1;
    uint32_t random = seed;
    for (size_t i = 0; i < n; ++i) {
        csr[i] = i * fanout;
        order[i] = i;
    }
    csr[n] = e;
    for (size_t i = n; i > 1; --i) {
        const size_t j = matrix_word(&random) % i, previous = order[i - 1];
        order[i - 1] = order[j];
        order[j] = previous;
    }
    for (size_t g = 0; g < groups; ++g) {
        const size_t *component = order + g * block;
        for (size_t i = 0; i < block; ++i) {
            size_t *row = destinations + csr[component[i]];
            row[0] = component[(i + 1) % block];
            const size_t rotation = matrix_word(&random) % (block - 2);
            for (size_t j = 1; j < fanout; ++j)
                row[j] = component[(i + 2 + (rotation + j - 1) % (block - 2)) % block];
        }
    }
    const size_t *component = order + (seed % groups) * block;
    const size_t source = component[matrix_word(&random) % block];
    /* The mandatory cycle visits exactly these vertices and extra edges
     * stay within its component. This oracle needs neither traversal. */
    for (size_t i = 0; i < block; ++i) {
        const size_t v = component[i];
        expected[v / 64] |= UINT64_C(1) << (v % 64);
    }
    free(order);
    const MeshGraphCsrInput graph = {n, e, csr, destinations};
    const MeshAttr attr = {.key = "source", .kind = MESH_ATTR_U64, .as.u64 = source};
    const MeshRequest request = {"graph.reachability", &attr, 1};
    const ReachabilityCapCase test = {&request, {&graph, source, words}, expected, block};
    const ReachabilityCap sparse = reachability_reference_cap(&test, false), dense = reachability_reference_cap(&test, true);
    const ReachabilityCap search = {UINT32_MAX, REACHABILITY_CAP_SEARCH_BYTES};
    const size_t direct_work = reachability_mesh_minimum(&test, true, search, false);
    const size_t routed_work = reachability_mesh_minimum(&test, false, search, false);
    const size_t work = reachability_cap_max(reachability_cap_max(direct_work, routed_work),
                                             reachability_cap_max(sparse.work, dense.work));
    const ReachabilityCap fixed_work = {work, search.bytes};
    const size_t direct_bytes = reachability_mesh_minimum(&test, true, fixed_work, true);
    const size_t routed_bytes = reachability_mesh_minimum(&test, false, fixed_work, true);
    const ReachabilityCap cap = {work, reachability_cap_max(reachability_cap_max(direct_bytes, routed_bytes),
                                                            reachability_cap_max(sparse.bytes, dense.bytes))};
    BenchTimes samples = {0};
    ReachabilityCapTrial direct = {.status = MESH_INTERNAL};
    ReachabilityCapTrial routed = {.status = MESH_INTERNAL};
    MeshApiStatus checked2 = MESH_INTERNAL;
    MeshApiStatus checked3 = MESH_INTERNAL;
    MEASURE_SET(true,
        MEASURE_TRIAL(samples.direct, direct, reachability_mesh_at_cap(&test, true, cap)),
        MEASURE_TRIAL(samples.routed, routed, reachability_mesh_at_cap(&test, false, cap)),
        MEASURE(samples.structured, checked2, reachability_reference_at_cap(&test, false, sparse, cap)),
        MEASURE(samples.explicit_job, checked3, reachability_reference_at_cap(&test, true, dense, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(checked2);
    CHECK(checked3);
    uint64_t checksum = 0;
    for (size_t i = 0; i < words; ++i) checksum = checksum * 31 + expected[i];
    char label[160];
    snprintf(label, sizeof label, "vertices=%zu edges=%zu groups=%zu fanout=%zu seed=%u source=%zu reachable=%zu",
             n, e, groups, fanout, (unsigned)seed, source, block);
    print_times(&samples, true);
    printf("work_caps_reachability %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=%zu_u64:%zu checksum=%" PRIu64
           " csr=ok explicit=ok direct=ok routed=ok csr_upper_work=%zu explicit_upper_work=%zu"
           " csr_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_import_work=%zu direct_reach_work=%zu direct_export_work=%zu"
           " routed_import_work=%zu routed_reach_work=%zu routed_export_work=%zu"
           " direct_peak_bytes=%zu routed_peak_bytes=%zu\n",
           label, cap.work, cap.bytes, words, words * sizeof *expected, checksum, sparse.work, dense.work, sparse.bytes, dense.bytes,
           direct_work, routed_work, REACHABILITY_CAP_SEARCH_BYTES, direct_bytes, routed_bytes, direct.work, routed.work,
           direct.importing, direct.traversing, direct.exporting, routed.importing, routed.traversing, routed.exporting,
           direct.peak, routed.peak);
    bench_timing_next_row();
    reachability_cap_adjacent(label, &test, cap, sparse, dense, false);
    reachability_cap_adjacent(label, &test, cap, sparse, dense, true);
    free(expected);
    free(csr);
}

static void run_reachability_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        reachability_work_cap_case(63, 3, 1, seed);
        reachability_work_cap_case(273, 3, 5, seed);
    }
}
