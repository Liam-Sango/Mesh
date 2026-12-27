#include <mesh/formats/dag.h>
#include <mesh/formats/process.h>
#include <mesh/mesh.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void scalar(MeshContext *c, MeshValue *v, const char *op,
                   const char *expected) {
  MeshRequest r = {op, NULL, 0};
  const MeshValue *in[] = {v};
  MeshValue *out = NULL;
  MeshBlob b = {0};
  assert(mesh_call(c, &r, in, 1, NULL, &out) == MESH_OK);
  assert(mesh_value_export(c, out, "text/canonical", NULL, 0, &b) == MESH_OK);
  assert(!strcmp(b.data, expected));
  mesh_blob_release(c, &b);
  mesh_value_release(out);
}
static MeshValue *dag_value(MeshContext *ctx, const char *format, const void *input, size_t size)
{
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, format, input, size, &value) == MESH_OK);
    return value;
}

static MeshValue *dag_call(MeshContext *ctx, const char *implementation, const MeshRequest *request, MeshValue *graph)
{
    const MeshValue *inputs[] = {graph};
    MeshValue *result = NULL;
    const MeshApiStatus status = implementation ? mesh_call_specialist(ctx, implementation, request, inputs, 1, NULL, &result) :
                                                  mesh_call(ctx, request, inputs, 1, NULL, &result);
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s (%s), work=%zu\n", implementation ? implementation : request->operation_id, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message, mesh_context_usage(ctx).charged_work);
    assert(status == MESH_OK);
    return result;
}

static void dag_oracle_receipt(const char *pin, const MeshValue *graph, const MeshValue *result,
                               MeshDomain input_domain, MeshDomain result_domain,
                               const char *oracle, size_t checks)
{
    MeshValueInfo input, output;
    assert(mesh_value_describe(graph, &input) == MESH_OK && input.domain == input_domain);
    assert(mesh_value_describe(result, &output) == MESH_OK && output.domain == result_domain);
    printf("registration_oracle %s inputs=%d domain=%d case=%s checks=%zu\n",
           pin, (int)input.domain, (int)output.domain, oracle, checks);
}

static void dag_reject(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                       MeshValue *input, MeshValue *sentinel, MeshApiStatus expected)
{
    const MeshValue *args[] = {input};
    MeshValue *result = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = implementation ? mesh_call_specialist(ctx, implementation, request, args, 1, NULL, &result) :
                                                  mesh_call(ctx, request, args, 1, NULL, &result);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", implementation ? implementation : request->operation_id,
                mesh_status_string(expected), mesh_status_string(status));
    assert(status == expected && result == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void bad_dag_input(MeshContext *ctx, const char *format, const void *input, size_t size,
                          MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *result = sentinel;
    const size_t before = mesh_context_usage(ctx).live_bytes;
    const MeshApiStatus status = mesh_value_import(ctx, format, input, size, &result);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", format, mesh_status_string(expected), mesh_status_string(status));
    assert(status == expected && result == sentinel && mesh_context_usage(ctx).live_bytes == before);
}

static void check_number(MeshContext *ctx, MeshValue *number, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, number, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
}

static void check_fraction(MeshContext *ctx, MeshValue *number, int64_t numerator, int64_t denominator)
{
    int64_t a = numerator < 0 ? -numerator : numerator, b = denominator;
    while (b) {
        int64_t remainder = a % b;
        a = b;
        b = remainder;
    }
    numerator /= a;
    denominator /= a;
    char expected[64];
    if (denominator == 1)
        snprintf(expected, sizeof expected, "%" PRId64, numerator);
    else
        snprintf(expected, sizeof expected, "%" PRId64 "/%" PRId64, numerator, denominator);
    check_number(ctx, number, expected);
}

typedef struct {
    size_t from, to;
    int64_t natural, cost;
    bool infinity;
} OracleEdge;

typedef struct {
    int64_t natural, dyadic, minimum;
    size_t best_sink;
} OracleResult;

static void enumerate_paths(const OracleEdge *edges, size_t edge_count, const bool *sink, size_t vertex,
                            int64_t product, size_t length, int64_t cost, bool finite, OracleResult *result)
{
    if (sink[vertex]) {
        result->natural += product;
        result->dyadic += product * (INT64_C(1) << (5 - length));
        if (finite && (cost < result->minimum || (cost == result->minimum && vertex < result->best_sink))) {
            result->minimum = cost;
            result->best_sink = vertex;
        }
    }
    for (size_t i = 0; i < edge_count; ++i) {
        if (edges[i].from == vertex)
            enumerate_paths(edges, edge_count, sink, edges[i].to, product * edges[i].natural, length + 1,
                            cost + edges[i].cost, finite && !edges[i].infinity, result);
    }
}

static void check_shortest_witness(MeshContext *ctx, MeshValue *tuple, const OracleEdge *edges, size_t edge_count,
                                   const size_t *sources, size_t source_count, OracleResult result)
{
    MeshValue *distance = NULL, *vertices = NULL;
    assert(mesh_tuple_get(ctx, tuple, 0, &distance) == MESH_OK);
    check_fraction(ctx, distance, result.minimum, 1);
    assert(mesh_tuple_get(ctx, tuple, 1, &vertices) == MESH_OK);
    MeshBlob data = {0};
    assert(mesh_value_export(ctx, vertices, "array/row-major-u64", NULL, 0, &data) == MESH_OK);
    assert(data.size % sizeof(uint64_t) == 0);
    const size_t length = data.size / sizeof(uint64_t);
    const uint64_t *path = data.data;
    assert(length >= 1 && length <= 6 && path[length - 1] == result.best_sink);
    bool valid_source = false;
    for (size_t i = 0; i < source_count; ++i)
        valid_source |= path[0] == sources[i];
    assert(valid_source);
    int64_t cost = 0;
    for (size_t i = 1; i < length; ++i) {
        int64_t step = INT64_MAX;
        for (size_t j = 0; j < edge_count; ++j)
            if (edges[j].from == path[i - 1] && edges[j].to == path[i] && !edges[j].infinity && edges[j].cost < step)
                step = edges[j].cost;
        assert(step != INT64_MAX);
        cost += step;
    }
    assert(cost == result.minimum);
    mesh_blob_release(ctx, &data);
    mesh_value_release(vertices);
    mesh_value_release(distance);
}

static void semiring_path_oracles(void)
{
    const OracleEdge oracle[] = {
        {0, 1, 2, 1, false}, {0, 1, 3, 0, false}, {0, 2, 0, -1, true},
        {1, 3, 1, -2, false}, {1, 4, 2, 2, false}, {2, 3, 4, -2, false}, {2, 4, 2, 1, false},
        {3, 5, 3, 0, false}, {4, 5, 1, -1, false},
    };
    const size_t n_edges = sizeof oracle / sizeof oracle[0];
    const MeshDomain domains[] = {MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_MINPLUS};
    const MeshRequest total = {.operation_id = "graph.path_total"};
    const MeshRequest reach = {.operation_id = "graph.reachability"};
    const MeshRequest shortest = {.operation_id = "graph.shortest_path"};
    const char *total_pin = "S35.numeric_dag.path_total.v1";
    const uint32_t two = 2, one = 1;
    for (size_t i = 0; i < sizeof domains / sizeof domains[0]; ++i) {
        const MeshDomain domain = domains[i];
        MeshNumericDagEdge edges[sizeof oracle / sizeof oracle[0]];
        uint32_t magnitude[sizeof oracle / sizeof oracle[0]];
        for (size_t j = 0; j < n_edges; ++j) {
            const int64_t v = domain == MESH_DOMAIN_MINPLUS ? oracle[j].cost : oracle[j].natural;
            magnitude[j] = domain == MESH_DOMAIN_BOOL ? (uint32_t)(v != 0) : (uint32_t)(v < 0 ? -v : v);
            const MeshIntegerInput numerator = {v < 0 ? -1 : v > 0 ? 1 : 0, magnitude[j] ? 1 : 0,
                                               magnitude[j] ? &magnitude[j] : NULL};
            const MeshIntegerInput denominator = domain == MESH_DOMAIN_Q ? (MeshIntegerInput){1, 1, &two}
                                                                         : (MeshIntegerInput){0};
            edges[j] = (MeshNumericDagEdge){oracle[j].from, oracle[j].to,
                        {numerator, denominator, {0, 0}, domain == MESH_DOMAIN_MINPLUS && oracle[j].infinity}};
        }
        size_t start[] = {0, 2, 4}, end[] = {0, 3, 5};
        const bool sink[] = {true, false, false, true, false, true};
        OracleResult expected = {.minimum = INT64_MAX, .best_sink = SIZE_MAX};
        for (size_t j = 0; j < 3; ++j)
            enumerate_paths(oracle, n_edges, sink, start[j], 1, 0, 0, true, &expected);
        MeshNumericDagInput input = {domain, 6, n_edges, 3, 3, edges, start, end};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *value = dag_value(ctx, "graph.dag@1/numeric-input", &input, sizeof input);
        start[0] = 5;
        end[0] = 1;
        edges[0].to = 5;
        magnitude[0] = 0;
        MeshValue *sum = dag_call(ctx, total_pin, &total, value);
        const int64_t counts[] = {expected.natural > 0, expected.natural, expected.dyadic, expected.minimum};
        check_fraction(ctx, sum, counts[i], domain == MESH_DOMAIN_Q ? 32 : 1);
        dag_oracle_receipt(total_pin, value, sum, domain, domain, "enumerated-path-total", 1);
        mesh_value_release(sum);
        MeshValue *yes = dag_call(ctx, "S35.numeric_dag.reachability.v1", &reach, value);
        check_number(ctx, yes, "1");
        mesh_value_release(yes);
        if (domain == MESH_DOMAIN_MINPLUS) {
            MeshValue *witness = dag_call(ctx, "S35.numeric_dag.shortest_path.v1", &shortest, value);
            const size_t originals[] = {0, 2, 4};
            check_shortest_witness(ctx, witness, oracle, n_edges, originals, 3, expected);
            mesh_value_release(witness);
        } else {
            dag_reject(ctx, "S35.numeric_dag.shortest_path.v1", &shortest, value, value, MESH_NO_ROUTE);
        }
        mesh_value_release(value);

        const size_t first = 0, last = 2;
        const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}},
                              inf = {.positive_infinity = true};
        MeshNumericDagEdge chain[] = {{0, 1, zero}, {1, 2, unit}};
        input = (MeshNumericDagInput){domain, 3, 2, 1, 1, chain, &first, &last};
        value = dag_value(ctx, "graph.dag@1/numeric-input", &input, sizeof input);
        yes = dag_call(ctx, "S35.numeric_dag.reachability.v1", &reach, value);
        check_number(ctx, yes, domain == MESH_DOMAIN_MINPLUS ? "1" : "0");
        mesh_value_release(yes);
        mesh_value_release(value);
        if (domain == MESH_DOMAIN_MINPLUS) {
            chain[0].weight = inf;
            value = dag_value(ctx, "graph.dag@1/numeric-input", &input, sizeof input);
            yes = dag_call(ctx, "S35.numeric_dag.reachability.v1", &reach, value);
            check_number(ctx, yes, "0");
            mesh_value_release(yes);
            sum = dag_call(ctx, total_pin, &total, value);
            check_number(ctx, sum, "+inf");
            mesh_value_release(sum);
            dag_reject(ctx, "S35.numeric_dag.shortest_path.v1", &shortest, value, value, MESH_INVALID);
            mesh_value_release(value);
        }
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static const char *const numeric_reach = "S35.numeric_dag.reachability.v1";
static const MeshDomain numeric_dag_domains[] = {MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_MINPLUS};

static void check_reachability_oracle(void)
{
    enum { VERTICES = 8, MASKS = 16 };
    const size_t arcs[][2] = {{0, 1}, {0, 2}, {0, 2}, {0, 4}, {1, 3}, {1, 4},
                              {2, 3}, {2, 5}, {3, 4}, {3, 6}, {4, 5}, {5, 6}};
    const struct {
        size_t sources[2], sinks[2], source_count, sink_count;
    } queries[] = {
        {{0}, {6}, 1, 1}, {{0, 2}, {4, 6}, 2, 2}, {{1, 2}, {1, 7}, 2, 2},
        {{0, 3}, {7}, 2, 1}, {{5}, {1, 2}, 1, 2},
    };
    const uint32_t one = 1, three = 3, wide[] = {1, 0, 1};
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput large = {.numerator = {1, 3, wide}};
    const MeshNumberInput fraction = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshNumberInput negative = {.numerator = {-1, 1, &one}}, zero = {0}, infinity = {.positive_infinity = true};
    const MeshNumberInput enabled[] = {unit, large, fraction, zero};
    const MeshRequest reach = {.operation_id = "graph.reachability"};
    const size_t query_count = sizeof queries / sizeof *queries;
    size_t passed = 0, reachable = 0;
    for (size_t d = 0; d < sizeof numeric_dag_domains / sizeof *numeric_dag_domains; ++d) {
        const MeshDomain domain = numeric_dag_domains[d];
        for (unsigned mask = 0; mask < MASKS; ++mask) {
            bool closure[VERTICES][VERTICES] = {{false}};
            for (size_t i = 0; i < VERTICES; ++i)
                closure[i][i] = true;
            MeshNumericDagEdge edges[sizeof arcs / sizeof *arcs];
            for (size_t e = 0; e < sizeof arcs / sizeof *arcs; ++e) {
                const size_t from = arcs[e][0], to = arcs[e][1];
                const bool active = (mask & (1u << (e % 4))) != 0;
                closure[from][to] |= active;
                MeshNumberInput weight = active ? enabled[d] : domain == MESH_DOMAIN_MINPLUS ? infinity : zero;
                if (active && domain == MESH_DOMAIN_MINPLUS && e % 2)
                    weight = negative;
                edges[e] = (MeshNumericDagEdge){from, to, weight};
            }
            for (size_t via = 0; via < VERTICES; ++via)
                for (size_t from = 0; from < VERTICES; ++from)
                    for (size_t to = 0; to < VERTICES; ++to)
                        closure[from][to] |= closure[from][via] && closure[via][to];
            MeshContext *ctx = NULL;
            assert(mesh_context_create(NULL, &ctx) == MESH_OK);
            for (size_t i = 0; i < query_count; ++i) {
                const MeshNumericDagInput input = {domain, VERTICES, sizeof edges / sizeof *edges,
                                                   queries[i].source_count, queries[i].sink_count, edges,
                                                   queries[i].sources, queries[i].sinks};
                bool expected = false;
                for (size_t src = 0; src < input.source_count; ++src)
                    for (size_t sink = 0; sink < input.sink_count; ++sink)
                        expected |= closure[input.sources[src]][input.sinks[sink]];
                MeshValue *graph = dag_value(ctx, "graph.dag@1/numeric-input", &input, sizeof input);
                for (size_t mode = 0; mode < 2; ++mode) {
                    MeshValue *result = dag_call(ctx, mode ? NULL : numeric_reach, &reach, graph);
                    MeshValueInfo info;
                    int64_t answer = -1;
                    assert(mesh_value_describe(result, &info) == MESH_OK && info.domain == MESH_DOMAIN_BOOL &&
                           info.guarantee == MESH_PRECISION_EXACT && !strcmp(info.format_id, "scalar.bool@1"));
                    assert(mesh_value_get_i64(ctx, result, &answer) == MESH_OK && answer == expected);
                    if (!mode && mask + 1 == MASKS && i + 1 == query_count)
                        dag_oracle_receipt(numeric_reach, graph, result, domain, MESH_DOMAIN_BOOL,
                                           "dense-transitive-closure", MASKS * query_count);
                    mesh_value_release(result);
                    ++passed;
                    reachable += expected;
                }
                mesh_value_release(graph);
            }
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
    printf("S35 Boolean reachability matched %zu independent pinned/routed results (%zu reachable).\n", passed, reachable);
}

static void check_reachability_guards(void)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput invalid[] = {
        {.numerator = {1, 1, &two}}, {.numerator = {-1, 1, &one}},
        {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}}, {.denominator = {-1, 1, &two}},
    };
    const MeshRequest reach = {.operation_id = "graph.reachability"};
    const MeshAttr extra = {.key = "sink", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest malformed = {"graph.reachability", &extra, 1};
    const size_t first = 0, last = 1, repeated[] = {1, 1};
    const char *selector = "graph.dag@1/numeric-input";
    for (size_t d = 0; d < sizeof numeric_dag_domains / sizeof *numeric_dag_domains; ++d) {
        MeshNumericDagEdge edge = {0, 1, unit};
        MeshNumericDagInput input = {numeric_dag_domains[d], 2, 1, 1, 1, &edge, &first, &last};
        MeshContext *ctx = NULL, *other = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &other) == MESH_OK);
        MeshValue *graph = dag_value(ctx, selector, &input, sizeof input);
        MeshValue *foreign = dag_value(other, selector, &input, sizeof input);
        edge.weight = invalid[d];
        bad_dag_input(ctx, selector, &input, sizeof input, graph, MESH_INVALID);
        edge.weight = unit;
        input.sink_count = 2;
        input.sinks = repeated;
        bad_dag_input(ctx, selector, &input, sizeof input, graph, MESH_INVALID);
        for (size_t mode = 0; mode < 2; ++mode) {
            const char *pin = mode ? NULL : numeric_reach;
            dag_reject(ctx, pin, &reach, foreign, graph, MESH_INVALID);
            dag_reject(ctx, pin, &malformed, graph, graph, MESH_INVALID);
        }
        mesh_value_release(graph);
        mesh_value_release(foreign);
        assert(mesh_context_destroy(ctx) == MESH_OK && mesh_context_destroy(other) == MESH_OK);
        input.sink_count = 1;
        input.sinks = &last;
        for (size_t cap = 1; cap <= 2; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.max_terms = cap;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            if (cap == 1) {
                bad_dag_input(ctx, selector, &input, sizeof input, NULL, MESH_BUDGET);
            } else {
                graph = dag_value(ctx, selector, &input, sizeof input);
                MeshValue *value = dag_call(ctx, numeric_reach, &reach, graph);
                check_number(ctx, value, "1");
                mesh_value_release(value);
                mesh_value_release(graph);
            }
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void check_fractional_shortest_paths(void)
{
    /* Costs in halves. Equal-cost predecessor and sink choices are forced by
     * the order of the vertices, even when a parallel edge is repeated. */
    const OracleEdge oracle[] = {
        {0, 2, 1, 1, false}, {0, 2, 1, 1, false}, {0, 3, 1, 1, false}, {0, 4, 0, 0, true},
        {1, 2, 1, 1, false}, {2, 4, 1, -2, false}, {2, 5, 1, -2, false},
        {3, 4, 1, -2, false}, {3, 5, 1, -2, false}, {5, 6, 0, 0, true},
    };
    const struct {
        size_t sources[2], sinks[2], sink_count;
        uint64_t path[3];
        size_t path_length;
        int64_t cost;
    } cases[] = {
        {{0, 1}, {4, 5}, 2, {0, 2, 4}, 3, -1},
        {{0, 1}, {1}, 1, {1}, 1, 0},
        {{0, 2}, {2, 5}, 2, {2, 5}, 2, -2},
    };
    const size_t edge_count = sizeof oracle / sizeof *oracle;
    MeshNumericDagEdge edges[sizeof oracle / sizeof *oracle];
    uint32_t magnitude[sizeof oracle / sizeof *oracle];
    const uint32_t two = 2;
    for (size_t i = 0; i < edge_count; ++i) {
        const int64_t cost = oracle[i].cost;
        magnitude[i] = (uint32_t)(cost < 0 ? -cost : cost);
        const MeshNumberInput weight = {.numerator = {cost < 0 ? -1 : cost > 0, cost != 0, cost ? &magnitude[i] : NULL},
                                        .denominator = {1, 1, &two}, .positive_infinity = oracle[i].infinity};
        edges[i] = (MeshNumericDagEdge){oracle[i].from, oracle[i].to, weight};
    }
    const MeshRequest shortest = {.operation_id = "graph.shortest_path"};
    const char *pin = "S35.numeric_dag.shortest_path.v1";
    const char *selector = "graph.dag@1/numeric-input";
    const size_t case_count = sizeof cases / sizeof *cases;
    size_t max_work = 0;
    for (size_t i = 0; i < case_count; ++i) {
        const MeshNumericDagInput input = {MESH_DOMAIN_MINPLUS, 7, edge_count, 2, cases[i].sink_count,
                                           edges, cases[i].sources, cases[i].sinks};
        bool sinks[7] = {0};
        for (size_t j = 0; j < input.sink_count; ++j)
            sinks[input.sinks[j]] = true;
        OracleResult expected = {.minimum = INT64_MAX, .best_sink = SIZE_MAX};
        for (size_t j = 0; j < input.source_count; ++j)
            enumerate_paths(oracle, edge_count, sinks, input.sources[j], 1, 0, 0, true, &expected);
        assert(expected.minimum == cases[i].cost && expected.best_sink == cases[i].path[cases[i].path_length - 1]);
        MeshContext *ctx = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        MeshValue *graph = dag_value(ctx, selector, &input, sizeof input);
        for (size_t mode = 0; mode < 2; ++mode) {
            const size_t before_work = mesh_context_usage(ctx).charged_work;
            MeshValue *result = dag_call(ctx, mode ? NULL : pin, &shortest, graph);
            const size_t work = mesh_context_usage(ctx).charged_work - before_work;
            if (work > max_work)
                max_work = work;
            MeshValue *cost = NULL, *path = NULL;
            assert(mesh_tuple_get(ctx, result, 0, &cost) == MESH_OK && mesh_tuple_get(ctx, result, 1, &path) == MESH_OK);
            check_fraction(ctx, cost, expected.minimum, two);
            MeshBlob bytes = {0};
            assert(mesh_value_export(ctx, path, "array/row-major-u64", NULL, 0, &bytes) == MESH_OK);
            assert(bytes.size == cases[i].path_length * sizeof(uint64_t) && !memcmp(bytes.data, cases[i].path, bytes.size));
            if (!mode && i + 1 == case_count)
                dag_oracle_receipt(pin, graph, result, MESH_DOMAIN_MINPLUS, MESH_DOMAIN_Z,
                                   "fractional-min-plus-witness", 2 * case_count);
            mesh_blob_release(ctx, &bytes);
            mesh_value_release(path);
            mesh_value_release(cost);
            mesh_value_release(result);
        }
        mesh_value_release(graph);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    const MeshNumericDagInput input = {MESH_DOMAIN_MINPLUS, 7, edge_count, 2, cases[0].sink_count,
                                       edges, cases[0].sources, cases[0].sinks};
    const size_t path_bytes = sizeof cases[0].path;
    for (size_t mode = 0; mode < 2; ++mode) {
        for (size_t cap = path_bytes - 1; cap <= path_bytes; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.output_bytes = cap;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *graph = dag_value(ctx, selector, &input, sizeof input);
            MeshValue *result = dag_call(ctx, mode ? NULL : pin, &shortest, graph), *path = NULL;
            assert(mesh_tuple_get(ctx, result, 1, &path) == MESH_OK);
            const MeshAccounting before = mesh_context_usage(ctx);
            MeshBlob bytes = {0};
            const MeshApiStatus status = mesh_value_export(ctx, path, "array/row-major-u64", NULL, 0, &bytes);
            if (cap < path_bytes) {
                assert(status == MESH_BUDGET && !bytes.data && !bytes.size && !bytes._owned);
                const MeshAccounting after = mesh_context_usage(ctx);
                assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            } else {
                assert(status == MESH_OK && bytes.size == path_bytes && !memcmp(bytes.data, cases[0].path, path_bytes));
                assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes + path_bytes);
                mesh_blob_release(ctx, &bytes);
            }
            mesh_value_release(path);
            mesh_value_release(result);
            mesh_value_release(graph);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
    printf("S35 fractional shortest path used at most %zu work units per pinned/routed call at the default cap.\n", max_work);
}

static void check_weighted_path_oracles(void)
{
    enum { LAYER = 2, EDGES = 2 * LAYER * LAYER, MASKS = 8, SCALE = 60 };
    const size_t sources[] = {0, 1}, sinks[] = {4, 5};
    const uint32_t denominators[] = {3, 4, 5};
    const MeshRequest total = {.operation_id = "graph.path_total"};
    const char *pin = "S35.numeric_dag.path_total.v1";
    const MeshDomain domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_MINPLUS};
    for (size_t d = 0; d < sizeof domains / sizeof *domains; ++d) {
        const bool minimum = domains[d] == MESH_DOMAIN_MINPLUS;
        for (unsigned mask = 0; mask < MASKS; ++mask) {
            uint32_t magnitudes[EDGES];
            bool present[EDGES];
            int64_t scaled[EDGES];
            MeshNumericDagEdge edges[EDGES];
            for (size_t i = 0; i < EDGES; ++i) {
                const size_t layer = i / (LAYER * LAYER);
                const size_t cell = i % (LAYER * LAYER);
                const uint32_t *denominator = &denominators[i % (sizeof denominators / sizeof *denominators)];
                present[i] = (mask & (1u << (i % 3))) != 0;
                const int64_t numerator = !present[i] ? 0 : minimum ? (int64_t)((mask + i) % 7) - 3 :
                                                                           (int64_t)((2 * mask + 3 * i) % 5) + 1;
                magnitudes[i] = (uint32_t)(numerator < 0 ? -numerator : numerator);
                scaled[i] = numerator * (SCALE / *denominator);
                const MeshNumberInput weight = {
                    .numerator = {numerator < 0 ? -1 : numerator > 0, numerator != 0, numerator ? &magnitudes[i] : NULL},
                    .denominator = {1, 1, denominator},
                    .positive_infinity = minimum && !present[i],
                };
                edges[i] = (MeshNumericDagEdge){layer * LAYER + cell / LAYER, (layer + 1) * LAYER + cell % LAYER, weight};
            }
            /* The oracle is the full dense product of the two small layers.
             * Every path has two edges, and 60 clears every input denominator. */
            int64_t rational_total = 0, shortest = INT64_MAX;
            for (size_t source = 0; source < LAYER; ++source)
                for (size_t middle = 0; middle < LAYER; ++middle)
                    for (size_t sink = 0; sink < LAYER; ++sink) {
                        const size_t first = source * LAYER + middle;
                        const size_t second = LAYER * LAYER + middle * LAYER + sink;
                        rational_total += scaled[first] * scaled[second];
                        const int64_t cost = scaled[first] + scaled[second];
                        if (present[first] && present[second] && cost < shortest)
                            shortest = cost;
                    }
            MeshConfig config = mesh_config_default();
            if (!minimum)
                config.budget.work_units = SIZE_MAX;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            const MeshNumericDagInput input = {domains[d], 3 * LAYER, EDGES, LAYER, LAYER, edges, sources, sinks};
            MeshValue *graph = dag_value(ctx, "graph.dag@1/numeric-input", &input, sizeof input);
            for (size_t mode = 0; mode < 2; ++mode) {
                MeshValue *value = dag_call(ctx, mode ? NULL : pin, &total, graph);
                if (minimum && shortest == INT64_MAX)
                    check_number(ctx, value, "+inf");
                else
                    check_fraction(ctx, value, minimum ? shortest : rational_total, minimum ? SCALE : SCALE * SCALE);
                if (!mode && mask + 1 == MASKS)
                    dag_oracle_receipt(pin, graph, value, domains[d], domains[d], "dense-layer-product", MASKS);
                mesh_value_release(value);
            }
            mesh_value_release(graph);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
    printf("S35 weighted path totals matched %zu pinned/routed dense layer products.\n",
           2 * (sizeof domains / sizeof *domains) * MASKS);
}

static const uint32_t dag_one = 1, dag_denominator_a[] = {1, 1}, dag_denominator_b[] = {3, 1};
static const size_t dag_source = 0, dag_sink = 2;
static const MeshNumericDagEdge dag_wide_edges[] = {
    {0, 1, {.numerator = {1, 1, &dag_one}, .denominator = {1, 2, dag_denominator_a}}},
    {1, 2, {.numerator = {1, 1, &dag_one}, .denominator = {1, 2, dag_denominator_b}}},
};
static const MeshNumericDagInput dag_wide_costs = {MESH_DOMAIN_MINPLUS, 3, 2, 1, 1, dag_wide_edges, &dag_source, &dag_sink};

static void check_minplus_wide_denominators(void)
{
    const uint32_t denominator[] = {0, 0, 1}, negative[] = {1, 0, 1};
    const MeshNumericDagEdge cancellation[] = {
        {0, 1, {.numerator = {-1, 3, negative}, .denominator = {1, 3, denominator}}},
        {1, 2, {.numerator = {1, 1, &dag_one}, .denominator = {1, 3, denominator}}},
    };
    const MeshNumericDagInput multi_limb = {MESH_DOMAIN_MINPLUS, 3, 2, 1, 1, cancellation, &dag_source, &dag_sink};
    /* The first LCM exceeds u64, since (2^32+1) and (2^32+3) are coprime.
     * Their reciprocal sum has the displayed 65-bit denominator. The
     * second graph cancels exactly to -1 after two multi-limb atoms. */
    const MeshNumericDagInput *inputs[] = {&dag_wide_costs, &multi_limb};
    const char *expected[] = {"8589934596/18446744090889420803", "-1"};
    const char *selector = "graph.dag@1/numeric-input";
    const MeshRequest shortest = {.operation_id = "graph.shortest_path"};
    for (size_t i = 0; i < sizeof inputs / sizeof *inputs; ++i) {
        for (size_t mode = 0; mode < 2; ++mode) {
            const char *pin = mode ? NULL : "S35.numeric_dag.shortest_path.v1";
            for (size_t bits = 64; bits <= 65; ++bits) {
                MeshConfig config = mesh_config_default();
                config.budget.max_coefficient_bits = bits;
                MeshContext *ctx = NULL;
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                if (i && bits == 64) {
                    bad_dag_input(ctx, selector, inputs[i], sizeof *inputs[i], NULL, MESH_BUDGET);
                } else {
                    MeshValue *graph = dag_value(ctx, selector, inputs[i], sizeof *inputs[i]);
                    if (bits == 64) {
                        const size_t work = mesh_context_usage(ctx).charged_work;
                        dag_reject(ctx, pin, &shortest, graph, graph, MESH_BUDGET);
                        assert(mesh_context_usage(ctx).charged_work > work);
                    } else {
                        MeshValue *result = dag_call(ctx, pin, &shortest, graph), *cost = NULL;
                        assert(mesh_tuple_get(ctx, result, 0, &cost) == MESH_OK);
                        check_number(ctx, cost, expected[i]);
                        mesh_value_release(cost);
                        mesh_value_release(result);
                    }
                    mesh_value_release(graph);
                }
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
        }
    }
}

static void check_minplus_plan_width(void)
{
    const uint32_t one = 1, three = 3, five = 5;
    const MeshNumberInput fifth = {.numerator = {1, 1, &one}, .denominator = {1, 1, &five}};
    const MeshNumberInput third = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}};
    MeshNumericDagEdge edges[] = {{0, 1, fifth}, {1, 2, fifth}};
    const MeshNumericDagInput input = {MESH_DOMAIN_MINPLUS, 3, 2, 1, 1, edges, &dag_source, &dag_sink};
    const char *selector = "graph.dag@1/numeric-input";
    const MeshRequest shortest = {.operation_id = "graph.shortest_path"};
    MeshContext *ctx = NULL, *other = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &other) == MESH_OK);
    MeshValue *original = dag_value(ctx, selector, &input, sizeof input);
    MeshValue *foreign = dag_value(other, selector, &input, sizeof input);
    edges[0].weight = third;
    MeshValue *wider = dag_value(ctx, selector, &input, sizeof input);
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, root;
    const MeshValue *args[] = {original};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK && mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, &shortest, &slot, 1, &root) == MESH_OK && mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
    MeshValue *result = original;
    const MeshAccounting before = mesh_context_usage(ctx);
    args[0] = wider;
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_STALE_PLAN && result == original);
    args[0] = foreign;
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_STALE_PLAN && result == original);
    dag_reject(ctx, "S35.numeric_dag.shortest_path.v1", &shortest, foreign, original, MESH_INVALID);
    dag_reject(ctx, NULL, &shortest, foreign, original, MESH_INVALID);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    args[0] = original;
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
    MeshValue *cost = NULL;
    assert(mesh_tuple_get(ctx, result, 0, &cost) == MESH_OK);
    check_fraction(ctx, cost, 2, 5);
    mesh_value_release(cost);
    mesh_value_release(result);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(wider);
    mesh_value_release(foreign);
    mesh_value_release(original);
    assert(mesh_context_destroy(ctx) == MESH_OK && mesh_context_destroy(other) == MESH_OK);
}

static void legacy_and_distinct_words(void)
{
    const MeshRequest total = {.operation_id = "graph.path_total"};
    const MeshRequest reach = {.operation_id = "graph.reachability"};
    const MeshRequest shortest = {.operation_id = "graph.shortest_path"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshDagEdge edges[] = {{0, 1, 2}, {0, 1, 3}, {0, 2, 1}, {1, 3, 5}, {2, 3, 7}};
    MeshDagInput spec = {4, 5, 0, 3, edges};
    const OracleEdge original[] = {{0, 1, 2, 2, false}, {0, 1, 3, 3, false}, {0, 2, 1, 1, false},
                                   {1, 3, 5, 5, false}, {2, 3, 7, 7, false}};
    const size_t start = 0;
    const bool sink[] = {false, false, false, true};
    OracleResult expected = {.minimum = INT64_MAX, .best_sink = SIZE_MAX};
    enumerate_paths(original, sizeof original / sizeof *original, sink, start, 1, 0, 0, true, &expected);
    MeshValue *dag = dag_value(ctx, "graph.dag@1", &spec, sizeof spec);
    edges[0].weight = 100;
    const char *legacy_total = "S35.dag.path_total.v1";
    const char *legacy_reach = "S35.dag.reachability.v1";
    const char *legacy_shortest = "S35.dag.shortest_path.v1";
    MeshValue *count = dag_call(ctx, legacy_total, &total, dag);
    check_fraction(ctx, count, expected.natural, 1);
    dag_oracle_receipt(legacy_total, dag, count, MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, "legacy-enumerated-path-total", 1);
    mesh_value_release(count);
    MeshValue *reaches = dag_call(ctx, legacy_reach, &reach, dag);
    check_number(ctx, reaches, expected.best_sink != SIZE_MAX ? "1" : "0");
    dag_oracle_receipt(legacy_reach, dag, reaches, MESH_DOMAIN_BOOL, MESH_DOMAIN_BOOL, "legacy-enumerated-reachability", 1);
    mesh_value_release(reaches);
    MeshValue *route = dag_call(ctx, legacy_shortest, &shortest, dag);
    check_shortest_witness(ctx, route, original, sizeof original / sizeof *original, &start, 1, expected);
    dag_oracle_receipt(legacy_shortest, dag, route, MESH_DOMAIN_BOOL, MESH_DOMAIN_Z, "legacy-enumerated-witness", 2);
    mesh_value_release(route);
    mesh_value_release(dag);

    MeshDagEdge dangerous[] = {{0, 1, INT64_MAX}, {1, 2, 2}};
    spec = (MeshDagInput){3, 2, 0, 2, dangerous};
    dag = dag_value(ctx, "graph.dag@1", &spec, sizeof spec);
    dag_reject(ctx, "S35.dag.path_total.v1", &total, dag, dag, MESH_RANGE);
    mesh_value_release(dag);
    dangerous[1].weight = 1;
    dag = dag_value(ctx, "graph.dag@1", &spec, sizeof spec);
    dag_reject(ctx, "S35.dag.shortest_path.v1", &shortest, dag, dag, MESH_RANGE);
    mesh_value_release(dag);
    dangerous[0].weight = -1;
    dag = dag_value(ctx, "graph.dag@1", &spec, sizeof spec);
    dag_reject(ctx, "S35.dag.path_total.v1", &total, dag, dag, MESH_INVALID);
    count = dag_call(ctx, "S35.dag.shortest_path.v1", &shortest, dag);
    mesh_value_release(count);
    mesh_value_release(dag);

    MeshDagEdge repeated[61];
    for (size_t i = 0; i < 61; ++i)
        repeated[i] = (MeshDagEdge){0, 1, 1};
    for (size_t edges_count = 60; edges_count <= 61; ++edges_count) {
        spec = (MeshDagInput){2, edges_count, 0, 1, repeated};
        dag = dag_value(ctx, "graph.dag@1", &spec, sizeof spec);
        if (edges_count == 61)
            dag_reject(ctx, "S35.dag.path_total.v1", &total, dag, dag, MESH_BUDGET);
        else {
            count = dag_call(ctx, "S35.dag.path_total.v1", &total, dag);
            check_number(ctx, count, "60");
            mesh_value_release(count);
        }
        mesh_value_release(dag);
    }
    assert(mesh_context_destroy(ctx) == MESH_OK);

    /* Every path emits the same unary word; two parallel edges at each layer
     * give 2^64 different paths even though there is a single word. */
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const size_t finish = 64;
    MeshNumericDagEdge parallel[128];
    for (size_t i = 0; i < 128; ++i)
        parallel[i] = (MeshNumericDagEdge){i / 2, i / 2 + 1, unit};
    const MeshNumericDagInput input = {MESH_DOMAIN_NAT, 65, 128, 1, 1, parallel, &start, &finish};
    dag = dag_value(ctx, "graph.dag@1/numeric-input", &input, sizeof input);
    count = dag_call(ctx, "S35.numeric_dag.path_total.v1", &total, dag);
    check_number(ctx, count, "18446744073709551616");
    int64_t native = -7;
    assert(mesh_value_get_i64(ctx, count, &native) == MESH_RANGE && native == -7);
    dag_oracle_receipt("S35.numeric_dag.path_total.v1", dag, count, MESH_DOMAIN_NAT, MESH_DOMAIN_NAT,
                       "parallel-branch-product", 1);
    mesh_value_release(count);
    mesh_value_release(dag);
    const size_t transition = 0;
    const uint8_t accepted = 1;
    const MeshDeterministicAutomatonInput unary = {1, 1, 0, &transition, &accepted};
    MeshValue *automaton = dag_value(ctx, "automata.weighted@1", &unary, sizeof unary);
    const MeshAttr length = {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = finish};
    const MeshRequest words = {"automata.total_length", &length, 1};
    count = dag_call(ctx, "S31.dfa.total_length.v1", &words, automaton);
    check_number(ctx, count, "1");
    mesh_value_release(count);
    mesh_value_release(automaton);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void dag_shape_and_caps(void)
{
    const size_t start[] = {0, 1}, sink[] = {1, 2}, repeated[] = {0, 0}, descending[] = {1, 0},
                 outside[] = {0, 3};
    const uint32_t one = 1, three = 3;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, triple = {.numerator = {1, 1, &three}},
                          negative = {.numerator = {-1, 1, &one}};
    const MeshNumericDagEdge good[] = {{0, 1, unit}, {1, 2, unit}},
                             backwards[] = {{0, 1, unit}, {2, 1, unit}},
                             unsorted[] = {{1, 2, unit}, {0, 1, unit}},
                             bad_weight[] = {{0, 1, unit}, {1, 2, negative}};
    const MeshNumericDagInput base = {MESH_DOMAIN_Q, 3, 2, 2, 2, good, start, sink};
    const MeshNumericDagInput malformed[] = {
        {MESH_DOMAIN_Q, 3, 2, 2, 2, backwards, start, sink},
        {MESH_DOMAIN_Q, 3, 2, 2, 2, unsorted, start, sink},
        {MESH_DOMAIN_Q, 3, 2, 2, 2, bad_weight, start, sink},
        {MESH_DOMAIN_Q, 3, 2, 2, 2, good, repeated, sink},
        {MESH_DOMAIN_Q, 3, 2, 2, 2, good, start, descending},
        {MESH_DOMAIN_Q, 3, 2, 2, 2, good, outside, sink},
        {MESH_DOMAIN_Q, 3, 2, 2, 2, NULL, start, sink},
        {MESH_DOMAIN_Q, 3, 2, 0, 2, good, NULL, sink},
    };
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *value = dag_value(ctx, "graph.dag@1/numeric-input", &base, sizeof base);
    for (size_t i = 0; i < sizeof malformed / sizeof malformed[0]; ++i)
        bad_dag_input(ctx, "graph.dag@1/numeric-input", malformed + i, sizeof base, value, MESH_INVALID);
    MeshNumericDagInput too_wide = base;
    too_wide.edge_count = SIZE_MAX;
    bad_dag_input(ctx, "graph.dag@1/numeric-input", &too_wide, sizeof too_wide, value, MESH_RANGE);
    too_wide = base;
    too_wide.domain = MESH_DOMAIN_INTERVAL;
    bad_dag_input(ctx, "graph.dag@1/numeric-input", &too_wide, sizeof too_wide, value, MESH_UNSUPPORTED);
    const MeshDagEdge plain_bad[] = {{0, 1, 1}, {1, 0, 1}};
    const MeshDagInput plain = {2, 2, 0, 1, plain_bad};
    bad_dag_input(ctx, "graph.dag@1", &plain, sizeof plain, value, MESH_INVALID);
    const MeshRequest reach = {.operation_id = "graph.reachability"};
    const MeshRequest total = {.operation_id = "graph.path_total"};
    const MeshAttr extra = {.key = "source", .kind = MESH_ATTR_U64};
    const MeshRequest unexpected = {"graph.reachability", &extra, 1};
    dag_reject(ctx, "S35.numeric_dag.reachability.v1", &unexpected, value, value, MESH_INVALID);
    MeshContext *other = NULL;
    assert(mesh_context_create(NULL, &other) == MESH_OK);
    MeshValue *foreign = dag_value(other, "graph.dag@1/numeric-input", &base, sizeof base);
    dag_reject(ctx, "S35.numeric_dag.reachability.v1", &reach, foreign, value, MESH_INVALID);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(other) == MESH_OK);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    const MeshNumericDagEdge edge = {0, 1, triple};
    const MeshNumericDagInput small = {MESH_DOMAIN_NAT, 2, 1, 1, 1, &edge, start, sink};
    for (size_t cap = 2; cap <= 3; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = cap;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        value = dag_value(ctx, "graph.dag@1/numeric-input", &small, sizeof small);
        if (cap == 2) {
            dag_reject(ctx, "S35.numeric_dag.path_total.v1", &total, value, value, MESH_BUDGET);
        } else {
            MeshValue *out = dag_call(ctx, "S35.numeric_dag.path_total.v1", &total, value);
            check_number(ctx, out, "3");
            mesh_value_release(out);
        }
        mesh_value_release(value);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    for (size_t cap = 23; cap <= 24; ++cap) {
        const MeshDagEdge chain[] = {{0, 1, -3}, {1, 2, 2}};
        const MeshDagInput graph = {3, 2, 0, 2, chain};
        const MeshRequest shortest = {.operation_id = "graph.shortest_path"};
        MeshConfig config = mesh_config_default();
        config.budget.output_bytes = cap;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        value = dag_value(ctx, "graph.dag@1", &graph, sizeof graph);
        MeshValue *tuple = dag_call(ctx, "S35.dag.shortest_path.v1", &shortest, value), *path = NULL;
        assert(mesh_tuple_get(ctx, tuple, 1, &path) == MESH_OK);
        MeshBlob blob = {0};
        const size_t before = mesh_context_usage(ctx).emitted_bytes;
        const MeshApiStatus status = mesh_value_export(ctx, path, "array/row-major-u64", NULL, 0, &blob);
        if (cap == 23)
            assert(status == MESH_BUDGET && !blob.data && !blob.size && mesh_context_usage(ctx).emitted_bytes == before);
        else {
            const uint64_t expected[] = {0, 1, 2};
            assert(status == MESH_OK && blob.size == sizeof expected && !memcmp(expected, blob.data, blob.size));
            mesh_blob_release(ctx, &blob);
        }
        mesh_value_release(path);
        mesh_value_release(tuple);
        mesh_value_release(value);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void natural_chain_storage_bound(void)
{
    enum { VERTICES = 4096, BRANCH = VERTICES / 2 };
    MeshNumericDagEdge *edges = malloc(VERTICES * sizeof *edges);
    assert(edges);
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    size_t count = 0;
    for (size_t vertex = 0; vertex + 1 < VERTICES; ++vertex) {
        edges[count++] = (MeshNumericDagEdge){vertex, vertex + 1, unit};
        if (vertex == BRANCH)
            edges[count++] = (MeshNumericDagEdge){vertex, vertex + 1, unit};
    }
    assert(count == VERTICES);
    const size_t start = 0, sink = VERTICES - 1;
    const MeshNumericDagInput model = {MESH_DOMAIN_NAT, VERTICES, count, 1, 1, edges, &start, &sink};
    const MeshRequest total = {.operation_id = "graph.path_total"};
    for (size_t width = 1; width <= 2; ++width) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = width;
        config.budget.live_bytes = 2 * 1024 * 1024;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *dag = dag_value(ctx, "graph.dag@1/numeric-input", &model, sizeof model);
        if (width == 1) {
            dag_reject(ctx, "S35.numeric_dag.path_total.v1", &total, dag, dag, MESH_BUDGET);
        } else {
            MeshGraph *graph = NULL;
            MeshPlan *plan = NULL;
            MeshNodeId input, output;
            const MeshValue *args[] = {dag};
            MeshValue *out = NULL;
            assert(mesh_graph_create(ctx, &graph) == MESH_OK);
            assert(mesh_graph_input(graph, 0, &input) == MESH_OK);
            assert(mesh_graph_add(graph, &total, &input, 1, &output) == MESH_OK);
            assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
            assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
            assert(mesh_plan_run(ctx, plan, args, 1, &out, 1) == MESH_OK);
            check_number(ctx, out, "2");
            assert(mesh_context_usage(ctx).peak_bytes < config.budget.live_bytes);
            mesh_value_release(out);
            mesh_plan_release(plan);
            mesh_graph_release(graph);
        }
        mesh_value_release(dag);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    free(edges);
}

typedef struct { size_t calls, failure, occupied; } DagFault;

static void *dag_alloc(void *state, size_t bytes)
{
    DagFault *fault = state;
    if (++fault->calls == fault->failure)
        return NULL;
    void *memory = malloc(bytes);
    assert(memory != NULL);
    ++fault->occupied;
    return memory;
}

static void *dag_realloc(void *state, void *memory, size_t bytes)
{
    if (!memory)
        return dag_alloc(state, bytes);
    DagFault *fault = state;
    if (++fault->calls == fault->failure)
        return NULL;
    void *result = realloc(memory, bytes);
    assert(result != NULL);
    return result;
}

static void dag_free(void *state, void *memory)
{
    DagFault *fault = state;
    assert(memory != NULL && fault->occupied > 0);
    --fault->occupied;
    free(memory);
}

static void same_dag_blob(const MeshBlob *value, const MeshBlob *original)
{
    assert(value->data == original->data && value->size == original->size && value->_owned == original->_owned);
}

static size_t rational_dag_export_trial(bool enough_output, size_t fault)
{
    const uint32_t two = 2, numerator_a[] = {1, 4}, numerator_b[] = {1, 8};
    const uint32_t power34[] = {0, 4}, power35[] = {0, 8};
    const MeshNumberInput a = {.numerator = {1, 2, numerator_a}, .denominator = {1, 2, power34}};
    const MeshNumberInput b = {.numerator = {1, 2, numerator_b}, .denominator = {1, 2, power35}};
    const MeshNumberInput double_weight = {.numerator = {1, 1, &two}};
    const MeshNumericDagEdge edges[] = {{0, 1, a}, {0, 2, double_weight}, {1, 2, b}};
    const size_t source = 0, sink = 2;
    const MeshNumericDagInput input = {MESH_DOMAIN_Q, 3, 3, 1, 1, edges, &source, &sink};
    const MeshRequest request = {.operation_id = "graph.path_total"};
    /* The only two paths have products a*b and 2. Their sum has
     * odd numerator 3*2^69 + 2^35 + 2^34 + 1 over denominator 2^69. */
    const char expected[] = "1770887431127656562689/590295810358705651712";
    const size_t bytes = sizeof expected - 1;
    const int64_t sentinel = -109;
    DagFault allocator = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 2000000000u;
    config.budget.output_bytes = sizeof sentinel + bytes - !enough_output;
    config.allocator = (MeshAllocator){&allocator, dag_alloc, dag_realloc, dag_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *graph = dag_value(ctx, "graph.dag@1/numeric-input", &input, sizeof input);
    MeshValue *total = dag_call(ctx, "S35.numeric_dag.path_total.v1", &request, graph);
    mesh_value_release(graph);
    MeshValue *prefix = dag_value(ctx, "scalar.i64@1", &sentinel, sizeof sentinel);
    MeshBlob original = {0};
    assert(mesh_value_export(ctx, prefix, "array/row-major-i64", NULL, 0, &original) == MESH_OK);
    mesh_value_release(prefix);

    MeshValueInfo info;
    assert(mesh_value_describe(total, &info) == MESH_OK && info.domain == MESH_DOMAIN_Q &&
           info.guarantee == MESH_PRECISION_EXACT && info.coefficient_bits_upper >= 71);
    MeshBlob result = original;
    if (enough_output && !fault) {
        MeshContext *foreign = NULL;
        assert(mesh_context_create(NULL, &foreign) == MESH_OK);
        assert(mesh_value_export(foreign, total, "text/canonical", NULL, 0, &result) == MESH_INVALID);
        same_dag_blob(&result, &original);
        assert(mesh_context_destroy(foreign) == MESH_OK);
    }
    const MeshAccounting before = mesh_context_usage(ctx);
    const size_t calls = allocator.calls, live = allocator.occupied;
    assert(before.emitted_bytes == sizeof sentinel);
    if (fault) allocator.failure = calls + fault;
    const MeshApiStatus status = mesh_value_export(ctx, total, "text/canonical", NULL, 0, &result);
    const size_t allocations = allocator.calls - calls;
    allocator.failure = 0;
    if (!enough_output || fault) {
        assert(status == (fault ? MESH_NOMEM : MESH_BUDGET));
        assert(!fault || allocations >= fault);
        same_dag_blob(&result, &original);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && allocator.occupied == live);
        assert(after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
        if (fault)
            assert(mesh_value_export(ctx, total, "text/canonical", NULL, 0, &result) == MESH_OK);
    } else {
        assert(status == MESH_OK);
    }
    if (enough_output) {
        assert(result.data != original.data && result._owned != original._owned && result.size == bytes);
        const MeshAccounting full = mesh_context_usage(ctx);
        assert(full.emitted_bytes == config.budget.output_bytes);
        MeshBlob repeat = original;
        assert(mesh_value_export(ctx, total, "text/canonical", NULL, 0, &repeat) == MESH_BUDGET);
        same_dag_blob(&repeat, &original);
        const MeshAccounting refused = mesh_context_usage(ctx);
        assert(refused.emitted_bytes == full.emitted_bytes && refused.live_bytes == full.live_bytes);
        mesh_value_release(total);
        assert(!memcmp(result.data, expected, sizeof expected));
        mesh_blob_release(ctx, &result);
        assert(!result.data && !result.size && !result._owned);
        assert(mesh_context_usage(ctx).emitted_bytes == config.budget.output_bytes);
    } else {
        mesh_value_release(total);
    }
    assert(original.size == sizeof sentinel && !memcmp(original.data, &sentinel, sizeof sentinel));
    mesh_blob_release(ctx, &original);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.occupied == 0);
    return allocations;
}

static void check_rational_dag_export(void)
{
    rational_dag_export_trial(false, 0);
    const size_t allocations = rational_dag_export_trial(true, 0);
    assert(allocations > 0);
    for (size_t fault = 1; fault <= allocations; ++fault)
        rational_dag_export_trial(true, fault);
    printf("S35 multi-limb rational text export passed adjacent caps and %zu allocation faults.\n", allocations);
}

typedef struct {
    const char *format;
    const void *data;
    size_t size;
} DagFaultInput;

static size_t fault_dag_import(MeshContext *ctx, DagFault *state, const DagFaultInput *input, MeshValue *sentinel)
{
    const size_t before = state->calls, live = state->occupied;
    MeshValue *result = dag_value(ctx, input->format, input->data, input->size);
    const size_t allocations = state->calls - before;
    mesh_value_release(result);
    assert(allocations > 0 && state->occupied == live);
    for (size_t i = 1; i <= allocations; ++i) {
        state->failure = state->calls + i;
        const size_t work = mesh_context_usage(ctx).charged_work;
        bad_dag_input(ctx, input->format, input->data, input->size, sentinel, MESH_NOMEM);
        assert(state->occupied == live && state->calls >= state->failure && mesh_context_usage(ctx).charged_work > work);
        state->failure = 0;
    }
    return allocations;
}

static size_t fault_dag_route(const char *implementation, const MeshRequest *request, const DagFaultInput *input,
                              const DagFaultInput *faulted_import, size_t *imports)
{
    DagFault state = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&state, dag_alloc, dag_realloc, dag_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *value = dag_value(ctx, input->format, input->data, input->size);
    if (faulted_import)
        *imports += fault_dag_import(ctx, &state, faulted_import, value);
    const size_t before = state.calls, live = state.occupied;
    MeshValue *baseline = dag_call(ctx, implementation, request, value);
    const size_t allocations = state.calls - before;
    mesh_value_release(baseline);
    assert(allocations > 0 && state.occupied == live);
    size_t previous_work = 0;
    for (size_t i = 1; i <= allocations; ++i) {
        state.failure = state.calls + i;
        const size_t work = mesh_context_usage(ctx).charged_work;
        dag_reject(ctx, implementation, request, value, value, MESH_NOMEM);
        const size_t charged = mesh_context_usage(ctx).charged_work - work;
        assert(state.occupied == live && state.calls >= state.failure && charged >= previous_work);
        if (implementation)
            assert(charged > 0);
        previous_work = charged;
        state.failure = 0;
    }
    assert(previous_work > 0);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK && state.occupied == 0);
    return allocations;
}

static void fault_dag_operations(void)
{
    const size_t source = 0, target = 2;
    const uint32_t one = 1, two = 2, large[] = {3, 5, 1};
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, zero = {0},
                          natural_wide = {.numerator = {1, 3, large}},
                          half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
                          wide = {.numerator = {1, 3, large}, .denominator = {1, 1, &two}};
    const MeshDagEdge plain_edges[] = {{0, 1, 2}, {1, 2, 1}};
    const MeshDagInput plain = {3, 2, source, target, plain_edges};
    const MeshNumericDagEdge edges[] = {{0, 1, half}, {1, 2, half}}, wide_edges[] = {{0, 1, wide}, {1, 2, half}};
    const MeshNumericDagInput rational = {MESH_DOMAIN_Q, 3, 2, 1, 1, edges, &source, &target};
    const MeshNumericDagInput tropical = {MESH_DOMAIN_MINPLUS, 3, 2, 1, 1, edges, &source, &target};
    const MeshNumericDagInput wide_import = {MESH_DOMAIN_Q, 3, 2, 1, 1, wide_edges, &source, &target};
    const MeshNumericDagEdge bit_edges[] = {{0, 1, unit}, {1, 2, zero}},
                             natural_edges[] = {{0, 1, unit}, {1, 2, natural_wide}};
    const MeshNumericDagInput bit = {MESH_DOMAIN_BOOL, 3, 2, 1, 1, bit_edges, &source, &target};
    const MeshNumericDagInput natural = {MESH_DOMAIN_NAT, 3, 2, 1, 1, natural_edges, &source, &target};
    const DagFaultInput legacy = {"graph.dag@1", &plain, sizeof plain};
    const DagFaultInput q = {"graph.dag@1/numeric-input", &rational, sizeof rational},
                        m = {"graph.dag@1/numeric-input", &tropical, sizeof tropical},
                        hi = {"graph.dag@1/numeric-input", &wide_import, sizeof wide_import};
    const DagFaultInput reach_inputs[] = {{"graph.dag@1/numeric-input", &bit, sizeof bit},
                                          {"graph.dag@1/numeric-input", &natural, sizeof natural}, q, m};
    const MeshRequest total = {.operation_id = "graph.path_total"};
    const MeshRequest reach = {.operation_id = "graph.reachability"};
    const MeshRequest shortest = {.operation_id = "graph.shortest_path"};
    size_t imports = 0;
    size_t calls = fault_dag_route("S35.dag.path_total.v1", &total, &legacy, &legacy, &imports);
    calls += fault_dag_route("S35.dag.reachability.v1", &reach, &legacy, NULL, &imports);
    calls += fault_dag_route("S35.dag.shortest_path.v1", &shortest, &legacy, NULL, &imports);
    calls += fault_dag_route("S35.numeric_dag.path_total.v1", &total, &q, &hi, &imports);
    calls += fault_dag_route("S35.numeric_dag.shortest_path.v1", &shortest, &m, NULL, &imports);
    const size_t base_imports = imports;
    size_t reach_faults = 0;
    for (size_t i = 0; i < sizeof reach_inputs / sizeof *reach_inputs; ++i) {
        const DagFaultInput *input = &reach_inputs[i];
        reach_faults += fault_dag_route(numeric_reach, &reach, input, i == 2 ? NULL : input, &imports);
        reach_faults += fault_dag_route(NULL, &reach, input, NULL, &imports);
    }
    calls += reach_faults;
    printf("S35 allocation faults passed (%zu import and %zu route allocations).\n", imports, calls);
    printf("S35 mixed-domain reachability checked %zu import and %zu pinned/routed allocation faults.\n",
           imports - base_imports, reach_faults);
}

static void check_wide_minplus_faults(void)
{
    const DagFaultInput input = {"graph.dag@1/numeric-input", &dag_wide_costs, sizeof dag_wide_costs};
    const MeshRequest shortest = {.operation_id = "graph.shortest_path"};
    size_t imports = 0;
    size_t calls = fault_dag_route("S35.numeric_dag.shortest_path.v1", &shortest, &input, &input, &imports);
    calls += fault_dag_route(NULL, &shortest, &input, NULL, &imports);
    printf("S35 wide min-plus shortest path passed %zu import and %zu pinned/routed allocation failures.\n", imports, calls);
}

int main(void) {
  semiring_path_oracles();
  check_reachability_oracle();
  check_reachability_guards();
  check_fractional_shortest_paths();
  check_weighted_path_oracles();
  check_minplus_wide_denominators();
  check_minplus_plan_width();
  legacy_and_distinct_words();
  dag_shape_and_caps();
  natural_chain_storage_bound();
  fault_dag_operations();
  check_wide_minplus_faults();
  check_rational_dag_export();
  MeshConfig cfg = mesh_config_default();
  cfg.budget.work_units = SIZE_MAX;
  MeshContext *c = NULL;
  assert(mesh_context_create(&cfg, &c) == MESH_OK);
  uint32_t one = 1, two = 2;
  MeshNumberInput u = {.numerator = {1, 1, &one}},
                  t = {.numerator = {1, 1, &two}}, zero = {0},
                  inf = {.positive_infinity = true};
  MeshNumericDagEdge edges[] = {{0, 1, u}, {0, 1, u}, {0, 2, t}, {1, 2, u}};
  size_t src[] = {0, 1}, sink[] = {1, 2};
  MeshNumericDagInput x = {MESH_DOMAIN_NAT, 3, 4, 2, 2, edges, src, sink};
  MeshValue *v = NULL;
  assert(mesh_value_import(c, "graph.dag@1/numeric-input", &x, sizeof x, &v) ==
         MESH_OK);
  scalar(c, v, "graph.path_total", "8");
  scalar(c, v, "graph.reachability", "1");
  mesh_value_release(v);
  MeshNumericDagEdge weighted[] = {{0, 1, t}, {0, 2, inf}, {1, 2, zero}};
  size_t s[] = {0}, end[] = {2};
  x = (MeshNumericDagInput){MESH_DOMAIN_MINPLUS, 3, 3, 1, 1, weighted, s, end};
  v = NULL;
  assert(mesh_value_import(c, "graph.dag@1/numeric-input", &x, sizeof x, &v) ==
         MESH_OK);
  scalar(c, v, "graph.path_total", "2");
  scalar(c, v, "graph.reachability", "1");
  MeshRequest req = {"graph.shortest_path", NULL, 0};
  const MeshValue *in[] = {v};
  MeshValue *out = NULL, *distance = NULL, *path = NULL;
  MeshBlob b = {0};
  assert(mesh_call(c, &req, in, 1, NULL, &out) == MESH_OK);
  assert(mesh_tuple_get(c, out, 0, &distance) == MESH_OK);
  assert(mesh_value_export(c, distance, "text/canonical", NULL, 0, &b) ==
         MESH_OK);
  assert(!strcmp(b.data, "2"));
  mesh_blob_release(c, &b);
  assert(mesh_tuple_get(c, out, 1, &path) == MESH_OK);
  assert(mesh_value_export(c, path, "array/row-major-u64", NULL, 0, &b) ==
         MESH_OK);
  assert(b.size == 3 * sizeof(uint64_t));
  const uint64_t *p = b.data;
  assert(p[0] == 0 && p[1] == 1 && p[2] == 2);
  mesh_blob_release(c, &b);
  mesh_value_release(path);
  mesh_value_release(distance);
  mesh_value_release(out);
  mesh_value_release(v);
  weighted[1].from = 2;
  weighted[1].to = 1;
  v = NULL;
  assert(mesh_value_import(c, "graph.dag@1/numeric-input", &x, sizeof x, &v) ==
         MESH_INVALID);
  MeshNumberInput half = {.numerator = {1, 1, &one},
                          .denominator = {1, 1, &two}};
  MeshNumericDagEdge rational[] = {{0, 1, half}, {0, 1, half}};
  size_t last[] = {1};
  x = (MeshNumericDagInput){MESH_DOMAIN_Q, 2, 2, 1, 1, rational, s, last};
  assert(mesh_value_import(c, "graph.dag@1/numeric-input", &x, sizeof x, &v) ==
         MESH_OK);
  scalar(c, v, "graph.path_total", "1");
  mesh_value_release(v);
  v = NULL;
  x = (MeshNumericDagInput){MESH_DOMAIN_BOOL, 1, 0, 1, 1, NULL, s, s};
  assert(mesh_value_import(c, "graph.dag@1/numeric-input", &x, sizeof x, &v) ==
         MESH_OK);
  scalar(c, v, "graph.path_total", "1");
  scalar(c, v, "graph.reachability", "1");
  mesh_value_release(v);
  assert(mesh_context_destroy(c) == MESH_OK);
  return 0;
}
