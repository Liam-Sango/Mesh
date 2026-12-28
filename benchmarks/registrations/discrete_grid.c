/* Exact discrete references for ordered decisions and small-width factor chains. */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mesh/mesh.h>
#include <mesh/formats/structured_discrete.h>
#include "harness/timing.h"

enum { MAX_AXES = 12, MAX_BDD_ROWS = 4096, MAX_FACTOR_ROWS = 1296, EDGE_CELLS = 6 };
typedef enum { AND, OR, NOT, CONDITION, BDD_EVAL, COUNT, BDD_WITNESS } BddOp;
typedef enum { NORMALIZE, EXPECT, UNIT_EXPECT, FACTOR_EVAL, SUM, MARGINAL, FACTOR_WITNESS } FactorOp;
typedef struct { const char *pin, *operation, *scope; size_t arity; } Route;
#define BDD(name, op, scope, arity) {"S32.robdd." name ".v1", op, scope, arity}
static const Route bdd_routes[] = {
    BDD("and", "predicate.and", "explicit_truth_table", 2),
    BDD("or", "predicate.or", "explicit_truth_table", 2),
    BDD("not", "predicate.not", "explicit_truth_table", 1),
    BDD("condition", "function.condition", "explicit_truth_table", 1),
    BDD("evaluate", "function.evaluate", "single_assignment", 1),
    BDD("count", "constraints.count", "exact_count", 1),
    BDD("witness", "constraints.witness", "first_feasible_assignment", 1),
};
#undef BDD
#define FACTOR(name, op, scope, arity) {"S33.factor_graph." name ".v1", op, scope, arity}
static const Route factor_routes[] = {
    FACTOR("normalize", "distribution.normalize", "explicit_normalized_table", 1),
    FACTOR("expectation", "distribution.expectation", "exact_weighted_mean", 2),
    FACTOR("expectation_unit_mass", "distribution.expectation_unit_mass", "exact_weighted_mean_known_mass", 2),
    FACTOR("evaluate", "function.evaluate", "single_assignment", 1),
    FACTOR("sum", "function.sum", "exact_mass", 1),
    FACTOR("marginal", "function.marginal", "all_retained_entries", 1),
    FACTOR("witness", "constraints.witness", "feasible_assignment", 1),
};
#undef FACTOR
static const char *const scales[] = {"small", "medium", "large"};

static bool selected_routes(const Route *routes, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        if (grid_selected_pin(routes[i].pin))
            return true;
    return false;
}

static void require(bool condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "discrete grid: %s\n", message);
        exit(1);
    }
}

static void ok(MeshContext *ctx, MeshApiStatus status, const char *action)
{
    if (status != MESH_OK) {
        fprintf(stderr, "discrete grid: %s: %s (%s)\n", action, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
        exit(1);
    }
}

static MeshValue *support(MeshContext *ctx, const char *pin, const MeshRequest *request,
                          const MeshValue *input)
{
    const MeshValue *in[] = {input};
    MeshValue *out = NULL;
    ok(ctx, grid_support_value(ctx, pin, request, in, 1, NULL, &out), pin);
    return out;
}

static MeshValue *measure(MeshContext *ctx, const Route *route, const char *scale,
                          const MeshAttr *attrs, size_t count, const MeshValue *a, const MeshValue *b)
{
    const MeshRequest request = {route->operation, attrs, count};
    const MeshValue *in[] = {a, b};
    MeshValue *out = NULL;
#ifdef MESH_BENCH_PROBE
    mesh_bench_variant(scale);
#else
    (void)scale;
#endif
    ok(ctx, mesh_call_specialist(ctx, route->pin, &request, in, route->arity, NULL, &out), route->pin);
    return out;
}

static void reference_row(const Route *route, const char *scale, const char *axis, const char *method,
                          size_t n, size_t rows, size_t stored, size_t bytes, size_t batch, uint64_t elapsed[7])
{
    printf("mesh_reference {\"pin\":\"%s\",\"scale\":\"%s\",\"axis\":\"%s\",\"method\":\"%s\","
           "\"scope\":\"%s\",\"axes\":%zu,\"assignments\":%zu,\"stored_entries\":%zu,\"size\":%zu,\"reference_bytes\":%zu,\"elapsed_ns\":[",
           route->pin, scale, axis, method, route->scope, n, rows, stored, n, bytes);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i) printf("%s%" PRIu64, i ? "," : "", elapsed[i]);
    printf("],\"iterations\":[");
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i) printf("%s%zu", i ? "," : "", batch);
    puts("]}");
}

static void check_integer(MeshContext *ctx, MeshValue *number, int64_t expected)
{
    int64_t actual;
    ok(ctx, mesh_value_get_i64(ctx, number, &actual), "read integer");
    require(actual == expected, "incorrect integer");
    mesh_value_release(number);
}

static void check_fraction(MeshContext *ctx, MeshValue *number, int64_t numerator, int64_t denominator)
{
    int64_t a = denominator, b = numerator < 0 ? -numerator : numerator;
    while (b) {
        const int64_t remainder = a % b;
        a = b;
        b = remainder;
    }
    numerator /= a;
    denominator /= a;
    char wanted[80];
    if (denominator == 1) snprintf(wanted, sizeof wanted, "%" PRId64, numerator);
    else snprintf(wanted, sizeof wanted, "%" PRId64 "/%" PRId64, numerator, denominator);
    MeshBlob actual = {0};
    ok(ctx, mesh_value_export(ctx, number, "text/canonical", NULL, 0, &actual), "read rational");
    require(actual.size == strlen(wanted) && !memcmp(actual.data, wanted, actual.size), "incorrect rational");
    mesh_blob_release(ctx, &actual);
    mesh_value_release(number);
}

static void read_witness(MeshContext *ctx, const MeshValue *value, size_t n, uint64_t *point)
{
    MeshBlob blob = {0};
    ok(ctx, mesh_value_export(ctx, value, "array/row-major-u64", NULL, 0, &blob), "read witness");
    require(blob.size == n * sizeof *point, "incorrect witness length");
    memcpy(point, blob.data, blob.size);
    mesh_blob_release(ctx, &blob);
}

static void check_axes(const MeshValue *value, const uint64_t *axis_ids, const size_t *shape, size_t n)
{
    MeshValueInfo info;
    require(mesh_value_describe(value, &info) == MESH_OK && info.logical_axis_count_known &&
            info.logical_axis_count == n, "wrong output rank");
    for (size_t i = 0; i < n; ++i) {
        MeshAxisGroup group;
        require(mesh_value_axis_group(value, "domain", i, &group) == MESH_OK &&
                group.count == 1 && group.id_base == axis_ids[i] && group.arity == shape[i], "wrong output axis");
    }
}

static uint64_t bit(size_t n, size_t row, size_t i)
{
    return (row >> (n - 1 - i)) & 1u;
}

static void bit_point(size_t n, size_t row, uint64_t *point)
{
    for (size_t i = 0; i < n; ++i) point[i] = bit(n, row, i);
}

/* f = all pairs have at least one member. g = every first member implies
 * the second. Build each two-level decision block from its suffix root. */
static MeshValue *make_bdd(MeshContext *ctx, size_t n, const uint64_t *ids,
                           MeshBddNode *nodes, bool implication)
{
    size_t used = 0, root = 1;
    for (size_t i = n; i > 0; i -= 2) {
        size_t second = used + 2;
        nodes[used++] = (MeshBddNode){i - 1, 0, root};
        nodes[used++] = (MeshBddNode){i - 2, implication ? root : second, implication ? second : root};
        root = used + 1;
    }
    MeshValue *value = NULL;
    const MeshBddInput input = {n, used, root, ids, nodes};
    ok(ctx, mesh_value_import(ctx, "bool.robdd@1", &input, sizeof input, &value), "import paired decisions");
    return value;
}

static bool bdd_formula(size_t n, size_t row, bool implication)
{
    bool result = true;
    for (size_t i = 0; i < n; i += 2)
        result &= (bit(n, row, i) != implication) || bit(n, row, i + 1);
    return result;
}

static bool bdd_lookup(const MeshBddNode *nodes, size_t n, size_t row)
{
    size_t id = n + 1;
    while (id > 1) {
        const MeshBddNode node = nodes[id - 2];
        id = bit(n, row, node.level) ? node.high : node.low;
    }
    return id == 1;
}

static size_t bdd_reference(BddOp op, const MeshBddNode *a, const MeshBddNode *b,
                            size_t n, size_t selected, size_t fixed, uint8_t *table)
{
    const size_t rows = (size_t)1 << n;
    if (op == BDD_EVAL) return bdd_lookup(a, n, selected);
    size_t total = 0;
    for (size_t i = 0; i < rows; ++i) {
        const bool f = bdd_lookup(a, n, op == CONDITION ? i & ~fixed : i);
        switch (op) {
        case AND: table[i] = f && bdd_lookup(b, n, i); break;
        case OR: table[i] = f || bdd_lookup(b, n, i); break;
        case NOT: table[i] = !f; break;
        case CONDITION: table[i] = f; break;
        case COUNT: total += f; break;
        case BDD_WITNESS: if (f) return i; break;
        default: break;
        }
    }
    return total;
}

static void run_bdd(MeshContext *ctx, size_t scale_index)
{
    const char *scale = scales[scale_index];
    const size_t n = 4 * (scale_index + 1), rows = (size_t)1 << n;
    uint64_t ids[MAX_AXES] = {0}, query[MAX_AXES], point[MAX_AXES];
    size_t shape[MAX_AXES];
    for (size_t i = 0; i < n; ++i) {
        ids[i] = 431 - 17 * i;
        shape[i] = 2;
    }
    MeshBddNode nodes[2][MAX_AXES];
    MeshValue *f = make_bdd(ctx, n, ids, nodes[0], false), *g = make_bdd(ctx, n, ids, nodes[1], true);
    uint8_t oracle[MAX_BDD_ROWS], conventional[MAX_BDD_ROWS];
    const size_t fixed_level = n / 2, fixed = (size_t)1 << (n - 1 - fixed_level);
    const size_t selected = scale_index == 1 ? rows - 4 : rows - 1;
    bit_point(n, selected, query);
    const MeshAttr where = {"input", MESH_ATTR_U64_LIST, {.u64_list = {query, n}}};
    const MeshAttr check_where = {"input", MESH_ATTR_U64_LIST, {.u64_list = {point, n}}};
    const MeshRequest evaluate = {"function.evaluate", &check_where, 1};
    const MeshAttr condition[] = {
        {"axis", MESH_ATTR_U64, {.u64 = ids[fixed_level]}},
        {"value", MESH_ATTR_BOOL, {.boolean = false}},
    };
    for (BddOp op = AND; op <= BDD_WITNESS; ++op) {
        const Route *route = bdd_routes + op;
        if (!grid_selected_pin(route->pin)) continue;
        size_t total = 0, first = rows;
        for (size_t i = 0; i < rows; ++i) {
            const bool a = bdd_formula(n, i, false), b = bdd_formula(n, i, true);
            if (a && first == rows) first = i;
            total += a;
            switch (op) {
            case AND: oracle[i] = a && b; break;
            case OR: oracle[i] = a || b; break;
            case NOT: oracle[i] = !a; break;
            case CONDITION: oracle[i] = bdd_formula(n, i & ~fixed, false); break;
            default: break;
            }
        }
        const size_t expected = op == COUNT ? total : op == BDD_WITNESS ? first : bdd_formula(n, selected, false);
        uint64_t elapsed[BENCH_TIMING_REPS];
        BenchWindow windows[BENCH_TIMING_REPS];
        size_t batch = 1, actual = 0;
        for (int rep = -1; rep < BENCH_TIMING_REPS;) {
            const uint64_t start = bench_time_ns();
            for (size_t i = 0; i < batch; ++i) {
                actual = bdd_reference(op, nodes[0], nodes[1], n, selected, fixed, conventional);
                BENCH_KEEP(actual);
                BENCH_KEEP(conventional);
            }
            const uint64_t end = bench_time_ns();
            const uint64_t duration = end - start;
            require(op <= CONDITION ? !memcmp(oracle, conventional, rows) : actual == expected,
                    "ROBDD conventional result disagrees with pair formula");
            if (rep < 0) {
                const size_t next = bench_timing_batch(batch, duration);
                if (next != batch) {
                    batch = next;
                    continue;
                }
            } else {
                elapsed[rep] = duration;
                windows[rep] = (BenchWindow){start, end};
            }
            ++rep;
        }
        grid_timing_windows(route->pin, windows);
        GRID_CAPACITY(route->pin, scale, sizeof actual + (op <= CONDITION ? rows : 0), {
            actual = bdd_reference(op, nodes[0], nodes[1], n, selected, fixed, conventional);
            BENCH_KEEP(actual);
            BENCH_KEEP(conventional);
        });
        reference_row(route, scale, "decision_axes", "explicit_assignment_traversal",
                      n, rows, route->arity * n, sizeof actual + (op <= CONDITION ? rows : 0), batch, elapsed);
        const MeshAttr *attrs = op == CONDITION ? condition : op == BDD_EVAL ? &where : NULL;
        MeshValue *value = measure(ctx, route, scale, attrs, op == CONDITION ? 2 : op == BDD_EVAL, f, g);
        if (op <= CONDITION) {
            check_axes(value, ids, shape, n);
            for (size_t row = 0; row < rows; ++row) {
                bit_point(n, row, point);
                check_integer(ctx, support(ctx, bdd_routes[BDD_EVAL].pin, &evaluate, value), oracle[row]);
            }
            mesh_value_release(value);
        } else if (op == BDD_WITNESS) {
            read_witness(ctx, value, n, point);
            for (size_t i = 0; i < n; ++i)
                require(point[i] == bit(n, first, i), "wrong first ROBDD witness");
            mesh_value_release(value);
        } else {
            check_integer(ctx, value, (int64_t)expected);
        }
    }
    mesh_value_release(g);
    mesh_value_release(f);
}

typedef struct {
    size_t n, rows, shape[MAX_AXES], stored;
    uint64_t ids[MAX_AXES];
    uint32_t weights[MAX_AXES][EDGE_CELLS], witness_weights[MAX_AXES][EDGE_CELLS];
} Chain;

typedef struct {
    int64_t table[MAX_FACTOR_ROWS], marginal[EDGE_CELLS], mass, moment;
    size_t first;
} ChainResult;

static const int64_t observable[EDGE_CELLS] = {-3, 1, 2, 5, -2, 4};

static void init_chain(Chain *chain, size_t n)
{
    *chain = (Chain){.n = n, .rows = 1};
    for (size_t i = 0; i < n; ++i) {
        chain->shape[i] = 2 + (i & 1);
        chain->rows *= chain->shape[i];
        chain->ids[i] = 911 - 29 * i;
    }
    for (size_t edge = 0; edge + 1 < n; ++edge) {
        for (size_t a = 0; a < chain->shape[edge]; ++a)
            for (size_t b = 0; b < chain->shape[edge + 1]; ++b) {
                const size_t cell = a * chain->shape[edge + 1] + b;
                chain->weights[edge][cell] = (unsigned)((5 * a + 3 * b + edge) % 4);
                chain->witness_weights[edge][cell] = (edge + a + b) % chain->shape[edge + 1] == 1;
            }
        chain->stored += chain->shape[edge] * chain->shape[edge + 1];
    }
}

static MeshValue *make_chain(MeshContext *ctx, const Chain *c, bool witness, bool partial, bool observ)
{
    static const uint32_t magnitudes[] = {3, 1, 2, 5, 2, 4}, one = 1;
    MeshNumberInput entries[MAX_AXES][EDGE_CELLS] = {0};
    MeshFactorInput factors[MAX_AXES];
    size_t order[MAX_AXES];
    const size_t count = observ ? 1 : c->n - 1;
    for (size_t edge = 0; edge < count; ++edge) {
        const size_t cells = c->shape[edge] * c->shape[edge + 1];
        factors[edge] = (MeshFactorInput){UINT64_C(3) << edge, cells, entries[edge]};
        for (size_t cell = 0; cell < cells; ++cell) {
            const uint32_t *p = witness ? &c->witness_weights[edge][cell] : &c->weights[edge][cell];
            const int sign = observ ? (observable[cell] < 0 ? -1 : 1) : (*p != 0);
            if (sign)
                entries[edge][cell].numerator = (MeshIntegerInput){sign, 1, observ ? magnitudes + cell : p};
            if (!witness) entries[edge][cell].denominator = (MeshIntegerInput){1, 1, &one};
        }
    }
    const size_t eliminated = observ ? 0 : partial ? c->n - 2 : c->n;
    for (size_t i = 0; i < eliminated; ++i) order[i] = i + (partial ? 1 : 0);
    const MeshFactorGraphInput input = {witness ? MESH_DOMAIN_BOOL : MESH_DOMAIN_Q,
                                       c->n, count, eliminated, c->ids, c->shape, order, factors};
    MeshValue *value = NULL;
    ok(ctx, mesh_value_import(ctx, observ ? "factor.graph@1/observable-input" : "factor.graph@1",
                              &input, sizeof input, &value), "import factor chain");
    return value;
}

static void chain_point(const Chain *c, size_t row, uint64_t *point)
{
    for (size_t i = c->n; i-- > 0;) {
        point[i] = row % c->shape[i];
        row /= c->shape[i];
    }
}

/* Independent oracle recursively extends the assignment prefix and carries
 * its weight, evidence bit and first-edge observable to each leaf. */
static void chain_oracle(const Chain *c, ChainResult *out, size_t i, size_t previous, size_t first_axis,
                         size_t row, int64_t weight, int64_t obs, bool feasible)
{
    if (i == c->n) {
        out->table[row] = weight;
        out->mass += weight;
        out->moment += weight * obs;
        out->marginal[first_axis * c->shape[i - 1] + previous] += weight;
        if (feasible && out->first == c->rows) out->first = row;
        return;
    }
    for (size_t x = 0; x < c->shape[i]; ++x) {
        const size_t cell = previous * c->shape[i] + x;
        chain_oracle(c, out, i + 1, x, i ? first_axis : x, row * c->shape[i] + x,
                     i ? weight * c->weights[i - 1][cell] : 1, i == 1 ? observable[cell] : obs,
                     feasible && (!i || c->witness_weights[i - 1][cell]));
    }
}

static int64_t chain_product(const Chain *c, const uint64_t *point, bool feasible)
{
    int64_t result = 1;
    for (size_t i = 1; i < c->n; ++i) {
        const size_t entry = point[i - 1] * c->shape[i] + point[i];
        result *= feasible ? c->witness_weights[i - 1][entry] : c->weights[i - 1][entry];
    }
    return result;
}

static void chain_reference(const Chain *c, FactorOp op, size_t selected, int64_t known_mass, ChainResult *out)
{
    uint64_t point[MAX_AXES];
    out->mass = op == UNIT_EXPECT ? known_mass : 0;
    out->moment = 0;
    out->first = c->rows;
    memset(out->marginal, 0, sizeof out->marginal);
    if (op == FACTOR_EVAL) {
        chain_point(c, selected, point);
        out->mass = chain_product(c, point, false);
        return;
    }
    for (size_t row = 0; row < c->rows; ++row) {
        chain_point(c, row, point);
        const int64_t w = chain_product(c, point, op == FACTOR_WITNESS);
        if (op == FACTOR_WITNESS && w) {
            out->first = row;
            return;
        }
        if (op == NORMALIZE) out->table[row] = w;
        if (op == NORMALIZE || op == EXPECT || op == SUM) out->mass += w;
        if (op == EXPECT || op == UNIT_EXPECT)
            out->moment += w * observable[point[0] * c->shape[1] + point[1]];
        if (op == MARGINAL) out->marginal[point[0] * c->shape[c->n - 1] + point[c->n - 1]] += w;
    }
}

static void check_chain_reference(const Chain *c, FactorOp op, size_t selected,
                                  const ChainResult *actual, const ChainResult *oracle)
{
    bool valid = false;
    switch (op) {
    case NORMALIZE:
        valid = actual->mass == oracle->mass && !memcmp(actual->table, oracle->table, c->rows * sizeof(int64_t));
        break;
    case EXPECT:
    case UNIT_EXPECT:
        valid = actual->mass == oracle->mass && actual->moment == oracle->moment;
        break;
    case FACTOR_EVAL: valid = actual->mass == oracle->table[selected]; break;
    case SUM: valid = actual->mass == oracle->mass; break;
    case MARGINAL: valid = !memcmp(actual->marginal, oracle->marginal, sizeof actual->marginal); break;
    case FACTOR_WITNESS: valid = actual->first == oracle->first; break;
    }
    require(valid, "factor conventional result disagrees with prefix oracle");
}

static void run_factor(MeshContext *ctx, size_t scale_index)
{
    const char *scale = scales[scale_index];
    Chain chain;
    init_chain(&chain, 4 + 2 * scale_index);
    const size_t n = chain.n, selected = chain.rows / 3 + 1;
    ChainResult oracle = {.first = chain.rows}, actual = {0};
    chain_oracle(&chain, &oracle, 0, 0, 0, 0, 1, 0, true);
    require(oracle.mass > 0 && oracle.first < chain.rows, "degenerate chain fixture");
    MeshValue *full = make_chain(ctx, &chain, false, false, false);
    MeshValue *partial = make_chain(ctx, &chain, false, true, false);
    MeshValue *obs = make_chain(ctx, &chain, false, false, true);
    MeshValue *evidence = make_chain(ctx, &chain, true, false, false);
    MeshValue *normalized = NULL;
    uint64_t point[MAX_AXES];
    MeshAttr where = {"input", MESH_ATTR_U64_LIST, {.u64_list = {point, n}}};
    const MeshRequest eval = {"function.evaluate", &where, 1};
    const MeshRequest sum = {.operation_id = "function.sum"};
    for (FactorOp op = NORMALIZE; op <= FACTOR_WITNESS; ++op) {
        const Route *route = factor_routes + op;
        if (!grid_selected_pin(route->pin)) {
            if (op == NORMALIZE && grid_selected_pin(factor_routes[UNIT_EXPECT].pin)) {
                const MeshRequest request = {route->operation, NULL, 0};
                normalized = support(ctx, route->pin, &request, full);
            }
            continue;
        }
        uint64_t elapsed[BENCH_TIMING_REPS];
        BenchWindow windows[BENCH_TIMING_REPS];
        size_t batch = 1;
        for (int rep = -1; rep < BENCH_TIMING_REPS;) {
            const uint64_t start = bench_time_ns();
            for (size_t i = 0; i < batch; ++i) {
                chain_reference(&chain, op, selected, oracle.mass, &actual);
                BENCH_KEEP(actual);
            }
            const uint64_t end = bench_time_ns();
            const uint64_t duration = end - start;
            check_chain_reference(&chain, op, selected, &actual, &oracle);
            if (rep < 0) {
                const size_t next = bench_timing_batch(batch, duration);
                if (next != batch) {
                    batch = next;
                    continue;
                }
            } else {
                elapsed[rep] = duration;
                windows[rep] = (BenchWindow){start, end};
            }
            ++rep;
        }
        grid_timing_windows(route->pin, windows);
        GRID_CAPACITY(route->pin, scale, n * sizeof *point + sizeof actual.marginal +
                      sizeof actual.mass + sizeof actual.moment + sizeof actual.first +
                      (op == NORMALIZE ? chain.rows * sizeof *actual.table : 0),
                      chain_reference(&chain, op, selected, oracle.mass, &actual); BENCH_KEEP(actual));
        reference_row(route, scale, "chain_axes", "mixed_radix_assignment_products",
                      n, chain.rows, chain.stored, n * sizeof *point + sizeof actual.marginal +
                      sizeof actual.mass + sizeof actual.moment + sizeof actual.first +
                      (op == NORMALIZE ? chain.rows * sizeof *actual.table : 0), batch, elapsed);
        where.as.u64_list.length = n;
        chain_point(&chain, selected, point);
        const MeshValue *input = op == UNIT_EXPECT ? normalized : op == MARGINAL ? partial :
                                 op == FACTOR_WITNESS ? evidence : full;
        MeshValue *value = measure(ctx, route, scale, op == FACTOR_EVAL ? &where : NULL, op == FACTOR_EVAL,
                                   input, obs);
        switch (op) {
        case NORMALIZE:
            normalized = value;
            check_axes(normalized, chain.ids, chain.shape, n);
            check_fraction(ctx, support(ctx, factor_routes[SUM].pin, &sum, normalized), 1, 1);
            for (size_t row = 0; row < chain.rows; ++row) {
                chain_point(&chain, row, point);
                check_fraction(ctx, support(ctx, factor_routes[FACTOR_EVAL].pin, &eval, normalized),
                               oracle.table[row], oracle.mass);
            }
            break;
        case EXPECT:
        case UNIT_EXPECT: check_fraction(ctx, value, oracle.moment, oracle.mass); break;
        case FACTOR_EVAL: check_fraction(ctx, value, oracle.table[selected], 1); break;
        case SUM: check_fraction(ctx, value, oracle.mass, 1); break;
        case MARGINAL: {
            const uint64_t kept_ids[] = {chain.ids[0], chain.ids[n - 1]};
            const size_t kept_shape[] = {chain.shape[0], chain.shape[n - 1]};
            check_axes(value, kept_ids, kept_shape, 2);
            where.as.u64_list.length = 2;
            for (size_t i = 0; i < kept_shape[0] * kept_shape[1]; ++i) {
                point[0] = i / kept_shape[1];
                point[1] = i % kept_shape[1];
                check_fraction(ctx, support(ctx, factor_routes[FACTOR_EVAL].pin, &eval, value),
                               oracle.marginal[i], 1);
            }
            mesh_value_release(value);
            break;
        }
        case FACTOR_WITNESS:
            read_witness(ctx, value, n, point);
            for (size_t i = 0; i < n; ++i)
                require(point[i] < chain.shape[i], "invalid factor witness coordinate");
            require(chain_product(&chain, point, true), "factor witness excludes evidence");
            mesh_value_release(value);
            break;
        }
    }
    mesh_value_release(normalized);
    mesh_value_release(evidence);
    mesh_value_release(obs);
    mesh_value_release(partial);
    mesh_value_release(full);
}

int main(void)
{
    for (size_t i = 0; i < sizeof scales / sizeof *scales; ++i) {
        if (!grid_selected_scale(scales[i])) continue;
        grid_variant(scales[i]);
        MeshConfig config = mesh_config_default();
        MeshContext *ctx = NULL;
        config.budget.work_units = SIZE_MAX;
        require(mesh_context_create(&config, &ctx) == MESH_OK, "create Mesh context");
        if (selected_routes(bdd_routes, sizeof bdd_routes / sizeof *bdd_routes))
            run_bdd(ctx, i);
        if (selected_routes(factor_routes, sizeof factor_routes / sizeof *factor_routes))
            run_factor(ctx, i);
        ok(ctx, mesh_context_destroy(ctx), "destroy Mesh context");
    }
    return 0;
}
