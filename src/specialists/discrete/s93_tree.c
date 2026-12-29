/* S93. Explicit ranked trees in postorder. Each symbol owns one dense
 * tensor with the parent state as the fastest varying index. */
#include "specialists/linear/dense_q.h"

#include <string.h>

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S93", "S93.tree.weight.v1", "tree.weight", 2, {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_Q, MESH_PRECISION_EXACT, &mesh_tree_module, false},
    {"S93", "S93.tree.best.v1", "tree.best", 2, {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_Q, MESH_PRECISION_EXACT, &mesh_tree_module, false},
    {"S93", "S93.tree.witness.v1", "tree.witness", 2, {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_tree_module, false}
};

typedef struct {
    size_t rank, count;
    const MeshNum *weights;
} Symbol;

typedef struct {
    const Symbol *symbol;
    size_t last, previous, choice;
} Node;

typedef struct {
    MeshNum value;
    size_t tuple, mask;
} Candidate;

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshAttr *states = mesh_native_attr(req, "states", MESH_ATTR_U64);
    if (!states || req->attr_count != 1 || !states->as.u64 || states->as.u64 > SIZE_MAX)
        return MESH_INVALID;
    if (inputs[0]->info.domain != Q || inputs[1]->info.domain != Q)
        return MESH_UNSUPPORTED;
    const size_t s = (size_t)states->as.u64, m = inputs[0]->layout[MESH_VECTOR_LENGTH];
    const size_t n = inputs[1]->layout[MESH_VECTOR_LENGTH];
    if (!n || s > m / 2 || m == 2 * s)
        return MESH_INVALID;
    const bool extrema = route != routes && s > 1;

    /* Ranks are data, so admit against the largest tensor that fits.
     * For a valid traversal the sum of ranks is n-1. The secant of
     * s^(r+1) from zero to the largest possible rank bounds the sum
     * of tensor sizes, including repeated occurrences of one symbol. */
    size_t peak = s, rank = 0;
    while (s > 1 && rank < n - 1 && peak <= (m - s - 1) / s) {
        peak *= s;
        ++rank;
    }
    size_t visits, cells, extra, steps, bits, total;
    if (!mesh_api_mul_size(n, s, &cells) || !mesh_api_add_size(cells, s, &total) ||
        !mesh_api_mul_size(n - 1, peak - s, &extra) ||
        !mesh_api_add_size(total, rank ? extra / rank : 0, &total) ||
        !mesh_api_mul_size(n, peak, &visits) ||
        !mesh_api_add_size(visits, total, &steps) ||
        !mesh_api_mul_size(steps, extrema ? 16 : 3, &steps) ||
        !mesh_api_add_size(steps, m, &steps) ||
        !mesh_api_add_size(cells, 1, &cells) ||
        !mesh_api_mul_size(cells, extrema ? 2 : 1, &cells))
        return MESH_RANGE;

    /* In a common denominator take all tensor denominators once per
     * occurrence, plus the final vector's. A summand substitutes one
     * numerator per occurrence. At most s^n terms share this scale. */
    if (!mesh_api_mul_size(extrema ? n + 1 : total, inputs[0]->info.coefficient_bits_upper, &bits) ||
        !mesh_api_mul_size(extrema ? 0 : n, mesh_api_ceil_log2(s), &extra) ||
        !mesh_api_add_size(bits, extra + 1, &bits))
        return MESH_RANGE;
    MeshApiStatus status = MESH_OK;
    if (route->output == MESH_KIND_NUM_VECTOR)
        status = mesh_vector_metadata(Q, n, mesh_api_ceil_log2(s) + 1, out);
    else
        *out = mesh_native_scalar_metadata(Q, bits);
    if (status == MESH_OK)
        status = dense_bound(out, bits, steps, cells, bound);
    if (status != MESH_OK)
        return status;
    if (!mesh_api_mul_size(m, sizeof(Symbol), &extra) ||
        !mesh_api_add_size(bound->live_bytes, extra, &bound->live_bytes) ||
        !mesh_api_mul_size(n + 1, sizeof(Node), &extra) ||
        !mesh_api_add_size(bound->live_bytes, extra, &bound->live_bytes) ||
        !mesh_api_mul_size(cells, sizeof(Candidate) - sizeof(MeshNum), &extra) ||
        !mesh_api_add_size(bound->live_bytes, extra, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static bool index_value(const MeshNum *x, size_t *result)
{
    int64_t value;
    if (mesh_num_get_i64(Q, x, &value) != MESH_OK || value < 0 || (uint64_t)value > SIZE_MAX)
        return false;
    *result = (size_t)value;
    return true;
}

static MeshApiStatus parse(const MeshNum *data, size_t m, const MeshNum *tree, size_t n,
                           size_t s, Symbol *symbols, Node *nodes)
{
    size_t count = 0;
    for (size_t i = s; i < m;) {
        size_t rank, length = s;
        if (!index_value(data + i++, &rank))
            return MESH_INVALID;
        if (s > 1)
            for (size_t j = 0; j < rank; ++j) {
                if (length > (m - i) / s)
                    return MESH_INVALID;
                length *= s;
            }
        if (length > m - i)
            return MESH_INVALID;
        symbols[count++] = (Symbol){rank, length, data + i};
        i += length;
    }

    /* Each stack link becomes a sibling link when a parent pops its
     * children. Validate the entire tree before doing arithmetic. */
    size_t top = SIZE_MAX;
    for (size_t i = 0; i < n; ++i) {
        size_t id;
        if (!index_value(tree + i, &id) || id >= count)
            return MESH_INVALID;
        const Symbol *symbol = symbols + id;
        nodes[i] = (Node){symbol, top, 0, 0};
        for (size_t j = 0; j < symbol->rank; ++j) {
            if (top == SIZE_MAX)
                return MESH_INVALID;
            top = nodes[top].previous;
        }
        nodes[i].previous = top;
        top = i;
    }
    if (nodes[top].previous != SIZE_MAX)
        return MESH_INVALID;
    /* An extra unary contraction applies final weights to the root. */
    symbols[count] = (Symbol){1, s, data};
    nodes[n] = (Node){symbols + count, top, SIZE_MAX, 0};
    return MESH_OK;
}

static void clear_pair(MeshContext *ctx, Candidate *pair)
{
    mesh_num_clear(ctx, &pair[0].value);
    mesh_num_clear(ctx, &pair[1].value);
}

/* Endpoint zero maximizes, endpoint one minimizes. The first attaining
 * assignment wins ties. A single endpoint instead sums all candidates. */
static MeshApiStatus collect(MeshContext *ctx, Candidate *dest, size_t width, bool first,
                             const MeshNum *value, size_t tuple, size_t mask)
{
    for (size_t i = 0; i < width; ++i) {
        int cmp;
        MeshApiStatus status = MESH_OK;
        if (width == 2 && !first) {
            status = mesh_num_compare(ctx, Q, value, &dest[i].value, &cmp);
            if (status != MESH_OK)
                return status;
            if (i ? cmp >= 0 : cmp <= 0)
                continue;
        }
        MeshNum next = {0};
        status = width == 1 && !first ? mesh_num_add(ctx, Q, value, &dest[i].value, &next)
                                     : mesh_num_copy(ctx, value, &next);
        if (status != MESH_OK)
            return status;
        mesh_num_clear(ctx, &dest[i].value);
        dest[i] = (Candidate){next, tuple, mask};
    }
    return MESH_OK;
}

/* The extremes of a product of independent finite sets occur at their
 * endpoints. Save the selected child endpoints in a bit mask. With two
 * or more states the explicit tensor length already exceeds 2^rank. */
static MeshApiStatus extend(MeshContext *ctx, Candidate *pair, const Candidate *child,
                            size_t width, size_t position)
{
    Candidate next[2] = {0};
    MeshApiStatus status = MESH_OK;
    for (size_t i = 0; i < width && status == MESH_OK; ++i)
        for (size_t j = 0; j < width && status == MESH_OK; ++j) {
            MeshNum value = {0};
            status = mesh_num_mul(ctx, Q, &pair[i].value, &child[j].value, &value);
            if (status == MESH_OK)
                status = collect(ctx, next, width, !i && !j, &value, 0,
                                 pair[i].mask | (j ? j << position : 0));
            mesh_num_clear(ctx, &value);
        }
    clear_pair(ctx, pair);
    pair[0] = next[0];
    pair[1] = next[1];
    return status;
}

static MeshApiStatus contract(MeshContext *ctx, Node *nodes, size_t n, size_t s,
                              size_t width, Candidate *messages)
{
    for (size_t i = 0; i <= n; ++i) {
        const Symbol *symbol = nodes[i].symbol;
        const size_t parents = i == n ? 1 : s;
        for (size_t k = 0; k < symbol->count; ++k) {
            Candidate pair[2] = {0};
            MeshApiStatus status = collect(ctx, pair, width, true, symbol->weights + k, 0, 0);
            size_t child = nodes[i].last, tuple = k / parents;
            for (size_t j = 0; j < symbol->rank && status == MESH_OK; ++j) {
                const Candidate *p = messages + width * (child * s + tuple % s);
                status = extend(ctx, pair, p, width, j);
                tuple /= s;
                child = nodes[child].previous;
            }
            Candidate *dest = messages + width * (i * s + k % parents);
            for (size_t e = 0; e < width && status == MESH_OK; ++e)
                status = collect(ctx, dest, width, k < parents && !e, &pair[e].value,
                                 k / parents, pair[e].mask);
            clear_pair(ctx, pair);
            if (status != MESH_OK)
                return status;
        }
    }
    return MESH_OK;
}

static MeshApiStatus witness(MeshContext *ctx, const MeshMetadata *meta, Node *nodes,
                             size_t n, size_t s, size_t width, const Candidate *messages,
                             MeshValue **out)
{
    uint64_t *ids;
    MeshNum *entries;
    MeshApiStatus status = mesh_vector_new(ctx, meta, out, &ids, &entries);
    for (size_t i = n + 1; i-- > 0 && status == MESH_OK;) {
        const Candidate *p = messages + i * s * width + nodes[i].choice;
        size_t tuple = p->tuple, mask = p->mask, child = nodes[i].last;
        for (size_t j = 0; j < nodes[i].symbol->rank; ++j) {
            nodes[child].choice = (tuple % s) * width + (mask & 1);
            tuple /= s;
            mask >>= 1;
            child = nodes[child].previous;
        }
        if (i < n) {
            ids[i] = i;
            status = mesh_num_u64(ctx, Q, nodes[i].choice / width, entries + i);
        }
    }
    if (status == MESH_OK)
        dense_measure(*out, entries, n);
    return status;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *in[] = {&inputs[0]->meta, &inputs[1]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus status = probe(route, in, req, &meta, &bound);
    if (status == MESH_OK)
        status = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (status != MESH_OK)
        return status;
    const size_t s = (size_t)req->attrs[0].as.u64, m = in[0]->layout[MESH_VECTOR_LENGTH];
    const size_t n = in[1]->layout[MESH_VECTOR_LENGTH];
    const size_t width = route != routes && s > 1 ? 2 : 1;
    const size_t cells = width * (n * s + 1);
    const MeshNum *data = NULL, *tree = NULL;
    status = mesh_api_charge(ctx, m + n + cells);
    if (status == MESH_OK)
        status = dense_entries(inputs[0], &data);
    if (status == MESH_OK)
        status = dense_entries(inputs[1], &tree);
    void *a = NULL, *b = NULL, *c = NULL;
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, m * sizeof(Symbol), &a);
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, (n + 1) * sizeof(Node), &b);
    if (status == MESH_OK)
        status = parse(data, m, tree, n, s, a, b);
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, cells * sizeof(Candidate), &c);
    Candidate *messages = c;
    MeshValue *result = NULL;
    if (status == MESH_OK) {
        memset(messages, 0, cells * sizeof(Candidate));
        status = contract(ctx, b, n, s, width, messages);
        if (status == MESH_OK && meta.kind == MESH_KIND_NUM_VECTOR)
            status = witness(ctx, &meta, b, n, s, width, messages, &result);
        else if (status == MESH_OK)
            status = mesh_native_number(ctx, Q, &messages[cells - width].value, &result);
        for (size_t i = 0; i < cells; ++i)
            mesh_num_clear(ctx, &messages[i].value);
    }
    mesh_api_free(ctx, c, cells * sizeof(Candidate));
    mesh_api_free(ctx, b, (n + 1) * sizeof(Node));
    mesh_api_free(ctx, a, m * sizeof(Symbol));
    if (status == MESH_OK)
        *out = result;
    else
        mesh_value_release(result);
    return status;
}

const MeshNativeModule mesh_tree_module = {routes, 3, NULL, probe, run, NULL, NULL, NULL, NULL};
