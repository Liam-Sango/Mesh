/* S57. At level i the state is a mixed-radix row on the earlier axes
 * retained through i. Every outgoing literal is represented, even when
 * the new value is forgotten immediately and all children coincide. */
#include "specialists/discrete/circuit.h"
#include <mesh/formats/structured_discrete.h>
#include <string.h>

typedef MeshFrontierPayload Frontier;

/* Both payload size and pointer construction use the same checked offsets.
 * Padding is resident storage but carries no logical input data. */
static size_t aligned_offset(size_t used, size_t alignment)
{
    return circuit_add(used, (alignment - used % alignment) % alignment);
}

static void destroy(MeshValue *v)
{
    Frontier *f = v->data.native.payload;
    if (f)
        for (size_t i = 0; i < f->values; ++i)
            mesh_num_clear(v->context, f->weight + i);
}

static MeshApiStatus copy_tables(const MeshFrontierInput *x, Frontier *f, size_t *scope, uint8_t *rows)
{
    for (size_t t = 0; t < f->count; ++t) {
        MeshFrontierConstraint d = x->constraints[t];
        size_t last = d.axes[d.axis_count - 1], cells = 1;
        for (size_t j = 0; j < d.axis_count; ++j) {
            size_t a = d.axes[j];
            if (a >= f->n || (j && d.axes[j - 1] >= a) || f->forget[a] < last)
                return MESH_INVALID;
            cells = circuit_mul(cells, f->arity[a]);
            scope[j] = a;
        }
        if (cells != d.entry_count)
            return MESH_INVALID;
        for (size_t j = 0; j < cells; ++j) {
            if (d.allowed[j] > 1)
                return MESH_INVALID;
            rows[j] = d.allowed[j];
        }
        f->table[t] = (MeshFrontierConstraint){d.axis_count, scope, cells, rows};
        scope += d.axis_count;
        rows += cells;
    }
    return MESH_OK;
}

static MeshApiStatus import_frontier(MeshContext *ctx, const char *format, const void *data,
                                     size_t size, MeshValue **out)
{
    if (strcmp(format, "frontier@1"))
        return MESH_UNSUPPORTED;
    const MeshFrontierInput *x = data;
    if (!x || size != sizeof *x || !x->axis_count || !x->axis_ids || !x->arities ||
        !x->forget_after || (x->constraint_count && !x->constraints))
        return MESH_INVALID;
    const size_t limit = ctx->config.budget.max_terms;
    const size_t n = x->axis_count, count = x->constraint_count;
    size_t scan = circuit_mul(16, circuit_add(circuit_mul(n, n), count));
    if (n > limit || count > limit || scan == SIZE_MAX)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_charge(ctx, scan);
    if (s != MESH_OK)
        return s;
    size_t values = 0, nodes = 2, edges = 0, incidences = 0, rows = 0;
    bool binary = !x->weights;
    for (size_t i = 0; i < n; ++i) {
        if (!x->arities[i] || x->forget_after[i] < i || x->forget_after[i] >= n)
            return MESH_INVALID;
        binary = binary && x->arities[i] == 2;
        values = circuit_add(values, x->arities[i]);
        size_t states = 1;
        for (size_t j = 0; j < i; ++j)
            if (x->forget_after[j] >= i)
                states = circuit_mul(states, x->arities[j]);
        nodes = circuit_add(nodes, states);
        edges = circuit_add(edges, circuit_mul(states, x->arities[i]));
    }
    for (size_t t = 0; t < count; ++t) {
        const MeshFrontierConstraint d = x->constraints[t];
        if (!d.axis_count || d.axis_count > n || !d.axes || !d.entry_count || !d.allowed)
            return MESH_INVALID;
        incidences = circuit_add(incidences, d.axis_count);
        rows = circuit_add(rows, d.entry_count);
    }
    if (nodes > limit || edges > limit || values > limit || rows > limit || incidences > limit)
        return MESH_BUDGET;
    const size_t weights = circuit_mul(values, sizeof(MeshNum));
    const size_t ids = circuit_mul(n, sizeof(uint64_t));
    const size_t tables = circuit_mul(count, sizeof(MeshFrontierConstraint));
    const size_t indices = circuit_add(incidences, circuit_add(circuit_mul(3, n), 1));
    const size_t tail = circuit_add(circuit_mul(indices, sizeof(size_t)), rows);
    const size_t weight_offset = aligned_offset(sizeof(Frontier), _Alignof(MeshNum));
    const size_t id_offset = aligned_offset(circuit_add(weight_offset, weights), _Alignof(uint64_t));
    const size_t table_offset = aligned_offset(circuit_add(id_offset, ids), _Alignof(MeshFrontierConstraint));
    const size_t index_offset = aligned_offset(circuit_add(table_offset, tables), _Alignof(size_t));
    const size_t bytes = circuit_add(index_offset, tail);
    if (bytes == SIZE_MAX || nodes == SIZE_MAX || edges == SIZE_MAX)
        return MESH_BUDGET;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_FRONTIER, bytes, n, n);
    meta.layout[0] = n;
    meta.layout[1] = nodes;
    meta.layout[2] = edges;
    meta.layout[3] = values;
    meta.info.domain = binary ? MESH_DOMAIN_BOOL : MESH_DOMAIN_Q;
    meta.info.terms_upper = circuit_add(rows, incidences);
    meta.info.coefficient_bits_upper = 1;
    MeshValue *v = NULL;
    /* The unpadded sum fits because the checked padded size fits. */
    const size_t logical_bytes = sizeof(Frontier) + weights + ids + tables + tail;
    s = mesh_api_charge(ctx, logical_bytes);
    if (s == MESH_OK)
        s = mesh_native_new(ctx, &meta, bytes, &v);
    if (s != MESH_OK)
        return s;
    Frontier *f = v->data.native.payload;
    f->n = n;
    f->count = count;
    f->values = values;
    f->weight = (void *)((unsigned char *)f + weight_offset);
    f->ids = (void *)((unsigned char *)f + id_offset);
    f->table = (void *)((unsigned char *)f + table_offset);
    f->arity = (void *)((unsigned char *)f + index_offset);
    f->forget = f->arity + n;
    f->base = f->forget + n;
    memcpy(f->ids, x->axis_ids, n * sizeof(uint64_t));
    memcpy(f->arity, x->arities, n * sizeof(size_t));
    memcpy(f->forget, x->forget_after, n * sizeof(size_t));
    /* Children precede parents. Two terminal slots, then levels n-1..0. */
    f->base[n] = 2;
    for (size_t i = n; i-- > 0;) {
        size_t states = 1;
        for (size_t j = 0; j < i; ++j)
            if (f->forget[j] >= i)
                states *= f->arity[j];
        f->base[i] = f->base[i + 1] + states;
    }
    size_t *scope = f->base + n + 1;
    s = copy_tables(x, f, scope, (void *)(scope + incidences));
    size_t bits = 0;
    if (s == MESH_OK)
        s = circuit_weights(ctx, n, f->ids, f->arity, x->weights, f->weight, &bits);
    if (s == MESH_OK) {
        for (size_t i = 0; i < values; ++i)
            v->meta.retained_bytes = circuit_add(v->meta.retained_bytes, mesh_num_heap_bytes(f->weight + i));
        v->meta.info.coefficient_bits_upper = bits;
        s = v->meta.retained_bytes == SIZE_MAX ? MESH_BUDGET : mesh_api_check_metadata(ctx, &v->meta);
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

/* The last axis of each table is its unique test point. Validation
 * proved that every earlier coordinate read here survives through it. */
static size_t transition(const Frontier *f, size_t i, const size_t *x)
{
    for (size_t t = 0; t < f->count; ++t) {
        const MeshFrontierConstraint *d = f->table + t;
        if (d->axes[d->axis_count - 1] != i)
            continue;
        size_t row = 0;
        for (size_t j = 0; j < d->axis_count; ++j) {
            size_t a = d->axes[j];
            row = row * f->arity[a] + x[a];
        }
        if (!d->allowed[row])
            return 0;
    }
    if (i + 1 == f->n)
        return 1;
    size_t row = 0;
    for (size_t j = 0; j <= i; ++j)
        if (f->forget[j] > i)
            row = row * f->arity[j] + x[j];
    return f->base[i + 2] + row;
}

static size_t reduce(MeshBddInput *b, MeshBddNode *table, size_t i, size_t lo, size_t hi)
{
    if (lo == hi)
        return lo;
    for (size_t k = b->node_count; k-- > 0 && table[k].level == i;)
        if (table[k].low == lo && table[k].high == hi)
            return k + 2;
    table[b->node_count] = (MeshBddNode){i, lo, hi};
    return b->node_count++ + 2;
}

static MeshApiStatus compile(MeshContext *ctx, const Frontier *f, size_t *x, Circuit *m,
                             MeshBddInput *b, MeshBddNode *table)
{
    size_t *map = x + f->n;
    if (m) {
        memcpy(m->ids, f->ids, f->n * sizeof(uint64_t));
        for (size_t i = 0; i < f->n; ++i)
            m->offset[i + 1] = m->offset[i] + f->arity[i];
        for (size_t i = 0; i < f->values; ++i) {
            MeshApiStatus s = mesh_num_copy(ctx, f->weight + i, m->weight + i);
            if (s != MESH_OK)
                return s;
        }
        m->node[0].op = MESH_CIRCUIT_FALSE;
        m->node[1].op = MESH_CIRCUIT_TRUE;
    } else {
        map[0] = 0;
        map[1] = 1;
    }
    size_t pos = 0;
    for (size_t i = f->n; i-- > 0;) {
        for (size_t id = f->base[i + 1]; id < f->base[i]; ++id) {
            size_t row = id - f->base[i + 1];
            for (size_t a = i; a-- > 0;)
                if (f->forget[a] >= i) {
                    x[a] = row % f->arity[a];
                    row /= f->arity[a];
                }
            if (m) {
                m->start[id] = pos;
                m->node[id] = (MeshCircuitNode){MESH_CIRCUIT_DECISION, i, f->arity[i], m->children + pos};
                for (x[i] = 0; x[i] < f->arity[i]; ++x[i])
                    m->children[pos++] = transition(f, i, x);
            } else {
                x[i] = 0;
                size_t lo = map[transition(f, i, x)];
                x[i] = 1;
                size_t hi = map[transition(f, i, x)];
                map[id] = reduce(b, table, i, lo, hi);
            }
        }
    }
    if (m)
        return pos == m->edges ? circuit_layered(ctx, m) : MESH_INVALID;
    b->root = map[f->base[0] - 1];
    return MESH_OK;
}

static const MeshBuiltinRoute routes[] = {
    {"S57", "S57.frontier.compile.v1", "frontier.compile", 1, {MESH_KIND_FRONTIER},
     MESH_KIND_CIRCUIT, MESH_PRECISION_EXACT, &mesh_frontier_module, false},
    {"S57", "S57.frontier.bdd.v1", "frontier.bdd", 1, {MESH_KIND_FRONTIER},
     MESH_KIND_BDD, MESH_PRECISION_EXACT, &mesh_frontier_module, false}
};

/* S32 checks its import in a separate kernel. Reserve its quadratic
 * validation envelope in the plan, then let the importer charge it once. */
static size_t validation_work(size_t n, size_t nodes)
{
    size_t length = circuit_add(n, nodes - 1);
    return circuit_add(4096, circuit_mul(8, circuit_mul(length, length)));
}

static size_t scratch(size_t n, size_t nodes, bool bdd)
{
    size_t bytes = circuit_mul(n, sizeof(size_t));
    if (bdd) {
        bytes = circuit_add(bytes, circuit_mul(nodes, sizeof(size_t)));
        bytes = circuit_add(bytes, circuit_mul(nodes - 2, sizeof(MeshBddNode)));
    }
    return bytes;
}

static MeshApiStatus probe(const MeshBuiltinRoute *r, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *input = inputs[0];
    size_t n = input->layout[0], nodes = input->layout[1], edges = input->layout[2];
    size_t values = input->layout[3], bits = input->info.coefficient_bits_upper;
    bool bdd = r != routes;
    if (req->attr_count || (bdd && input->info.domain != MESH_DOMAIN_BOOL))
        return MESH_INVALID;
    size_t visits = circuit_add(circuit_add(n, 1), input->info.terms_upper);
    size_t work = circuit_mul(32, circuit_mul(edges, visits));
    size_t extra = scratch(n, nodes, bdd);
    if (bdd) {
        size_t cap = nodes - 2;
        size_t bytes = circuit_add(4 * sizeof(size_t), circuit_mul(n, sizeof(uint64_t)));
        bytes = circuit_add(bytes, circuit_mul(cap, sizeof(MeshBddNode)));
        *out = mesh_api_metadata(MESH_KIND_BDD, bytes, n, cap);
        out->layout[0] = n;
        out->layout[1] = cap;
        out->info.domain = MESH_DOMAIN_BOOL;
        out->info.coefficient_bits_upper = 1;
        work = circuit_add(work, circuit_mul(8, circuit_mul(nodes, nodes)));
        work = circuit_add(work, validation_work(n, nodes));
    } else {
        MeshApiStatus s = circuit_metadata(n, nodes, edges, values, bits, out);
        if (s != MESH_OK)
            return s;
        size_t unit, temp;
        if (!mesh_num_bound(MESH_DOMAIN_Q, bits, &unit, &temp))
            return MESH_BUDGET;
        size_t ops = circuit_add(circuit_add(values, 2), circuit_mul(2, edges));
        work = circuit_add(work, circuit_mul(unit, ops));
        extra = circuit_add(extra, temp);
    }
    bound->live_bytes = circuit_add(out->retained_bytes, extra);
    bound->work = circuit_add(work, circuit_mul(2, bound->live_bytes));
    return bound->work == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *input = &inputs[0]->meta;
    const Frontier *f = inputs[0]->data.native.payload;
    size_t nodes = input->layout[1];
    bool bdd = r != routes;
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = probe(r, &input, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_check_metadata(ctx, &meta);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work - (bdd ? validation_work(f->n, nodes) : 0));
    if (s != MESH_OK)
        return s;
    size_t bytes = scratch(f->n, nodes, bdd);
    void *storage = NULL;
    MeshValue *v = NULL;
    MeshBddInput b = {.axis_count = f->n, .axis_ids = f->ids};
    s = mesh_api_alloc(ctx, bytes, &storage);
    if (s == MESH_OK && !bdd)
        s = circuit_new(ctx, &meta, &v);
    if (s == MESH_OK) {
        MeshBddNode *table = bdd ? (void *)((size_t *)storage + f->n + nodes) : NULL;
        b.nodes = table;
        s = compile(ctx, f, storage, v ? v->data.native.payload : NULL, &b, table);
    }
    mesh_api_end_kernel(ctx);
    if (s == MESH_OK && bdd)
        s = mesh_bdd_module.import(ctx, "bool.robdd@1", &b, sizeof b, &v);
    if (storage)
        mesh_api_free(ctx, storage, bytes);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

static MeshApiStatus axis(const MeshValue *v, const char *space, size_t i, MeshAxisGroup *out)
{
    const Frontier *f = v->data.native.payload;
    if (strcmp(space, "domain") || i >= f->n)
        return MESH_INVALID;
    *out = (MeshAxisGroup){f->ids[i], 1, f->arity[i]};
    return MESH_OK;
}

const MeshNativeModule mesh_frontier_module = {
    .routes = routes, .route_count = 2, .import = import_frontier, .probe = probe,
    .run = run, .axis = axis, .destroy = destroy
};
