#ifndef MESH_COMPARATIVE_RELATIONS_INCLUDED
#define MESH_COMPARATIVE_RELATIONS_INCLUDED

enum { RELATION_CASE_BYTES = 8 * 1024 * 1024, RELATION_EXPLICIT_PATHS = 65536, RELATION_EXPLICIT_DEPTH = 16 };

typedef struct {
    MeshDomain domain;
    size_t states, fanout, source, target;
    uint64_t length, denominator;
    const size_t *destinations;
    const int64_t *weights;
} RelationFixture;

static int64_t relation_benchmark_extend(MeshDomain domain, int64_t cost, int64_t edge)
{
    if (domain == MESH_DOMAIN_MINPLUS)
        return cost + edge;
    return cost * edge;
}

static int64_t relation_benchmark_merge(MeshDomain domain, int64_t left, int64_t right)
{
    if (domain == MESH_DOMAIN_BOOL)
        return left || right;
    if (domain == MESH_DOMAIN_MINPLUS)
        return left < right ? left : right;
    return left + right;
}

static int64_t relation_benchmark_dfa(const RelationFixture *f)
{
    size_t *seen = malloc(f->states * sizeof *seen);
    if (!seen)
        exit(1);
    for (size_t i = 0; i < f->states; ++i)
        seen[i] = SIZE_MAX;
    size_t state = f->source, visited = 0;
    while (visited < f->length && seen[state] == SIZE_MAX) {
        seen[state] = visited++;
        state = f->destinations[state];
    }
    if (visited < f->length) {
        uint64_t rest = (f->length - visited) % (visited - seen[state]);
        while (rest--)
            state = f->destinations[state];
    }
    free(seen);
    return state == f->target;
}

/* Evaluate the selected entry by propagating only the requested source row. */
static int64_t relation_benchmark_frontier(const RelationFixture *f)
{
    if (f->domain == MESH_DOMAIN_BOOL && f->fanout == 1)
        return relation_benchmark_dfa(f);
    int64_t *scratch = malloc(2 * f->states * sizeof *scratch);
    if (!scratch)
        exit(1);
    int64_t *current = scratch, *next = scratch + f->states;
    const int64_t zero = f->domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0;
    for (size_t i = 0; i < f->states; ++i)
        current[i] = zero;
    current[f->source] = f->domain == MESH_DOMAIN_MINPLUS ? 0 : 1;
    for (uint64_t step = 0; step < f->length; ++step) {
        for (size_t i = 0; i < f->states; ++i)
            next[i] = zero;
        for (size_t i = 0; i < f->states; ++i) {
            if (current[i] == zero)
                continue;
            for (size_t j = 0; j < f->fanout; ++j) {
                const size_t edge = i * f->fanout + j, destination = f->destinations[edge];
                const int64_t cost = relation_benchmark_extend(f->domain, current[i], f->weights[edge]);
                next[destination] = relation_benchmark_merge(f->domain, next[destination], cost);
            }
        }
        int64_t *swap = current;
        current = next;
        next = swap;
    }
    const int64_t value = current[f->target];
    free(scratch);
    return value;
}

static int64_t relation_benchmark_paths(const RelationFixture *f, size_t state, uint64_t rest, int64_t cost)
{
    const int64_t zero = f->domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0;
    if (!rest)
        return state == f->target ? cost : zero;
    int64_t total = zero;
    for (size_t j = 0; j < f->fanout; ++j) {
        const size_t edge = state * f->fanout + j;
        const int64_t extended = relation_benchmark_extend(f->domain, cost, f->weights[edge]);
        const int64_t next = relation_benchmark_paths(f, f->destinations[edge], rest - 1, extended);
        total = relation_benchmark_merge(f->domain, total, next);
    }
    return total;
}

static int64_t relation_benchmark_explicit(const RelationFixture *f)
{
    if (f->domain == MESH_DOMAIN_BOOL && f->fanout == 1) {
        size_t state = f->source;
        for (uint64_t i = 0; i < f->length; ++i)
            state = f->destinations[state];
        return state == f->target;
    }
    return relation_benchmark_paths(f, f->source, f->length, f->domain == MESH_DOMAIN_MINPLUS ? 0 : 1);
}

static bool relation_benchmark_can_enumerate(const RelationFixture *f)
{
    if (f->domain == MESH_DOMAIN_BOOL && f->fanout == 1)
        return f->length <= RELATION_EXPLICIT_PATHS;
    if (f->length > RELATION_EXPLICIT_DEPTH)
        return false;
    size_t count = 1;
    for (uint64_t i = 0; i < f->length; ++i) {
        if (count > RELATION_EXPLICIT_PATHS / f->fanout)
            return false;
        count *= f->fanout;
    }
    return true;
}

static void relation_benchmark_format(const RelationFixture *f, int64_t value, char text[CANONICAL_BYTES])
{
    if (f->domain == MESH_DOMAIN_MINPLUS && value == INT64_MAX)
        snprintf(text, CANONICAL_BYTES, "+inf");
    else
        fraction_text(text, value, f->denominator);
}

static void relation_benchmark_profile(MeshDomain domain, size_t n, size_t fanout, unsigned width,
                                       uint64_t length, bool compose, uint32_t seed, bool mixed)
{
    const bool functional = domain == MESH_DOMAIN_BOOL && fanout == 1;
    const bool rational = domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_MINPLUS;
    const uint32_t denominator = 2;
    const uint32_t divisors[] = {2, 3, 4, 5, 6, 10, 12};
    const uint32_t scale = mixed ? 60 : denominator;
    const size_t edge_count = n * fanout, cells = n * n;
    uint32_t random = seed;
    double t0 = now();
    size_t *next = malloc(edge_count * sizeof *next);
    int64_t *weight = malloc(edge_count * sizeof *weight);
    if (!next || !weight)
        exit(1);
    const size_t stride = ((matrix_word(&random) >> 9) % n) | 1u;
    const uint32_t high = UINT32_C(1) << (width - 1);
    for (size_t row = 0; row < n; ++row)
        for (size_t k = 0; k < fanout; ++k) {
            const size_t edge = row * fanout + k;
            size_t destination = (row + stride) % n;
            if (!functional) {
                destination = (matrix_word(&random) >> 9) % n;
                for (;;) {
                    bool duplicate = false;
                    for (size_t j = 0; j < k; ++j)
                        duplicate |= next[row * fanout + j] == destination;
                    if (!duplicate)
                        break;
                    destination = (destination + 1) % n;
                }
            }
            next[edge] = destination;
            const uint32_t bits = matrix_word(&random);
            weight[edge] = domain == MESH_DOMAIN_BOOL ? 1 : (int64_t)(high | ((bits >> 12) & (high - 1)));
            if (mixed)
                weight[edge] *= scale / divisors[(edge + seed) % (sizeof divisors / sizeof *divisors)];
            if (domain == MESH_DOMAIN_MINPLUS && (bits & UINT32_C(0x80000000)))
                weight[edge] = -weight[edge];
        }
    const size_t source = (matrix_word(&random) >> 9) % n;
    size_t target = source;
    if (functional) {
        target = (source + (size_t)(length % n) * stride) % n;
        if (seed == 3)
            target = (target + 1) % n;
    } else {
        for (uint64_t i = 0; i < length; ++i)
            target = next[target * fanout];
        if (!length && seed == 3)
            target = (target + 1) % n;
    }
    const double construction = now() - t0;
    uint64_t result_denominator = rational && domain != MESH_DOMAIN_Q ? denominator : 1;
    if (domain == MESH_DOMAIN_Q)
        for (uint64_t step = 0; step < length; ++step) {
            if (result_denominator > (uint64_t)INT64_MAX / scale)
                exit(2);
            result_denominator *= scale;
        }
    const RelationFixture fixture = {domain, n, fanout, source, target, length, result_denominator, next, weight};

    t0 = now();
    uint64_t *labels = malloc(n * sizeof *labels);
    uint32_t *magnitudes = malloc(edge_count * sizeof *magnitudes);
    MeshNumberInput *entries = calloc(cells, sizeof *entries);
    if (!labels || !magnitudes || !entries)
        exit(1);
    if (domain == MESH_DOMAIN_MINPLUS)
        for (size_t i = 0; i < cells; ++i)
            entries[i].positive_infinity = true;
    for (size_t row = 0; row < n; ++row) {
        labels[row] = 1009 + 2 * (n - row);
        for (size_t k = 0; k < fanout; ++k) {
            const size_t edge = row * fanout + k;
            const uint32_t *divisor = mixed ? &divisors[(edge + seed) % (sizeof divisors / sizeof *divisors)] : &denominator;
            const int64_t value = weight[edge] / (scale / *divisor);
            magnitudes[edge] = (uint32_t)(value < 0 ? -value : value);
            entries[row * n + next[edge]] = (MeshNumberInput){
                .numerator = {value < 0 ? -1 : 1, 1, &magnitudes[edge]},
                .denominator = {rational ? 1 : 0, rational ? 1u : 0u, rational ? divisor : NULL},
            };
        }
    }
    const MeshRelationInput model = {domain, n, n, labels, labels, entries};
    const double encoding = now() - t0;
    const size_t source_bytes = edge_count * (sizeof *next + sizeof *weight);
    const size_t encoded_bytes = n * sizeof *labels + edge_count * sizeof *magnitudes + cells * sizeof *entries;
    const size_t baseline_scratch = n * (functional ? sizeof(size_t) : 2 * sizeof(int64_t)) + CANONICAL_BYTES;
    if (source_bytes + encoded_bytes >= RELATION_CASE_BYTES || source_bytes + baseline_scratch > RELATION_CASE_BYTES)
        exit(2);
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX / 4;
    cfg.budget.live_bytes = RELATION_CASE_BYTES - source_bytes - encoded_bytes;
    MeshContext *ctx = NULL;
    MeshValue *relation = NULL;
    CHECK(mesh_context_create(&cfg, &ctx));
    t0 = now();
    CHECK(mesh_value_import(ctx, "relation.chain@1", &model, sizeof model, &relation));
    const double imported = now() - t0;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    MeshValueInfo info;
    CHECK(mesh_value_describe(relation, &info));
    const MeshAttr exponent = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = length};
    const MeshAttr coordinates[] = {{"row", MESH_ATTR_U64, {.u64 = source}}, {"col", MESH_ATTR_U64, {.u64 = target}}};
    const MeshRequest calculate = {compose ? "relation.compose" : "relation.power", compose ? NULL : &exponent,
                                   compose ? 0u : 1u}, endpoint = {"relation.endpoint", coordinates, 2};
    const char *pin = compose ? "S14.relation.compose.v1" : "S14.relation.power.v1";
    const MeshValue *operands[] = {relation, relation};
    const size_t operand_count = compose ? 2 : 1;
    t0 = now();
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId input[2], accumulated, output;
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &input[0]));
    input[1] = input[0];
    CHECK(mesh_graph_add(graph, &calculate, input, operand_count, &accumulated));
    CHECK(mesh_graph_add(graph, &endpoint, &accumulated, 1, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, operands, 1, NULL, &plan));
    const double planning = now() - t0;
    const size_t plan_work = mesh_context_usage(ctx).charged_work - import_work;
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    printf("route=%s\n", (const char *)explanation.data);
    mesh_blob_release(ctx, &explanation);

    const int64_t expected = relation_benchmark_frontier(&fixture);
    const bool explicit_enabled = relation_benchmark_can_enumerate(&fixture);
    char expected_text[CANONICAL_BYTES];
    relation_benchmark_format(&fixture, expected, expected_text);
    double conventional[REPS], enumeration[REPS], conventional_decode[REPS], enumeration_decode[REPS];
    double calls[3][REPS], decode[3][REPS];
    size_t charged[3] = {0}, emitted[3] = {0};
    for (size_t rep = 0; rep < REPS; ++rep) {
        t0 = now();
        int64_t value = relation_benchmark_frontier(&fixture);
        conventional[rep] = now() - t0;
        sink = value;
        if (value != expected)
            exit(2);
        if (rational) {
            char text[CANONICAL_BYTES];
            t0 = now();
            relation_benchmark_format(&fixture, value, text);
            conventional_decode[rep] = now() - t0;
            if (strcmp(text, expected_text))
                exit(2);
        }
        if (explicit_enabled) {
            t0 = now();
            value = relation_benchmark_explicit(&fixture);
            enumeration[rep] = now() - t0;
            sink = value;
            if (value != expected)
                exit(2);
            if (rational) {
                char text[CANONICAL_BYTES];
                t0 = now();
                relation_benchmark_format(&fixture, value, text);
                enumeration_decode[rep] = now() - t0;
                if (strcmp(text, expected_text))
                    exit(2);
            }
        }
        for (size_t method = 0; method < 3; ++method) {
            MeshValue *result = NULL;
            const MeshAccounting before = mesh_context_usage(ctx);
            t0 = now();
            if (method == 2) {
                CHECK(mesh_plan_run(ctx, plan, operands, 1, &result, 1));
            } else {
                MeshValue *product = NULL;
                if (method == 0)
                    CHECK(mesh_call_specialist(ctx, pin, &calculate, operands, operand_count, NULL, &product));
                else
                    CHECK(mesh_call(ctx, &calculate, operands, operand_count, NULL, &product));
                const MeshValue *endpoint_input[] = {product};
                if (method == 0)
                    CHECK(mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &endpoint, endpoint_input, 1, NULL, &result));
                else
                    CHECK(mesh_call(ctx, &endpoint, endpoint_input, 1, NULL, &result));
                mesh_value_release(product);
            }
            calls[method][rep] = now() - t0;
            charged[method] = mesh_context_usage(ctx).charged_work - before.charged_work;
            t0 = now();
            if (rational) {
                MeshBlob text = {0};
                CHECK(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &text));
                decode[method][rep] = now() - t0;
                if (text.size != strlen(expected_text) || memcmp(text.data, expected_text, text.size))
                    exit(2);
                mesh_blob_release(ctx, &text);
            } else {
                CHECK(mesh_value_get_i64(ctx, result, &value));
                decode[method][rep] = now() - t0;
                if (value != expected)
                    exit(2);
            }
            emitted[method] = mesh_context_usage(ctx).emitted_bytes - before.emitted_bytes;
            mesh_value_release(result);
        }
    }
    const MeshAccounting usage = mesh_context_usage(ctx);
    if (usage.peak_bytes > cfg.budget.live_bytes)
        exit(2);
    const char *name = domain == MESH_DOMAIN_BOOL ? "BOOL" : domain == MESH_DOMAIN_NAT ? "NAT" :
                       domain == MESH_DOMAIN_Q ? "Q" : "MINPLUS";
    printf("%s operation=%s domain=%s states=%zu fanout=%zu length=%" PRIu64 " width=%u denominator=%u seed=%u "
           "source=%zu target=%zu analytic_paths=%zu^%" PRIu64 " case_cap_bytes=%u input_bytes=%zu "
           "encoded_bytes=%zu stored_bytes=%zu peak_bytes=%zu baseline_payload_bytes=%zu "
           "output=%s output_bytes=%zu result=%s construction_us=%.3f encode_us=%.3f import_us=%.3f plan_us=%.3f "
           "import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu oracle=exact_match",
           mixed ? "relation_mixed_power" : "relation_chain", compose ? "compose_endpoint" : "power_endpoint",
           name, n, fanout, length, width, rational ? (unsigned)scale : 1u, (unsigned)seed,
           source, target, fanout, length, (unsigned)RELATION_CASE_BYTES, source_bytes, encoded_bytes,
           info.stored_bytes, usage.peak_bytes, source_bytes + baseline_scratch, rational ? "canonical" : "i64",
           emitted[2], expected_text, construction * 1e6, encoding * 1e6, imported * 1e6, planning * 1e6,
           import_work, plan_work, charged[0], charged[1], charged[2]);
    report("structured", conventional);
    if (rational)
        report("structured_decode", conventional_decode);
    if (explicit_enabled) {
        report("enumeration", enumeration);
        if (rational)
            report("enumeration_decode", enumeration_decode);
    } else {
        printf(" enumeration=not_run_analytic_%s_above_limit", functional ? "steps" : "paths_or_depth");
    }
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *exports[] = {"direct_decode", "routed_decode", "reuse_decode"};
    for (size_t method = 0; method < 3; ++method) {
        if (emitted[method] != emitted[2])
            exit(2);
        report(methods[method], calls[method]);
        report(exports[method], decode[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(relation);
    CHECK(mesh_context_destroy(ctx));
    free(entries);
    free(magnitudes);
    free(labels);
    free(weight);
    free(next);
}

static void relation_benchmark_case(MeshDomain domain, size_t n, size_t fanout, unsigned width,
                                    uint64_t length, bool compose, uint32_t seed)
{
    relation_benchmark_profile(domain, n, fanout, width, length, compose, seed, false);
}

static void mixed_relation_power_sweep(void)
{
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        relation_benchmark_profile(MESH_DOMAIN_Q, 3, 2, 1, 3, false, seed, true);
        relation_benchmark_profile(MESH_DOMAIN_Q, 4, 2, 1, 3, false, seed, true);
        if (SIZE_MAX > UINT32_MAX)
            relation_benchmark_profile(MESH_DOMAIN_Q, 6, 2, 1, 3, false, seed, true);
        relation_benchmark_profile(MESH_DOMAIN_Q, 3, 3, 3, 4, false, seed, true);
        relation_benchmark_profile(MESH_DOMAIN_Q, 3, 3, 1, 6, false, seed, true);
        relation_benchmark_profile(MESH_DOMAIN_Q, 3, 2, 5, 3, false, seed, true);
    }
}

static void relation_chain_sweep(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_MINPLUS};
    const uint64_t lengths[] = {0, 1, 4, 8, 16, 32}, rational_lengths[] = {0, 1, 3};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t d = 0; d < sizeof domains / sizeof domains[0]; ++d) {
            const MeshDomain domain = domains[d];
            const size_t limit = domain == MESH_DOMAIN_BOOL || domain == MESH_DOMAIN_NAT ? 64 : 16;
            for (size_t n = 4; n <= limit; n *= 2)
                relation_benchmark_case(domain, n, 2, 1, 2, false, seed);
            const uint64_t *sweep = domain == MESH_DOMAIN_Q ? rational_lengths : lengths;
            const size_t count = domain == MESH_DOMAIN_Q ? sizeof rational_lengths / sizeof rational_lengths[0] :
                                 sizeof lengths / sizeof lengths[0];
            for (size_t i = 0; i < count; ++i)
                relation_benchmark_case(domain, 8, 2, 1, sweep[i], false, seed);
            relation_benchmark_case(domain, 8, 1, 1, 2, false, seed);
            relation_benchmark_case(domain, 8, 4, 1, 2, false, seed);
            if (domain != MESH_DOMAIN_BOOL)
                for (unsigned width = 5; width <= 9; width += 4)
                    relation_benchmark_case(domain, 8, 2, width, 2, false, seed);
            relation_benchmark_case(domain, 8, 2, 1, 2, true, seed);
        }
        const uint64_t dfa_lengths[] = {64, 4096, UINT64_C(1) << 20};
        for (size_t i = 0; i < sizeof dfa_lengths / sizeof dfa_lengths[0]; ++i)
            relation_benchmark_case(MESH_DOMAIN_BOOL, 8, 1, 1, dfa_lengths[i], false, seed);
    }
}

#endif
