/* S56/S57. Exhaust the binary truth tables and enumerate weighted
 * assignments directly, without any circuit or frontier recurrence. */
#include <mesh/formats/circuit.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define TOTAL "S56.circuit.total.v1"
#define WITNESS "S56.circuit.witness.v1"
#define COMPILE "S57.frontier.compile.v1"
#define BDD "S57.frontier.bdd.v1"

static void receipt(const char *pin, MeshDomain input, MeshDomain output, const char *name, size_t checks)
{
    printf("registration_oracle %s inputs=%d domain=%d case=%s checks=%zu\n",
           pin, (int)input, (int)output, name, checks);
}

static MeshValue *call(MeshContext *ctx, const MeshValue *v, const char *pin, const char *op)
{
    const MeshRequest req = {.operation_id = op};
    MeshValue *result = NULL;
    MeshApiStatus s = pin ? mesh_call_specialist(ctx, pin, &req, &v, 1, NULL, &result)
                          : mesh_call(ctx, &req, &v, 1, NULL, &result);
    if (s != MESH_OK)
        fprintf(stderr, "%s: %s\n", op, mesh_status_string(s));
    assert(s == MESH_OK && result);
    return result;
}

static void reject(MeshContext *ctx, MeshValue *v, const char *pin, const char *op)
{
    const MeshRequest req = {.operation_id = op};
    MeshValue *result = v;
    const MeshValue *input = v;
    size_t before = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, pin, &req, &input, 1, NULL, &result) == MESH_INVALID);
    assert(result == v && mesh_context_usage(ctx).live_bytes == before);
}

static void scalar(MeshContext *ctx, MeshValue *v, size_t num, size_t den)
{
    size_t a = num, b = den;
    while (b) {
        size_t rem = a % b;
        a = b;
        b = rem;
    }
    char text[64];
    if (a == den)
        snprintf(text, sizeof text, "%zu", num / a);
    else
        snprintf(text, sizeof text, "%zu/%zu", num / a, den / a);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, v, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(!strcmp(text, blob.data));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(v);
}

static void witness(MeshContext *ctx, MeshValue *v, const uint64_t *point, size_t n)
{
    MeshValue *answer = call(ctx, v, WITNESS, "circuit.witness");
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, answer, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == n * sizeof *point && !memcmp(blob.data, point, blob.size));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(answer);
}

static void binary_tables(MeshContext *ctx)
{
    const uint64_t ids[] = {55, 10, 80};
    const size_t arities[] = {2, 2, 2}, axes[] = {0, 2};
    size_t forget[] = {2, 1, 2};
    uint8_t table[4];
    MeshFrontierConstraint constraint = {2, axes, 4, table};
    MeshFrontierInput input = {3, ids, arities, NULL, forget, 1, &constraint};
    for (unsigned mask = 0; mask < 16; ++mask) {
        for (unsigned j = 0; j < 4; ++j)
            table[j] = (mask >> j) & 1u;
        MeshValue *f = NULL;
        assert(mesh_value_import(ctx, "frontier@1", &input, sizeof input, &f) == MESH_OK);
        memset(table, 0, sizeof table);
        MeshValue *circuit = call(ctx, f, COMPILE, "frontier.compile");
        MeshValue *bdd = call(ctx, f, BDD, "frontier.bdd");
        mesh_value_release(f);
        uint64_t point[3], first[3] = {0};
        const MeshAttr attr = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 3}};
        const MeshRequest req = {"function.evaluate", &attr, 1};
        size_t total = 0;
        for (unsigned row = 0; row < 8; ++row) {
            point[0] = row >> 2;
            point[1] = (row >> 1) & 1u;
            point[2] = row & 1u;
            unsigned allowed = (mask >> (2 * point[0] + point[2])) & 1u;
            const MeshValue *operand = bdd;
            MeshValue *answer = NULL;
            assert(mesh_call(ctx, &req, &operand, 1, NULL, &answer) == MESH_OK);
            scalar(ctx, answer, allowed, 1);
            if (allowed) {
                if (!total)
                    memcpy(first, point, sizeof first);
                ++total;
            }
        }
        scalar(ctx, call(ctx, circuit, TOTAL, "circuit.total"), total, 1);
        scalar(ctx, call(ctx, bdd, NULL, "constraints.count"), total, 1);
        if (total)
            witness(ctx, circuit, first, 3);
        else
            reject(ctx, circuit, WITNESS, "circuit.witness");
        mesh_value_release(circuit);
        mesh_value_release(bdd);
    }
    receipt(COMPILE, MESH_DOMAIN_BOOL, MESH_DOMAIN_Q, "forgotten-choices", 16);
    receipt(BDD, MESH_DOMAIN_BOOL, MESH_DOMAIN_BOOL, "binary-truth-tables", 144);
    receipt(TOTAL, MESH_DOMAIN_Q, MESH_DOMAIN_Q, "binary-counts", 16);
    receipt(WITNESS, MESH_DOMAIN_Q, MESH_DOMAIN_NAT, "first-solutions", 15);
    forget[0] = 1;
    MeshValue *out = NULL;
    assert(mesh_value_import(ctx, "frontier@1", &input, sizeof input, &out) == MESH_INVALID && !out);
    forget[0] = 2;
    table[3] = 2;
    assert(mesh_value_import(ctx, "frontier@1", &input, sizeof input, &out) == MESH_INVALID && !out);
}

/* (x=0 OR y=1) AND z=1. Axis y is absent on one branch. The fourth
 * axis is absent at the root. Both need weighted smoothing. */
static void weighted(MeshContext *ctx)
{
    const uint64_t ids[] = {3, 17, 6, 2};
    const size_t arities[] = {2, 3, 2, 2};
    const uint32_t num[] = {1, 2, 0, 5, 3, 7, 1, 0, 3}, den = 2;
    MeshNumberInput weights[9] = {0};
    for (size_t j = 0; j < 9; ++j) {
        if (num[j])
            weights[j].numerator = (MeshIntegerInput){1, 1, num + j};
        weights[j].denominator = (MeshIntegerInput){1, 1, &den};
    }
    const size_t y[] = {0, 1, 0}, x[] = {1, 2}, z[] = {0, 1}, both[] = {3, 4};
    MeshCircuitNode nodes[] = {{MESH_CIRCUIT_FALSE, 0, 0, NULL}, {MESH_CIRCUIT_TRUE, 0, 0, NULL},
                               {MESH_CIRCUIT_DECISION, 1, 3, y}, {MESH_CIRCUIT_DECISION, 0, 2, x},
                               {MESH_CIRCUIT_DECISION, 2, 2, z}, {MESH_CIRCUIT_AND, 0, 2, both}};
    MeshCircuitInput direct = {4, ids, arities, weights, 6, nodes};
    MeshValue *c = NULL;
    assert(mesh_value_import(ctx, "circuit@1", &direct, sizeof direct, &c) == MESH_OK);
    const uint8_t xy[] = {1, 1, 1, 0, 1, 0}, only_one[] = {0, 1};
    const size_t forget[] = {1, 1, 2, 3}, pair[] = {0, 1}, single[] = {2};
    const MeshFrontierConstraint tables[] = {{2, pair, 6, xy}, {1, single, 2, only_one}};
    MeshFrontierInput input = {4, ids, arities, weights, forget, 2, tables};
    MeshValue *f = NULL;
    assert(mesh_value_import(ctx, "frontier@1", &input, sizeof input, &f) == MESH_OK);
    reject(ctx, f, BDD, "frontier.bdd");
    MeshValue *compiled = call(ctx, f, COMPILE, "frontier.compile");
    size_t mass = 0;
    for (size_t a = 0; a < 2; ++a)
        for (size_t b = 0; b < 3; ++b)
            for (size_t d = 0; d < 2; ++d)
                for (size_t e = 0; e < 2; ++e)
                    if ((!a || b == 1) && d)
                        mass += num[a] * num[b + 2] * num[d + 5] * num[e + 7];
    const uint64_t point[] = {0, 1, 1, 1};
    scalar(ctx, call(ctx, c, TOTAL, "circuit.total"), mass, 16);
    scalar(ctx, call(ctx, compiled, TOTAL, "circuit.total"), mass, 16);
    witness(ctx, c, point, 4);
    witness(ctx, compiled, point, 4);
    receipt(COMPILE, MESH_DOMAIN_Q, MESH_DOMAIN_Q, "ternary-rational", 2);
    receipt(TOTAL, MESH_DOMAIN_Q, MESH_DOMAIN_Q, "skipped-scopes", 2);
    receipt(WITNESS, MESH_DOMAIN_Q, MESH_DOMAIN_NAT, "positive-only", 2);
    mesh_value_release(compiled);
    mesh_value_release(f);

    size_t before = mesh_context_usage(ctx).live_bytes;
    MeshValue *out = c;
    nodes[4].axis = 0; /* Overlapping AND scopes. */
    assert(mesh_value_import(ctx, "circuit@1", &direct, sizeof direct, &out) == MESH_INVALID);
    nodes[4].axis = 2;
    nodes[3].children = (size_t[]){1, 3}; /* Self reference. */
    assert(mesh_value_import(ctx, "circuit@1", &direct, sizeof direct, &out) == MESH_INVALID);
    nodes[3].children = x;
    nodes[5] = (MeshCircuitNode){MESH_CIRCUIT_DECISION, 0, 2, both}; /* Repeated guard. */
    assert(mesh_value_import(ctx, "circuit@1", &direct, sizeof direct, &out) == MESH_INVALID);
    nodes[5] = (MeshCircuitNode){(MeshCircuitOp)99, 0, 2, both}; /* Unproved OR. */
    assert(mesh_value_import(ctx, "circuit@1", &direct, sizeof direct, &out) == MESH_INVALID);
    nodes[5] = (MeshCircuitNode){MESH_CIRCUIT_AND, 0, 2, both};
    weights[1].numerator.sign = -1;
    assert(mesh_value_import(ctx, "circuit@1", &direct, sizeof direct, &out) == MESH_INVALID);
    assert(out == c && before == mesh_context_usage(ctx).live_bytes);
    scalar(ctx, call(ctx, c, TOTAL, "circuit.total"), mass, 16);
    mesh_value_release(c);
}

/* Every branch forgets its value immediately. A constant-width frontier
 * still accounts for all 2^65 paths. Run both bridges in reusable plans. */
static void free_axes(MeshContext *ctx)
{
    enum { N = 65 };
    uint64_t ids[N];
    size_t arities[N], forget[N];
    for (size_t i = 0; i < N; ++i) {
        ids[i] = i;
        arities[i] = 2;
        forget[i] = i;
    }
    MeshFrontierInput f = {N, ids, arities, NULL, forget, 0, NULL};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "frontier@1", &f, sizeof f, &value) == MESH_OK);
    const MeshValue *input = value;
    const char *paths[][2] = {{"frontier.compile", "circuit.total"},
                              {"frontier.bdd", "constraints.count"}};
    for (size_t i = 0; i < 2; ++i) {
        MeshGraph *graph = NULL;
        MeshNodeId node;
        assert(mesh_graph_create(ctx, &graph) == MESH_OK);
        assert(mesh_graph_input(graph, 0, &node) == MESH_OK);
        for (size_t j = 0; j < 2; ++j) {
            MeshRequest req = {.operation_id = paths[i][j]};
            assert(mesh_graph_add(graph, &req, &node, 1, &node) == MESH_OK);
        }
        assert(mesh_graph_set_outputs(graph, &node, 1) == MESH_OK);
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, &input, 1, NULL, &plan) == MESH_OK);
        mesh_graph_release(graph);
        for (size_t run = 0; run < 2; ++run) {
            MeshValue *out = NULL;
            assert(mesh_plan_run(ctx, plan, &input, 1, &out, 1) == MESH_OK);
            MeshBlob blob = {0};
            assert(mesh_value_export(ctx, out, "text/canonical", NULL, 0, &blob) == MESH_OK);
            assert(!strcmp(blob.data, "36893488147419103232"));
            mesh_blob_release(ctx, &blob);
            mesh_value_release(out);
        }
        mesh_plan_release(plan);
    }
    mesh_value_release(value);
}

static void budget(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.max_terms = 32;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint64_t ids[] = {1, 2, 3, 4, 5};
    const size_t arities[] = {2, 2, 2, 2, 2}, forget[] = {4, 4, 4, 4, 4};
    MeshFrontierInput f = {5, ids, arities, NULL, forget, 0, NULL};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "frontier@1", &f, sizeof f, &v) == MESH_BUDGET && !v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    size_t initial = mesh_context_usage(ctx).live_bytes;
    binary_tables(ctx);
    weighted(ctx);
    free_axes(ctx);
    assert(mesh_context_usage(ctx).live_bytes == initial);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    budget();
    puts("Circuit and frontier checks passed.");
    return 0;
}
