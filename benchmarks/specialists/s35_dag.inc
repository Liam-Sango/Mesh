enum { DAG_WORK_SEARCH_BYTES = 256 * 1024 };

typedef struct { size_t work, bytes; } DagWorkCap;
typedef struct {
    MeshNumericDagInput graph;
    size_t length, paths, visits;
    int64_t expected;
} DagWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, totaling, decoding;
} DagWorkTrial;

static size_t dag_cap_resident(const DagWorkCase *test)
{
    const MeshNumericDagInput *g = &test->graph;
    return sizeof *test + sizeof(MeshRequest) + 2 * sizeof(size_t) +
           (g->vertex_count - 1) * sizeof(uint32_t) + g->edge_count * sizeof(MeshNumericDagEdge);
}

static void dag_cap_validate(const MeshNumericDagInput *g)
{
    if (g->domain != MESH_DOMAIN_NAT || g->vertex_count < 2 || !g->edges ||
        g->source_count != 1 || !g->sources || g->sources[0] != 0 ||
        g->sink_count != 1 || !g->sinks || g->sinks[0] != g->vertex_count - 1) exit(2);
    size_t prior = 0;
    for (size_t i = 0; i < g->edge_count; ++i) {
        const MeshNumericDagEdge *edge = &g->edges[i];
        const MeshNumberInput *w = &edge->weight;
        if (edge->from < prior || edge->from >= edge->to || edge->to >= g->vertex_count ||
            w->numerator.sign != 1 || w->numerator.limb_count != 1 || !w->numerator.limbs ||
            !*w->numerator.limbs || w->denominator.limb_count || w->positive_infinity) exit(2);
        prior = edge->from;
    }
}

static int64_t dag_cap_explicit_visit(const MeshNumericDagInput *g, const size_t *offsets,
                                     size_t vertex, int64_t weight)
{
    if (vertex == g->sinks[0]) return weight;
    int64_t total = 0;
    for (size_t i = offsets[vertex]; i < offsets[vertex + 1]; ++i) {
        const MeshNumericDagEdge *edge = &g->edges[i];
        total += dag_cap_explicit_visit(g, offsets, edge->to, weight * *edge->weight.numerator.limbs);
    }
    return total;
}

static int64_t dag_cap_explicit(const MeshNumericDagInput *g)
{
    size_t *offsets = calloc(g->vertex_count + 1, sizeof *offsets);
    if (!offsets) exit(1);
    for (size_t i = 0; i < g->edge_count; ++i) ++offsets[g->edges[i].from + 1];
    for (size_t v = 1; v <= g->vertex_count; ++v) offsets[v] += offsets[v - 1];
    const int64_t total = dag_cap_explicit_visit(g, offsets, g->sources[0], 1);
    free(offsets);
    return total;
}

static DagWorkCap dag_reference_cap(const DagWorkCase *test, bool explicit)
{
    const size_t n = test->graph.vertex_count, e = test->graph.edge_count;
    const size_t totals = n * sizeof(int64_t), offsets = (n + 1) * sizeof(size_t);
    /* §02 mesh.work.v1 source ceilings for the positive one-limb fixtures.
     * Both jobs reserve fixed entry, allocation and cleanup work and check
     * every typed edge (indices, order, sign, limb count, pointer and value).
     * Propagation charges zeroed totals, reads, one multiply/add and loop
     * control per edge. Explicit traversal charges zeroed offsets, an
     * offset count per edge and prefix sum per vertex. Its visit allowance
     * covers argument formation, branch and loop control, weight loads,
     * multiplication, result accumulation and return. Every loop edge
     * leads to a counted child visit. Both jobs write one i64 scalar. */
    const size_t validation = 256 + 96 * e;
    const size_t computation = explicit ? offsets + 32 * (e + n) + 96 * test->visits : totals + 64 * e;
    const size_t scratch = explicit ? offsets + 192 * (test->length + 1) : totals;
    return (DagWorkCap){validation + computation + sizeof(int64_t),
                        dag_cap_resident(test) + 256 + scratch + sizeof(int64_t)};
}

static MeshApiStatus dag_reference_at_cap(const DagWorkCase *test, bool explicit, DagWorkCap bound, DagWorkCap cap,
                                          int64_t *result)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    dag_cap_validate(&test->graph);
    *result = explicit ? dag_cap_explicit(&test->graph) : dag_propagate(&test->graph, test->graph.vertex_count, 0);
    return MESH_OK;
}

static MeshApiStatus dag_reference_trial(const DagWorkCase *test, bool explicit, DagWorkCap bound, DagWorkCap cap)
{
    int64_t result = INT64_MIN;
    const MeshApiStatus status = dag_reference_at_cap(test, explicit, bound, cap, &result);
    if (result != (status == MESH_OK ? test->expected : INT64_MIN)) exit(2);
    return status;
}

static DagWorkTrial dag_mesh_at_cap(const DagWorkCase *test, bool pinned, DagWorkCap cap)
{
    const MeshRequest request = {.operation_id = "graph.path_total"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = dag_cap_resident(test);
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *graph = NULL, *answer = NULL;
    DagWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "graph.dag@1/numeric-input", &test->graph, sizeof test->graph, &graph);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && graph) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *operands[] = {graph};
        MeshValue *value = graph;
        trial.stage = "total";
        trial.status = pinned ? mesh_call_specialist(ctx, "S35.numeric_dag.path_total.v1", &request, operands, 1, NULL, &value)
                              : mesh_call(ctx, &request, operands, 1, NULL, &value);
        trial.totaling = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) answer = value;
        else if (value != graph) exit(2);
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(answer, &info));
        if (info.domain != MESH_DOMAIN_NAT || info.guarantee != MESH_PRECISION_EXACT) exit(2);
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t decoded = INT64_MIN;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, answer, &decoded);
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
        if (decoded != (trial.status == MESH_OK ? test->expected : INT64_MIN)) exit(2);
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
        mesh_value_release(graph);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t dag_mesh_minimum(const DagWorkCase *test, bool pinned, DagWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(dag_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (dag_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void dag_cap_adjacent(const char *label, const DagWorkCase *test, DagWorkCap cap,
                             DagWorkCap propagation, DagWorkCap explicit, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const DagWorkTrial direct = dag_mesh_at_cap(test, true, cap);
    const DagWorkTrial routed = dag_mesh_at_cap(test, false, cap);
    const MeshApiStatus a = dag_reference_trial(test, false, propagation, cap);
    const MeshApiStatus b = dag_reference_trial(test, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_dag_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " propagation=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b),
           recurrence_cap_status(direct.status), recurrence_cap_status(routed.status), direct.stage, routed.stage);
}

static void dag_work_cap_case(size_t fanout, size_t length, unsigned width, uint32_t seed)
{
    const size_t source = 0, sink_node = 1 + (length - 1) * fanout;
    const size_t e = 2 * fanout + (length - 2) * fanout * fanout;
    MeshNumericDagEdge *edges = malloc(e * sizeof *edges);
    uint32_t *weights = malloc(sink_node * sizeof *weights);
    if (!edges || !weights) exit(1);
    DagWorkCase test = {.graph = {MESH_DOMAIN_NAT, sink_node + 1, e, 1, 1, edges, &source, &sink_node},
                        .length = length, .paths = 1, .visits = 1, .expected = 1};
    uint32_t state = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    const uint32_t leading = UINT32_C(1) << (width - 1);
    size_t used = 0;
    /* A complete path chooses one vertex per layer. Its weight is the
     * product of the chosen arrival weights. Distributivity gives the
     * oracle as the product of layer sums, including the singleton sink.
     * All path products and partial sums fit i64: (4*31)^8*31 < INT64_MAX. */
    for (size_t step = 0; step < length; ++step) {
        const size_t from = step ? 1 + (step - 1) * fanout : source;
        const size_t sources = step ? fanout : 1;
        const size_t to = 1 + step * fanout, targets = step + 1 == length ? 1 : fanout;
        uint32_t layer_sum = 0;
        for (size_t j = 0; j < targets; ++j) {
            uint32_t *weight = &weights[to + j - 1];
            const uint32_t draw = matrix_word(&state) >> 8;
            *weight = j ? 1 + draw % largest : leading + draw % leading;
            layer_sum += *weight;
        }
        test.expected *= layer_sum;
        test.paths *= targets;
        test.visits += test.paths;
        for (size_t i = 0; i < sources; ++i)
            for (size_t j = 0; j < targets; ++j)
                edges[used++] = (MeshNumericDagEdge){from + i, to + j, {.numerator = {1, 1, &weights[to + j - 1]}}};
    }
    if (used != e) exit(2);

    const DagWorkCap propagation = dag_reference_cap(&test, false), explicit = dag_reference_cap(&test, true);
    const DagWorkCap search = {UINT32_MAX, DAG_WORK_SEARCH_BYTES};
    const size_t pin_work = dag_mesh_minimum(&test, true, search, false);
    const size_t route_work = dag_mesh_minimum(&test, false, search, false);
    DagWorkCap cap = {recurrence_cap_max(recurrence_cap_max(pin_work, route_work),
                                        recurrence_cap_max(propagation.work, explicit.work)), search.bytes};
    const size_t pin_bytes = dag_mesh_minimum(&test, true, cap, true);
    const size_t route_bytes = dag_mesh_minimum(&test, false, cap, true);
    cap.bytes = recurrence_cap_max(recurrence_cap_max(pin_bytes, route_bytes),
                                   recurrence_cap_max(propagation.bytes, explicit.bytes));
    BenchTimes samples = {0};
    MeshApiStatus checked0 = MESH_INTERNAL;
    MeshApiStatus checked1 = MESH_INTERNAL;
    DagWorkTrial direct = {.status = MESH_INTERNAL};
    DagWorkTrial routed = {.status = MESH_INTERNAL};
    MEASURE_SET(true,
        MEASURE(samples.structured, checked0, dag_reference_trial(&test, false, propagation, cap)),
        MEASURE(samples.explicit_job, checked1, dag_reference_trial(&test, true, explicit, cap)),
        MEASURE_TRIAL(samples.direct, direct, dag_mesh_at_cap(&test, true, cap)),
        MEASURE_TRIAL(samples.routed, routed, dag_mesh_at_cap(&test, false, cap)));
    CHECK(checked0);
    CHECK(checked1);
    CHECK(direct.status);
    CHECK(routed.status);
    char label[80];
    snprintf(label, sizeof label, "fanout=%zu length=%zu width=%u seed=%" PRIu32, fanout, length, width, seed);
    print_times(&samples, true);
    printf("work_caps_dag %s vertices=%zu edges=%zu paths=%zu visits=%zu exact=%" PRId64
           " work_cap=%zu byte_cap=%zu propagation_work_upper=%zu propagation_bytes_upper=%zu"
           " explicit_work_upper=%zu explicit_bytes_upper=%zu direct_work=%zu routed_work=%zu"
           " direct_peak=%zu routed_peak=%zu direct_import_work=%zu routed_import_work=%zu"
           " direct_total_work=%zu routed_total_work=%zu direct_decode_work=%zu routed_decode_work=%zu\n",
           label, sink_node + 1, e, test.paths, test.visits, test.expected, cap.work, cap.bytes, propagation.work,
           propagation.bytes, explicit.work, explicit.bytes, direct.work, routed.work, direct.peak, routed.peak,
           direct.importing, routed.importing, direct.totaling, routed.totaling, direct.decoding, routed.decoding);
    bench_timing_next_row();
    dag_cap_adjacent(label, &test, cap, propagation, explicit, false);
    dag_cap_adjacent(label, &test, cap, propagation, explicit, true);
    free(weights);
    free(edges);
}

static void run_dag_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        dag_work_cap_case(2, 3, 2, seed);
        dag_work_cap_case(3, 5, 4, seed);
        dag_work_cap_case(4, 9, 5, seed);
    }
}
