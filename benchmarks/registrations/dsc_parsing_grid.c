/* Exhaustive derivation and automaton-run comparisons for S92 and S93. */
#include "dsc_grid.h"

typedef enum {
    PARSE_COUNT, PARSE_INSIDE, PARSE_FEASIBLE, PARSE_MINIMUM, PARSE_TRACE, PARSE_GRADIENT,
    TREE_WEIGHT, TREE_BEST, TREE_WITNESS,
} ParseOp;

#define R(pin, req, method, scope) {pin ".v1", req, method, scope}
static const DscRoute routes[] = {
    [PARSE_COUNT] = R("S92.parse.count", "parse.count", "exhaustive_labelled_binary_trees", "number of ordered derivations"),
    [PARSE_INSIDE] = R("S92.parse.inside", "parse.inside", "enumerated_derivation_products", "sum of derivation weights"),
    [PARSE_FEASIBLE] = R("S92.parse.feasible", "parse.feasible", "preorder_tree_search", "existence of a derivation"),
    [PARSE_MINIMUM] = R("S92.parse.minimum", "parse.minimum", "enumerated_derivation_costs", "minimum derivation cost"),
    [PARSE_TRACE] = R("S92.parse.traceback", "parse.traceback", "enumerated_minimum_tree_recovery", "one optimal preorder production vector"),
    [PARSE_GRADIENT] = R("S92.parse.gradient", "parse.gradient", "enumerated_marked_node_products", "one partial derivative per production"),
    [TREE_WEIGHT] = R("S93.tree.weight", "tree.weight", "exhaustive_state_labelled_runs", "sum of signed run weights"),
    [TREE_BEST] = R("S93.tree.best", "tree.best", "exhaustive_run_maximization", "maximum signed run weight"),
    [TREE_WITNESS] = R("S93.tree.witness", "tree.witness", "exhaustive_maximizing_run_recovery", "one maximizing run in input order"),
};
#undef R

enum { MAX_WORD = 7, RULES = 5, AUTOMATON_CELLS = 17, MAX_NODES = 2 * MAX_WORD - 1 };
typedef struct {
    size_t n, nodes;
    int64_t weights[RULES], word[MAX_WORD], coefficients[AUTOMATON_CELLS], tree[MAX_NODES];
    size_t children[MAX_NODES][2];
} Fixture;

static size_t popcount(size_t value)
{
    size_t count = 0;
    for (; value; value &= value - 1)
        ++count;
    return count;
}

static bool preorder(size_t count, size_t shape, int64_t *positions)
{
    size_t slots = 1, leaves = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!slots)
            return false;
        if ((shape >> i) & 1u) {
            ++slots;
            positions[i] = -1;
        } else {
            --slots;
            positions[i] = (int64_t)leaves++;
        }
    }
    return slots == 0;
}

static void grammar_rows(const Fixture *f, size_t choices, const int64_t *positions, int64_t *productions)
{
    for (size_t i = 0; i < f->nodes; ++i) {
        if (positions[i] < 0)
            productions[i] = 0;
        else {
            const size_t leaf = (size_t)positions[i];
            productions[i] = 1 + 2 * f->word[leaf] + (int64_t)((choices >> leaf) & 1u);
        }
    }
}

static int64_t score_parse(const Fixture *f, const int64_t *rows, bool additive)
{
    int64_t score = additive ? 0 : 1;
    for (size_t i = 0; i < f->nodes; ++i)
        if (additive)
            score += f->weights[rows[i]];
        else
            score *= f->weights[rows[i]];
    return score;
}

static void derivative(const Fixture *f, const int64_t *rows, int64_t *out)
{
    int64_t prefix[MAX_NODES + 1];
    prefix[0] = 1;
    for (size_t i = 0; i < f->nodes; ++i)
        prefix[i + 1] = prefix[i] * f->weights[rows[i]];
    int64_t suffix = 1;
    for (size_t i = f->nodes; i-- > 0;) {
        out[rows[i]] += prefix[i] * suffix;
        suffix *= f->weights[rows[i]];
    }
}

static void enumerate_derivations(const Fixture *f, ParseOp op, int64_t *out)
{
    int64_t positions[MAX_NODES];
    int64_t best = INT64_MAX;
    if (op == PARSE_GRADIENT)
        memset(out, 0, RULES * sizeof *out);
    else
        out[0] = 0;
    for (size_t shape = 0; shape < ((size_t)1 << f->nodes); ++shape) {
        if (popcount(shape) != f->n - 1 || !preorder(f->nodes, shape, positions))
            continue;
        if (op == PARSE_FEASIBLE) {
            out[0] = 1;
            return;
        }
        if (op == PARSE_COUNT) {
            for (size_t choice = 0; choice < ((size_t)1 << f->n); ++choice)
                ++out[0];
            continue;
        }
        int64_t rows[MAX_NODES];
        for (size_t choice = 0; choice < ((size_t)1 << f->n); ++choice) {
            grammar_rows(f, choice, positions, rows);
            switch (op) {
            case PARSE_INSIDE:
                out[0] += score_parse(f, rows, false);
                break;
            case PARSE_MINIMUM:
            case PARSE_TRACE: {
                const int64_t cost = score_parse(f, rows, true);
                if (cost < best) {
                    best = cost;
                    if (op == PARSE_TRACE)
                        memcpy(out, rows, f->nodes * sizeof *rows);
                }
                break;
            }
            case PARSE_GRADIENT:
                derivative(f, rows, out);
                break;
            default:
                break;
            }
        }
    }
    if (op == PARSE_MINIMUM)
        out[0] = best;
}

static size_t state(size_t assignment, size_t i)
{
    return (assignment >> i) & 1u;
}

static int64_t score_run(const Fixture *f, size_t assignment)
{
    int64_t result = f->coefficients[state(assignment, f->nodes - 1)];
    for (size_t i = 0; i < f->nodes; ++i) {
        size_t index = state(assignment, i);
        if (f->tree[i] == 2) {
            const size_t left = state(assignment, f->children[i][0]), right = state(assignment, f->children[i][1]);
            index += 9 + 4 * left + 2 * right;
        } else {
            index += 3 + 3 * (size_t)f->tree[i];
        }
        result *= f->coefficients[index];
    }
    return result;
}

static void enumerate_runs(const Fixture *f, ParseOp op, int64_t *out)
{
    int64_t best = INT64_MIN, total = 0;
    size_t chosen = 0;
    for (size_t assignment = 0; assignment < ((size_t)1 << f->nodes); ++assignment) {
        const int64_t score = score_run(f, assignment);
        if (op == TREE_WEIGHT)
            total += score;
        else if (score > best) {
            best = score;
            chosen = assignment;
        }
    }
    if (op == TREE_WITNESS)
        for (size_t i = 0; i < f->nodes; ++i)
            out[i] = (int64_t)state(chosen, i);
    else
        out[0] = op == TREE_WEIGHT ? total : best;
}

static void reference(const void *input, size_t op, int64_t *out)
{
    const Fixture *f = input;
    if (op <= PARSE_GRADIENT)
        enumerate_derivations(f, (ParseOp)op, out);
    else
        enumerate_runs(f, (ParseOp)op, out);
}

static void fixture(Fixture *f, ParseOp op, size_t scale)
{
    if (op <= PARSE_GRADIENT) {
        f->n = 3 + 2 * scale;
        f->nodes = 2 * f->n - 1;
        f->weights[0] = 2;
        f->weights[1] = -2;
        f->weights[2] = 3;
        f->weights[3] = 0;
        f->weights[4] = 1 + (int64_t)scale;
        for (size_t i = 0; i < f->n; ++i)
            f->word[i] = (int64_t)((i + i / 2 + scale) % 2);
    } else {
        f->n = 2 + 2 * scale;
        f->nodes = 2 * f->n - 1;
        for (size_t i = 0; i < AUTOMATON_CELLS; ++i)
            f->coefficients[i] = (int64_t)((i * i + (scale + 1) * i + 1) % 13) - 6;
        f->coefficients[2] = f->coefficients[5] = 0;
        f->coefficients[8] = 2;
        f->tree[0] = (int64_t)(scale % 2);
        for (size_t i = 1; i < f->n; ++i) {
            const size_t leaf = 2 * i - 1;
            f->tree[leaf] = (int64_t)((i + scale) % 2);
            f->tree[leaf + 1] = 2;
            f->children[leaf + 1][0] = leaf - 1;
            f->children[leaf + 1][1] = leaf;
        }
    }
}

static MeshValue *import_grammar(MeshContext *ctx, const Fixture *f)
{
    int64_t rows[5 * RULES] = {0};
    for (size_t i = 0; i < RULES; ++i) {
        rows[5 * i + 1] = i ? 1 : 2;
        rows[5 * i + 2] = i > 2;
        rows[5 * i + 4] = f->weights[i];
    }
    return dsc_import_q_vector(ctx, rows, 5 * RULES);
}

static bool valid_trace(const Fixture *f, const int64_t *rows)
{
    size_t slots = 1, leaf = 0;
    for (size_t i = 0; i < f->nodes; ++i) {
        const int64_t production = rows[i];
        if (!slots || production < 0 || production >= RULES)
            return false;
        if (!production) {
            ++slots;
        } else {
            if (leaf >= f->n || (production - 1) / 2 != f->word[leaf++])
                return false;
            --slots;
        }
    }
    return slots == 0 && leaf == f->n;
}

static void verify(MeshContext *ctx, const MeshValue *out, const Fixture *f,
                   ParseOp op, const int64_t *expected, size_t count)
{
    if (op == PARSE_GRADIENT || op == PARSE_TRACE || op == TREE_WITNESS) {
        int64_t actual[DSC_MAX_ANSWER];
        dsc_read_vector(ctx, out, actual, count);
        if (op == PARSE_GRADIENT) {
            dsc_require(!memcmp(actual, expected, count * sizeof *actual), "wrong grammar gradient");
        } else if (op == PARSE_TRACE) {
            dsc_require(valid_trace(f, actual) && score_parse(f, actual, true) == score_parse(f, expected, true),
                        "traceback does not attain minimum");
        } else {
            size_t assignment = 0, optimum = 0;
            for (size_t i = 0; i < f->nodes; ++i) {
                dsc_require(actual[i] == 0 || actual[i] == 1, "invalid state");
                assignment |= (size_t)actual[i] << i;
                optimum |= (size_t)expected[i] << i;
            }
            dsc_require(score_run(f, assignment) == score_run(f, optimum), "witness does not attain optimum");
        }
    } else {
        dsc_integer(ctx, out, expected[0]);
    }
}

static void run(ParseOp op, size_t scale)
{
    Fixture f = {0};
    fixture(&f, op, scale);
    dsc_require(f.nodes <= MAX_NODES, "oversized tree");
    MeshContext *ctx = dsc_context();
    const bool grammar = op <= PARSE_GRADIENT;
    MeshValue *left = grammar ? import_grammar(ctx, &f) :
        dsc_import_q_vector(ctx, f.coefficients, AUTOMATON_CELLS);
    MeshValue *right = grammar ? dsc_import_q_vector(ctx, f.word, f.n) :
        dsc_import_q_vector(ctx, f.tree, f.nodes);
    const MeshAttr attr = grammar ? dsc_u64("nonterminals", 1) : dsc_u64("states", 2);
    const size_t count = op == PARSE_GRADIENT ? RULES : op == PARSE_TRACE || op == TREE_WITNESS ? f.nodes : 1;
    const size_t buffers = op == PARSE_COUNT || op == PARSE_FEASIBLE ? 1 : 2;
    size_t scratch = grammar ? buffers * f.nodes * sizeof(int64_t) : 0;
    if (op == PARSE_GRADIENT)
        scratch += (f.nodes + 1) * sizeof(int64_t);
    dsc_require(count <= DSC_MAX_ANSWER, "oversized reference result");
    int64_t expected[DSC_MAX_ANSWER];
    reference(&f, op, expected);
    const MeshValue *args[] = {left, right};
    MeshValue *out = dsc_measure(ctx, &routes[op], scale, &attr, 1, args, 2);
    verify(ctx, out, &f, op, expected, count);
    dsc_report(&routes[op], scale, grammar ? "word_length" : "tree_nodes", grammar ? f.n : f.nodes,
               reference, &f, op, expected, count, scratch);
    mesh_value_release(out);
    mesh_value_release(right);
    mesh_value_release(left);
    dsc_ok(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t op = 0; op < sizeof routes / sizeof *routes; ++op)
        if (dsc_selected(&routes[op]))
            for (size_t scale = 0; scale < sizeof dsc_scales / sizeof *dsc_scales; ++scale)
                run((ParseOp)op, scale);
    return 0;
}
