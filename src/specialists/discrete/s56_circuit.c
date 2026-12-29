/* S56. Equality guards certify disjoint alternatives even when several
 * values point to the same child. A scope check separately certifies that
 * their tested variable is fresh and that products are decomposable. */
#include "specialists/discrete/circuit.h"
#include <string.h>

#define Q MESH_DOMAIN_Q

MeshApiStatus circuit_metadata(size_t n, size_t nodes, size_t edges, size_t values,
                               size_t bits, MeshMetadata *out)
{
    size_t cells = circuit_add(values, circuit_add(nodes, edges)), heap;
    size_t bytes = circuit_add(sizeof(Circuit), circuit_mul(cells, sizeof(MeshNum)));
    bytes = circuit_add(bytes, circuit_mul(n, sizeof(uint64_t)));
    bytes = circuit_add(bytes, circuit_mul(nodes, sizeof(MeshCircuitNode)));
    size_t indices = circuit_add(circuit_add(n, 1), circuit_add(nodes, edges));
    bytes = circuit_add(bytes, circuit_mul(indices, sizeof(size_t)));
    if (bytes == SIZE_MAX || !mesh_num_heap_bound(Q, bits, circuit_add(1, cells), &heap))
        return MESH_BUDGET;
    *out = mesh_api_metadata(MESH_KIND_CIRCUIT, bytes, n, n);
    out->layout[0] = n;
    out->layout[1] = nodes;
    out->layout[2] = edges;
    out->layout[3] = values;
    out->info.domain = Q;
    out->info.terms_upper = cells;
    out->info.coefficient_bits_upper = bits;
    out->factor_table_bits_upper = bits;
    out->retained_bytes = circuit_add(out->retained_bytes, heap);
    return out->retained_bytes == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

MeshApiStatus circuit_new(MeshContext *ctx, const MeshMetadata *meta, MeshValue **out)
{
    MeshApiStatus s = mesh_native_new(ctx, meta, meta->info.stored_bytes, out);
    if (s != MESH_OK)
        return s;
    Circuit *m = (*out)->data.native.payload;
    m->n = meta->layout[0];
    m->nodes = meta->layout[1];
    m->edges = meta->layout[2];
    m->values = meta->layout[3];
    m->weight = (void *)(m + 1);
    m->mass = m->weight + m->values;
    m->branch = m->mass + m->nodes;
    m->ids = (void *)(m->branch + m->edges);
    m->node = (void *)(m->ids + m->n);
    m->offset = (void *)(m->node + m->nodes);
    m->start = m->offset + m->n + 1;
    m->children = m->start + m->nodes;
    return MESH_OK;
}

static void destroy(MeshValue *v)
{
    Circuit *m = v->data.native.payload;
    if (m) {
        for (size_t i = 0; i < m->values + m->nodes + m->edges; ++i)
            mesh_num_clear(v->context, m->weight + i);
        mesh_num_clear(v->context, &m->total);
    }
}

/* In a partial sum, every monomial uses at most one weight per axis.
 * Lift to a common denominator per axis and bound the number of terms
 * by the domain product. Unit weights need only the assignment bound. */
MeshApiStatus circuit_weights(MeshContext *ctx, size_t n, const uint64_t *ids, const size_t *arity,
                              const MeshNumberInput *src, MeshNum *dst, size_t *bits)
{
    MeshApiStatus s = mesh_api_charge(ctx, circuit_mul(n, n));
    if (s != MESH_OK)
        return s;
    *bits = 1;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < i; ++j)
            if (ids[i] == ids[j])
                return MESH_INVALID;
        MeshDenominatorBound denominator = {.lcm = 1};
        size_t width = 1;
        for (size_t j = 0; j < arity[i]; ++j, ++dst) {
            s = src ? mesh_num_import(ctx, Q, src++, dst) : mesh_num_i64(ctx, Q, 1, dst);
            if (s != MESH_OK)
                return s;
            if (dst->numerator.sign < 0)
                return MESH_INVALID;
            mesh_num_denominator_add(&denominator, dst);
            size_t w = mesh_num_bits(Q, dst);
            if (w > width)
                width = w;
        }
        *bits = circuit_add(*bits, mesh_api_ceil_log2(arity[i]));
        *bits = circuit_add(*bits, mesh_num_denominator_log2(denominator));
        if (width > 1)
            *bits = circuit_add(*bits, width);
    }
    return *bits == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

static MeshApiStatus combine(MeshContext *ctx, MeshNum *a, const MeshNum *b, bool product)
{
    MeshNum result = {0};
    MeshApiStatus s = product ? mesh_num_mul(ctx, Q, a, b, &result)
                              : mesh_num_add(ctx, Q, a, b, &result);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, a);
        *a = result;
    }
    return s;
}

static MeshApiStatus evaluate(MeshContext *ctx, Circuit *m, unsigned char *scope, MeshNum *sum)
{
    MeshApiStatus s = MESH_OK;
    for (size_t i = 0; i < m->nodes; ++i) {
        const MeshCircuitNode d = m->node[i];
        const bool decision = d.op == MESH_CIRCUIT_DECISION;
        unsigned char *here = scope ? scope + i * m->n : NULL;
        if (decision && here)
            here[d.axis] = 1;
        for (size_t j = 0; j < d.count; ++j) {
            const size_t child = d.children[j];
            if (child >= i)
                return MESH_INVALID;
            if (scope) {
                const unsigned char *sub = scope + child * m->n;
                for (size_t a = 0; a < m->n; ++a) {
                    if (sub[a] && (decision ? a == d.axis : here[a] != 0))
                        return MESH_INVALID;
                    here[a] |= sub[a];
                }
            } else if (child != 0) {
                /* S57 generates complete layers. A rejecting edge has
                 * zero mass for every completion, so needs no correction. */
                if (d.axis + 1 == m->n ? child != 1 :
                    (child == 1 || m->node[child].axis != d.axis + 1))
                    return MESH_INVALID;
            }
        }
        MeshNum *mass = m->mass + i;
        if (d.op == MESH_CIRCUIT_TRUE || d.op == MESH_CIRCUIT_AND)
            s = mesh_num_i64(ctx, Q, 1, mass);
        for (size_t j = 0; s == MESH_OK && j < d.count; ++j) {
            const size_t child = d.children[j];
            if (!decision) {
                s = combine(ctx, mass, m->mass + child, true);
                continue;
            }
            MeshNum *branch = m->branch + m->start[i] + j;
            s = mesh_num_mul(ctx, Q, m->mass + child, m->weight + m->offset[d.axis] + j, branch);
            if (scope)
                for (size_t a = 0; s == MESH_OK && a < m->n; ++a)
                    if (here[a] && a != d.axis && !scope[child * m->n + a])
                        s = combine(ctx, branch, sum + a, true);
            if (s == MESH_OK)
                s = combine(ctx, mass, branch, false);
        }
        if (s != MESH_OK)
            return s;
    }
    size_t root = m->nodes - 1;
    s = mesh_num_copy(ctx, m->mass + root, &m->total);
    if (scope)
        for (size_t a = 0; s == MESH_OK && a < m->n; ++a)
            if (!scope[root * m->n + a])
                s = combine(ctx, &m->total, sum + a, true);
    return s;
}

MeshApiStatus circuit_layered(MeshContext *ctx, Circuit *m)
{
    if (m->nodes < 3 || m->node[0].op != MESH_CIRCUIT_FALSE ||
        m->node[1].op != MESH_CIRCUIT_TRUE || m->node[m->nodes - 1].axis)
        return MESH_INVALID;
    for (size_t i = 2; i < m->nodes; ++i) {
        const MeshCircuitNode d = m->node[i];
        if (d.op != MESH_CIRCUIT_DECISION || d.axis >= m->n ||
            d.count != m->offset[d.axis + 1] - m->offset[d.axis])
            return MESH_INVALID;
    }
    return evaluate(ctx, m, NULL, NULL);
}

static MeshApiStatus smooth(MeshContext *ctx, Circuit *m)
{
    size_t bytes = circuit_mul(m->n, circuit_add(sizeof(MeshNum), m->nodes));
    size_t visits = circuit_mul(m->n, circuit_add(m->nodes, circuit_mul(2, m->edges)));
    size_t work = circuit_add(bytes, circuit_mul(8, visits));
    if (work == SIZE_MAX)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_charge(ctx, work);
    void *storage = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, bytes, &storage);
    if (s != MESH_OK)
        return s;
    memset(storage, 0, bytes);
    MeshNum *sum = storage;
    for (size_t a = 0; s == MESH_OK && a < m->n; ++a)
        for (size_t j = m->offset[a]; s == MESH_OK && j < m->offset[a + 1]; ++j)
            s = combine(ctx, sum + a, m->weight + j, false);
    if (s == MESH_OK)
        s = evaluate(ctx, m, (void *)(sum + m->n), sum);
    for (size_t a = 0; a < m->n; ++a)
        mesh_num_clear(ctx, sum + a);
    mesh_api_free(ctx, storage, bytes);
    return s;
}

static MeshApiStatus import_circuit(MeshContext *ctx, const char *format, const void *data,
                                    size_t bytes, MeshValue **out)
{
    if (strcmp(format, "circuit@1"))
        return MESH_UNSUPPORTED;
    const MeshCircuitInput *x = data;
    if (!x || bytes != sizeof *x || !x->axis_count || !x->axis_ids || !x->arities ||
        !x->node_count || !x->nodes)
        return MESH_INVALID;
    size_t n = x->axis_count, nodes = x->node_count, values = 0, edges = 0;
    size_t scan = circuit_mul(16, circuit_add(n, nodes));
    if (scan == SIZE_MAX || n > ctx->config.budget.max_terms || nodes > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_charge(ctx, scan);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < n; ++i) {
        if (!x->arities[i])
            return MESH_INVALID;
        values = circuit_add(values, x->arities[i]);
    }
    for (size_t i = 0; i < nodes; ++i) {
        const MeshCircuitNode d = x->nodes[i];
        if (d.count && !d.children)
            return MESH_INVALID;
        if (d.op == MESH_CIRCUIT_DECISION) {
            if (d.axis >= n || d.count != x->arities[d.axis])
                return MESH_INVALID;
        } else if (d.op != MESH_CIRCUIT_AND &&
                   (d.count || (d.op != MESH_CIRCUIT_TRUE && d.op != MESH_CIRCUIT_FALSE)))
            return MESH_INVALID;
        edges = circuit_add(edges, d.count);
    }
    MeshMetadata meta;
    s = circuit_metadata(n, nodes, edges, values, 1, &meta);
    MeshValue *v = NULL;
    if (s == MESH_OK)
        s = circuit_new(ctx, &meta, &v);
    if (s != MESH_OK)
        return s;
    Circuit *m = v->data.native.payload;
    memcpy(m->ids, x->axis_ids, n * sizeof *m->ids);
    for (size_t i = 0; i < n; ++i)
        m->offset[i + 1] = m->offset[i] + x->arities[i];
    size_t pos = 0;
    for (size_t i = 0; i < nodes; ++i) {
        MeshCircuitNode d = x->nodes[i];
        m->start[i] = pos;
        if (d.count)
            memcpy(m->children + pos, d.children, d.count * sizeof(size_t));
        d.children = m->children + pos;
        m->node[i] = d;
        pos += d.count;
    }
    size_t bits;
    s = circuit_weights(ctx, n, m->ids, x->arities, x->weights, m->weight, &bits);
    if (s == MESH_OK)
        s = smooth(ctx, m);
    if (s == MESH_OK) {
        v->meta.factor_table_bits_upper = bits;
        /* Publish the actual maximum across all stored masses, including
         * branches that might be unreachable from this particular root. */
        bits = mesh_num_bits(Q, &m->total);
        for (size_t i = 0; i < values + nodes + edges; ++i) {
            size_t w = mesh_num_bits(Q, m->weight + i);
            if (w > bits)
                bits = w;
            v->meta.retained_bytes = circuit_add(v->meta.retained_bytes, mesh_num_heap_bytes(m->weight + i));
        }
        v->meta.retained_bytes = circuit_add(v->meta.retained_bytes, mesh_num_heap_bytes(&m->total));
        v->meta.info.coefficient_bits_upper = bits ? bits : 1;
        s = v->meta.retained_bytes == SIZE_MAX ? MESH_BUDGET : mesh_api_check_metadata(ctx, &v->meta);
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

static MeshApiStatus witness(MeshContext *ctx, const Circuit *m, MeshValue **out)
{
    if (!m->total.numerator.sign)
        return MESH_INVALID;
    size_t bytes = m->n * sizeof(uint64_t) + m->nodes;
    void *storage;
    MeshApiStatus s = mesh_api_alloc(ctx, bytes, &storage);
    if (s != MESH_OK)
        return s;
    uint64_t *x = storage;
    unsigned char *seen = (void *)(x + m->n);
    memset(seen, 0, m->nodes);
    /* Default each skipped axis to its first positive literal. */
    for (size_t a = 0; a < m->n; ++a) {
        size_t j = m->offset[a];
        while (!m->weight[j].numerator.sign)
            ++j;
        x[a] = j - m->offset[a];
    }
    seen[m->nodes - 1] = 1;
    for (size_t i = m->nodes; i-- > 0;) {
        if (!seen[i])
            continue;
        const MeshCircuitNode d = m->node[i];
        if (d.op == MESH_CIRCUIT_AND)
            for (size_t j = 0; j < d.count; ++j)
                seen[d.children[j]] = 1;
        if (d.op == MESH_CIRCUIT_DECISION) {
            size_t j = 0;
            while (!m->branch[m->start[i] + j].numerator.sign)
                ++j;
            x[d.axis] = j;
            seen[d.children[j]] = 1;
        }
    }
    s = mesh_native_u64_vector(ctx, x, m->n, out);
    mesh_api_free(ctx, storage, bytes);
    return s;
}

static const MeshBuiltinRoute routes[] = {
    {"S56", "S56.circuit.total.v1", "circuit.total", 1, {MESH_KIND_CIRCUIT},
     MESH_KIND_NUM_Q, MESH_PRECISION_EXACT, &mesh_circuit_module, false},
    {"S56", "S56.circuit.witness.v1", "circuit.witness", 1, {MESH_KIND_CIRCUIT},
     MESH_KIND_U64_VECTOR, MESH_PRECISION_EXACT, &mesh_circuit_module, false}
};

static MeshApiStatus probe(const MeshBuiltinRoute *r, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    const MeshMetadata *m = inputs[0];
    size_t work, extra;
    if (r == routes) {
        size_t bits = m->info.coefficient_bits_upper;
        *out = mesh_native_scalar_metadata(Q, bits);
        if (!mesh_num_bound(Q, bits, &work, &extra))
            return MESH_BUDGET;
    } else {
        size_t bytes = circuit_mul(m->layout[0], sizeof(uint64_t));
        *out = mesh_api_metadata(MESH_KIND_U64_VECTOR, bytes, 0, 0);
        out->layout[0] = m->layout[0];
        work = circuit_mul(16, m->info.terms_upper);
        extra = circuit_add(bytes, m->layout[1]);
    }
    bound->live_bytes = circuit_add(extra, out->retained_bytes);
    bound->work = circuit_add(work, circuit_mul(2, bound->live_bytes));
    return bound->work == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    MeshMetadata meta;
    MeshApiBound bound;
    const MeshMetadata *input = &inputs[0]->meta;
    MeshApiStatus s = probe(r, &input, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    const Circuit *m = inputs[0]->data.native.payload;
    s = r == routes ? mesh_native_number(ctx, Q, &m->total, out) : witness(ctx, m, out);
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus axis(const MeshValue *v, const char *space, size_t i, MeshAxisGroup *out)
{
    const Circuit *m = v->data.native.payload;
    if (strcmp(space, "domain") || i >= m->n)
        return MESH_INVALID;
    *out = (MeshAxisGroup){m->ids[i], 1, m->offset[i + 1] - m->offset[i]};
    return MESH_OK;
}

const MeshNativeModule mesh_circuit_module = {
    .routes = routes, .route_count = 2, .import = import_circuit, .probe = probe,
    .run = run, .axis = axis, .destroy = destroy
};
