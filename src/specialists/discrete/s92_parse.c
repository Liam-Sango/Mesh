/* S92. Every binary edge connects a span to two strictly shorter spans.
 * Revisit these edges in reverse length order for production derivatives. */
#include "specialists/linear/dense_q.h"
#include <string.h>

#define Q MESH_DOMAIN_Q
#define ROUTE(NAME, OUTPUT) \
    {"S92", "S92.parse." #NAME ".v1", "parse." #NAME, 2, \
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_##OUTPUT, \
     MESH_PRECISION_EXACT, &mesh_parse_module, false}

static const MeshBuiltinRoute routes[] = {
    ROUTE(count, NUM_Q), ROUTE(inside, NUM_Q), ROUTE(feasible, NUM_Q),
    ROUTE(minimum, NUM_Q), ROUTE(traceback, NUM_VECTOR), ROUTE(gradient, NUM_VECTOR)
};
#undef ROUTE

typedef enum { COUNT, SUM, FEASIBLE, MINIMUM, TRACE, GRADIENT } Mode;

typedef struct {
    size_t lhs, x, y;
    bool terminal;
    const MeshNum *weight;
} Rule;

typedef struct Cell {
    MeshNum value, outside;
    size_t choice; /* One-based production index. Zero means unreachable. */
    struct Cell *left, *right;
} Cell;

typedef struct {
    Mode mode;
    size_t n, symbols, rows, cells, bytes, steps;
} Plan;

static MeshApiStatus plan_parse(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                                const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound,
                                Plan *plan)
{
    const MeshAttr *attr = mesh_native_attr(req, "nonterminals", MESH_ATTR_U64);
    if (!attr || req->attr_count != 1 || !attr->as.u64 || attr->as.u64 > SIZE_MAX)
        return MESH_INVALID;
    if (inputs[0]->info.domain != Q || inputs[1]->info.domain != Q)
        return MESH_UNSUPPORTED;
    const size_t length = inputs[0]->layout[MESH_VECTOR_LENGTH], n = inputs[1]->layout[MESH_VECTOR_LENGTH];
    if (!n || !length || length % 5)
        return MESH_INVALID;
    Mode mode = COUNT;
    for (size_t i = 0; i < sizeof routes / sizeof *routes; ++i)
        if (!strcmp(route->operation_id, routes[i].operation_id))
            mode = (Mode)i;
    const size_t p = length / 5, m = (size_t)attr->as.u64;
    size_t square, cube, cells, bytes, extra, steps, visits, scratch;
    if (!mesh_api_mul_size(n, n, &square) || !mesh_api_mul_size(square, n, &cube) ||
        !mesh_api_mul_size(square, m, &cells) ||
        !mesh_api_mul_size(cells, sizeof(Cell), &bytes) ||
        !mesh_api_mul_size(p, sizeof(Rule), &extra) ||
        !mesh_api_add_size(bytes, extra, &bytes) ||
        !mesh_api_mul_size(n, sizeof(Cell *), &extra) ||
        !mesh_api_add_size(bytes, extra, &bytes) ||
        !mesh_api_mul_size(cells, 2, &scratch) ||
        /* n lexical visits plus binomial(n+1,3) possible splits per row. */
        !mesh_api_mul_size(n + (cube - n) / 6, p, &visits) ||
        !mesh_api_mul_size(visits, mode == GRADIENT ? 16 : 6, &steps) ||
        !mesh_api_mul_size(length + n, 3, &extra) ||
        !mesh_api_add_size(steps, extra, &steps) ||
        !mesh_api_add_size(steps, scratch, &steps))
        return MESH_RANGE;

    /* A preorder sequence of rows determines the tree. A marked node
     * also specifies a derivative term. Clear each factor using the
     * product of all p denominators. This covers partial sums and
     * contexts (one hole), including zero and negative weights. */
    const size_t nodes = 2 * n - 1, index_bits = mesh_api_ceil_log2(p) + 1;
    size_t bits = 1, factor = 0;
    if (mode != COUNT && mode != FEASIBLE &&
        !mesh_api_mul_size(p, inputs[0]->info.coefficient_bits_upper, &factor))
        return MESH_RANGE;
    if (mode != FEASIBLE &&
        (!mesh_api_add_size(factor, index_bits, &bits) ||
         !mesh_api_mul_size(bits, nodes, &bits) ||
         !mesh_api_add_size(bits, mesh_api_ceil_log2(nodes) + 2, &bits)))
        return MESH_RANGE;
    MeshApiStatus s = MESH_OK;
    if (mode == GRADIENT || mode == TRACE)
        s = mesh_vector_metadata(Q, mode == TRACE ? nodes : p, mode == TRACE ? index_bits : bits, out);
    else
        *out = mesh_native_scalar_metadata(Q, bits);
    if (s == MESH_OK)
        s = dense_bound(out, bits, steps, scratch, bound);
    if (s != MESH_OK)
        return s;
    if (!mesh_api_add_size(bound->live_bytes, bytes - scratch * sizeof(MeshNum), &bound->live_bytes))
        return MESH_RANGE;
    *plan = (Plan){mode, n, m, p, cells, bytes, steps};
    return MESH_OK;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    Plan plan;
    return plan_parse(route, inputs, req, out, bound, &plan);
}

static bool symbol(const MeshNum *x, size_t *id)
{
    int64_t i;
    if (mesh_num_get_i64(Q, x, &i) != MESH_OK || i < 0 || (uint64_t)i > SIZE_MAX)
        return false;
    *id = (size_t)i;
    return true;
}

static MeshApiStatus decode(MeshContext *ctx, const Plan *plan, const MeshNum *data, const MeshNum *word, Rule *rules)
{
    for (size_t i = 0; i < plan->n; ++i) {
        MeshApiStatus s = dense_visit(ctx, 1);
        if (s != MESH_OK)
            return s;
        size_t token;
        if (!symbol(word + i, &token))
            return MESH_INVALID;
    }
    for (size_t i = 0; i < plan->rows; ++i, data += 5) {
        MeshApiStatus s = dense_visit(ctx, 1);
        if (s != MESH_OK)
            return s;
        size_t arity;
        Rule *r = rules + i;
        if (!symbol(data, &r->lhs) || r->lhs >= plan->symbols ||
            !symbol(data + 1, &arity) || (arity != 1 && arity != 2) ||
            !symbol(data + 2, &r->x) || !symbol(data + 3, &r->y) ||
            (arity == 1 ? r->y != 0 : r->x >= plan->symbols || r->y >= plan->symbols))
            return MESH_INVALID;
        r->terminal = arity == 1;
        r->weight = data + 4;
    }
    return MESH_OK;
}

static MeshApiStatus accumulate(MeshContext *ctx, MeshNum *sum, const MeshNum *term)
{
    MeshNum next = {0};
    MeshApiStatus s = mesh_num_add(ctx, Q, sum, term, &next);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, sum);
        *sum = next;
    }
    return s;
}

static MeshApiStatus inside(MeshContext *ctx, Mode mode, Cell *parent, Cell *left, Cell *right,
                            const MeshNum *weight, size_t choice)
{
    if (mode == FEASIBLE) {
        parent->choice = choice;
        return MESH_OK;
    }
    const bool best = mode == MINIMUM || mode == TRACE;
    MeshNum children = {0}, term = {0};
    MeshApiStatus s;
    if (!left)
        s = mode == COUNT ? mesh_num_u64(ctx, Q, 1, &term) : mesh_num_copy(ctx, weight, &term);
    else if (best) {
        s = mesh_num_add(ctx, Q, &left->value, &right->value, &children);
        if (s == MESH_OK)
            s = mesh_num_add(ctx, Q, &children, weight, &term);
    } else if (mode == COUNT)
        s = mesh_num_mul(ctx, Q, &left->value, &right->value, &term);
    else {
        s = mesh_num_mul(ctx, Q, &left->value, &right->value, &children);
        if (s == MESH_OK)
            s = mesh_num_mul(ctx, Q, &children, weight, &term);
    }
    mesh_num_clear(ctx, &children);
    if (s != MESH_OK)
        return s;
    int cmp = -1;
    if (best && parent->choice)
        s = mesh_num_compare(ctx, Q, &term, &parent->value, &cmp);
    if (!best && parent->choice)
        s = accumulate(ctx, &parent->value, &term);
    else if (s == MESH_OK && cmp < 0) {
        mesh_num_clear(ctx, &parent->value);
        parent->value = term;
        parent->choice = choice;
        parent->left = left;
        parent->right = right;
        return MESH_OK;
    }
    mesh_num_clear(ctx, &term);
    return s;
}

static MeshApiStatus outside(MeshContext *ctx, const Cell *parent, Cell *left, Cell *right,
                             const MeshNum *weight, MeshNum *derivative)
{
    const MeshNum *adj = &parent->outside;
    if (!left)
        return accumulate(ctx, derivative, adj);
    MeshNum product = {0}, scaled = {0};
    MeshApiStatus s = mesh_num_mul(ctx, Q, &left->value, &right->value, &product);
    if (s == MESH_OK)
        s = dense_dot(ctx, 1, adj, 1, &product, 1, derivative);
    if (s == MESH_OK)
        s = mesh_num_mul(ctx, Q, adj, weight, &scaled);
    if (s == MESH_OK)
        s = dense_dot(ctx, 1, &scaled, 1, &right->value, 1, &left->outside);
    if (s == MESH_OK)
        s = dense_dot(ctx, 1, &scaled, 1, &left->value, 1, &right->outside);
    mesh_num_clear(ctx, &scaled);
    mesh_num_clear(ctx, &product);
    return s;
}

/* Reuse the same edge enumeration for both sweeps. Skip only structurally
 * impossible children. In particular an inside value of zero can cancel. */
static MeshApiStatus sweep(MeshContext *ctx, const Plan *plan, const Rule *rules,
                           const MeshNum *word, Cell *chart, MeshNum *gradient)
{
    const size_t n = plan->n, m = plan->symbols;
    for (size_t pass = 0; pass < n; ++pass) {
        MeshApiStatus visit = dense_visit(ctx, 2);
        if (visit != MESH_OK)
            return visit;
        const size_t len = gradient ? n - pass : pass + 1;
        for (size_t i = 0; i <= n - len; ++i) {
            visit = dense_visit(ctx, 2);
            if (visit != MESH_OK)
                return visit;
            size_t token = 0;
            if (len == 1 && !symbol(word + i, &token))
                return MESH_INVALID;
            for (size_t j = 0; j < plan->rows; ++j) {
                visit = dense_visit(ctx, 3);
                if (visit != MESH_OK)
                    return visit;
                const Rule *r = rules + j;
                if (r->terminal != (len == 1))
                    continue;
                if (r->terminal) {
                    visit = dense_visit(ctx, 1);
                    if (visit != MESH_OK)
                        return visit;
                    if (r->x != token)
                        continue;
                }
                Cell *parent = chart + ((len - 1) * n + i) * m + r->lhs;
                for (size_t k = r->terminal ? 0 : 1; k < len; ++k) {
                    visit = dense_visit(ctx, 2);
                    if (visit != MESH_OK)
                        return visit;
                    Cell *left = NULL, *right = NULL;
                    if (k) {
                        left = chart + ((k - 1) * n + i) * m + r->x;
                        right = chart + ((len - k - 1) * n + i + k) * m + r->y;
                        if (!left->choice || !right->choice)
                            continue;
                    }
                    MeshApiStatus s = gradient
                        ? outside(ctx, parent, left, right, r->weight, gradient + j)
                        : inside(ctx, plan->mode, parent, left, right, r->weight, j + 1);
                    if (s != MESH_OK)
                        return s;
                }
            }
        }
    }
    return MESH_OK;
}

static MeshApiStatus traceback(MeshContext *ctx, Cell *root, Cell **stack, MeshNum *output)
{
    /* Pending subtrees cover disjoint nonempty spans, so n slots suffice. */
    size_t top = 0;
    stack[top++] = root;
    while (top) {
        MeshApiStatus visit = dense_visit(ctx, 1);
        if (visit != MESH_OK)
            return visit;
        const Cell *cell = stack[--top];
        MeshApiStatus s = mesh_num_u64(ctx, Q, cell->choice - 1, output++);
        if (s != MESH_OK)
            return s;
        if (cell->left) {
            stack[top++] = cell->right;
            stack[top++] = cell->left;
        }
    }
    return MESH_OK;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *in[] = {&inputs[0]->meta, &inputs[1]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    Plan plan;
    const MeshNum *data = NULL, *word = NULL;
    void *storage = NULL;
    MeshApiStatus s = plan_parse(route, in, req, &meta, &bound, &plan);
    if (s == MESH_OK)
        s = mesh_api_admit_phase(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK && !mesh_api_v2(ctx))
        s = mesh_api_charge(ctx, plan.steps);
    if (s == MESH_OK)
        s = dense_entries(inputs[0], &data);
    if (s == MESH_OK)
        s = dense_entries(inputs[1], &word);
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, plan.bytes, &storage);
    if (s != MESH_OK)
        return s;
    /* Prepay one traversal over the chart for both scalar fields on cleanup. */
    s = dense_visit(ctx, mesh_api_byte_work(plan.bytes) + plan.cells);
    if (s != MESH_OK) {
        mesh_api_free(ctx, storage, plan.bytes);
        return s;
    }
    memset(storage, 0, plan.bytes);
    Cell *chart = storage, *root = chart + (plan.n - 1) * plan.n * plan.symbols;
    Rule *rules = (Rule *)(void *)(chart + plan.cells);
    Cell **stack = (Cell **)(void *)(rules + plan.rows);
    mesh_api_work_stage(ctx, "parse decoding");
    s = decode(ctx, &plan, data, word, rules);
    if (s == MESH_OK) {
        mesh_api_work_stage(ctx, "parse inside sweep");
        s = sweep(ctx, &plan, rules, word, chart, NULL);
    }
    if (s == MESH_OK && (plan.mode == MINIMUM || plan.mode == TRACE) && !root->choice)
        s = MESH_GUARANTEE;
    MeshValue *result = NULL;
    if (s == MESH_OK && meta.kind == MESH_KIND_NUM_VECTOR) {
        MeshNum *values;
        uint64_t *ids;
        s = mesh_vector_new(ctx, &meta, &result, &ids, &values);
        if (s == MESH_OK && plan.mode == TRACE)
            s = traceback(ctx, root, stack, values);
        else if (s == MESH_OK) {
            s = mesh_num_u64(ctx, Q, 1, &root->outside);
            if (s == MESH_OK) {
                mesh_api_work_stage(ctx, "parse outside sweep");
                s = sweep(ctx, &plan, rules, word, chart, values);
            }
        }
        if (s == MESH_OK) {
            const size_t count = meta.layout[MESH_VECTOR_LENGTH];
            s = dense_visit(ctx, 3 * count);
            if (s == MESH_OK) {
                for (size_t i = 0; i < count; ++i)
                    ids[i] = i;
                dense_measure(result, values, count);
            }
        }
    } else if (s == MESH_OK) {
        if (plan.mode == FEASIBLE)
            s = mesh_num_u64(ctx, Q, root->choice != 0, &root->value);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, Q, &root->value, &result);
    }
    for (size_t i = 0; i < plan.cells; ++i) {
        mesh_num_clear(ctx, &chart[i].value);
        mesh_num_clear(ctx, &chart[i].outside);
    }
    mesh_api_free(ctx, storage, plan.bytes);
    if (s == MESH_OK)
        *out = result;
    else
        mesh_value_release(result);
    return s;
}

const MeshNativeModule mesh_parse_module = {
    routes, sizeof routes / sizeof *routes, NULL, probe, run, NULL, NULL, NULL, NULL
};
