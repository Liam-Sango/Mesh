/* S35 — directed acyclic path aggregates. */
/* Aggregate weighted paths over a topologically ordered DAG. Parallel edges contribute
 * separately. Edges must point forward and be sorted by source. Integer path totals require
 * nonnegative weights and at most 60 edges. Numeric shortest path needs min-plus. */
/* One forward pass takes O(V+E) scalar work. Exact path totals can require growing coefficient
 * widths. */

#include "specialists/process/process_module.h"
#include "specialists/process/weighted_dag_storage.h"
#include <mesh/formats/dag.h>
#include <string.h>

MeshApiStatus mesh_process_probe_dag(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                     const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    if (req->attr_count)
        return MESH_INVALID;
    size_t n = in[0]->layout[MESH_DAG_VERTICES], e = in[0]->layout[MESH_DAG_EDGES], bytes, work;
    if (!strcmp(r->operation_id, "graph.path_total") && e > 60)
        return MESH_BUDGET;
    if (!mesh_api_mul_size(n, 64, &bytes) || !mesh_api_add_size(bytes, 8192, &bytes) ||
        !mesh_api_add_size(n, e, &work) || !mesh_api_mul_size(work, 256, &work) ||
        !mesh_api_add_size(work, 8192, &work))
        return MESH_RANGE;
    b->work = work;
    b->live_bytes = bytes;
    if (!strcmp(r->operation_id, "graph.shortest_path"))
        *out = mesh_api_metadata(MESH_KIND_TUPLE, 0, 0, 0);
    else
        *out = mesh_native_scalar_metadata(!strcmp(r->operation_id, "graph.path_total") ? MESH_DOMAIN_NAT
                                                                                        : MESH_DOMAIN_BOOL,
                                           !strcmp(r->operation_id, "graph.path_total") ? 63 : 1);
    return MESH_OK;
}

typedef MeshWeightedDagEdge Edge;
typedef MeshWeightedDag WeightedDag;

static Edge *edges(WeightedDag *p)
{
    return (Edge *)(void *)((unsigned char *)p + mesh_weighted_dag_edges_offset());
}
static size_t *sources(WeightedDag *p)
{
    return (size_t *)(edges(p) + p->e);
}
static size_t *sinks(WeightedDag *p)
{
    return sources(p) + p->ns;
}
static bool add(size_t a, size_t b, size_t *v)
{
    return mesh_api_add_size(a, b, v);
}
static bool mul(size_t a, size_t b, size_t *v)
{
    return mesh_api_mul_size(a, b, v);
}
static size_t bitlen(uint32_t x)
{
    size_t b = 0;
    while (x) {
        b++;
        x >>= 1;
    }
    return b;
}

static bool natural_path_width(WeightedDag *graph, size_t *bits)
{
    *bits = 1 + mesh_api_ceil_log2(graph->ns) + mesh_api_ceil_log2(graph->nt);
    const Edge *list = edges(graph);
    for (size_t i = 0; i < graph->e;) {
        const size_t from = list[i].from;
        size_t degree = 0, weight_exponent = 0;
        do {
            const size_t width = mesh_num_bits(MESH_DOMAIN_NAT, &list[i].weight);
            if (width) {
                ++degree;
                if (width > 1 && width > weight_exponent)
                    weight_exponent = width;
            }
            ++i;
        } while (i < graph->e && list[i].from == from);
        /* Consuming a vertex multiplies the remaining mass by at most the
         * larger of one and its total outgoing weight. This power of two
         * bounds that factor, while a single unit edge contributes zero. */
        if (!add(*bits, weight_exponent, bits) || !add(*bits, mesh_api_ceil_log2(degree), bits))
            return false;
    }
    return true;
}

static bool minplus_path_width(WeightedDag *graph, size_t *bits)
{
    MeshDenominatorBound denominator = {.lcm = 1};
    size_t numerator_bits = 1;
    const Edge *list = edges(graph);
    for (size_t i = 0; i < graph->e; ++i) {
        const MeshNum *weight = &list[i].weight;
        const MeshNum numerator = {.numerator = weight->numerator};
        const size_t width = mesh_num_bits(MESH_DOMAIN_MINPLUS, &numerator);
        if (width > numerator_bits)
            numerator_bits = width;
        mesh_num_denominator_add(&denominator, weight);
    }
    /* Every finite path is a sum of at most min(E,V-1) costs. A common
     * denominator bounds its reduced denominator, and rescaling the sum
     * multiplies its absolute numerator by at most that common denominator. */
    const size_t depth = graph->e < graph->n - 1 ? graph->e : graph->n - 1;
    return add(numerator_bits, mesh_num_denominator_log2(denominator), bits) &&
           add(*bits, mesh_api_ceil_log2(depth), bits);
}

static MeshApiStatus dag_import(MeshContext *c, const char *id, const void *arg, size_t size, MeshValue **out)
{
    if (strcmp(id, "graph.dag@1/numeric-input"))
        return MESH_UNSUPPORTED;
    if (!arg || size != sizeof(MeshNumericDagInput))
        return MESH_INVALID;
    const MeshNumericDagInput *x = arg;
    size_t a, b, bytes, logical_bytes, bits = 1, w, scratch, heap, work, live;
    if (!x->vertex_count || !x->source_count || !x->sink_count || !x->sources || !x->sinks ||
        (x->edge_count && !x->edges))
        return MESH_INVALID;
    if (x->domain != MESH_DOMAIN_BOOL && x->domain != MESH_DOMAIN_NAT && x->domain != MESH_DOMAIN_Q &&
        x->domain != MESH_DOMAIN_MINPLUS)
        return MESH_UNSUPPORTED;
    if (!add(x->source_count, x->sink_count, &a) || !mul(a, sizeof(size_t), &a) ||
        !mul(x->edge_count, sizeof(Edge), &b) || !add(sizeof(WeightedDag), a, &logical_bytes) ||
        !add(logical_bytes, b, &logical_bytes) ||
        !add(logical_bytes, mesh_weighted_dag_edges_offset() - sizeof(WeightedDag), &bytes))
        return MESH_RANGE;
    if (x->edge_count > c->config.budget.max_terms || x->vertex_count > c->config.budget.max_terms)
        return MESH_BUDGET;
    for (size_t i = 0; i < x->source_count; i++)
        if (x->sources[i] >= x->vertex_count || (i && x->sources[i - 1] >= x->sources[i]))
            return MESH_INVALID;
    for (size_t i = 0; i < x->sink_count; i++)
        if (x->sinks[i] >= x->vertex_count || (i && x->sinks[i - 1] >= x->sinks[i]))
            return MESH_INVALID;
    for (size_t i = 0; i < x->edge_count; i++) {
        const MeshNumericDagEdge *e = &x->edges[i];
        if (e->from >= e->to || e->to >= x->vertex_count || (i && x->edges[i - 1].from > e->from))
            return MESH_INVALID;
        const MeshIntegerInput *p[2] = {&e->weight.numerator, &e->weight.denominator};
        for (size_t j = 0; j < ((x->domain == MESH_DOMAIN_Q || x->domain == MESH_DOMAIN_MINPLUS) ? 2u : 1u);
             j++) {
            size_t n = p[j]->limb_count;
            if (n && !p[j]->limbs)
                return MESH_INVALID;
            if (n > SIZE_MAX / 32)
                return MESH_RANGE;
            if (n) {
                size_t z = (n - 1) * 32 + bitlen(p[j]->limbs[n - 1]);
                if (z > bits)
                    bits = z;
            }
        }
    }
    /* The min-plus width scan may perform a u64 GCD and binary-log bounds
     * per edge. Reserve their fixed-width work before scanning the weights. */
    const size_t width_per_edge = x->domain == MESH_DOMAIN_MINPLUS ? 320
                                  : x->domain == MESH_DOMAIN_NAT   ? 1
                                                                   : 0;
    size_t width_work;
    if (!mul(x->edge_count, width_per_edge, &width_work) || !mesh_num_bound(x->domain, bits, &w, &scratch) ||
        !mul(x->edge_count, w, &work) || !add(work, logical_bytes, &work) || !add(work, width_work, &work) ||
        !add(work, 4096, &work) || !mesh_num_heap_bound(x->domain, bits, x->edge_count, &heap) ||
        !add(bytes, heap, &live) || !add(live, scratch, &live) || !add(live, sizeof(MeshValue), &live))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_admit(c, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(c, work);
    if (s != MESH_OK)
        return s;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_WEIGHTED_DAG, bytes, 0, x->edge_count);
    m.layout[MESH_DAG_VERTICES] = x->vertex_count;
    m.layout[MESH_DAG_EDGES] = x->edge_count;
    m.layout[MESH_DAG_SOURCES] = x->source_count;
    m.layout[MESH_DAG_SINKS] = x->sink_count;
    m.info.domain = x->domain;
    m.info.coefficient_bits_upper = bits;
    s = mesh_native_new(c, &m, bytes, out);
    if (s != MESH_OK)
        goto done;
    WeightedDag *p = (*out)->data.native.payload;
    p->n = x->vertex_count;
    p->e = x->edge_count;
    p->ns = x->source_count;
    p->nt = x->sink_count;
    p->domain = x->domain;
    memcpy(sources(p), x->sources, p->ns * sizeof(size_t));
    memcpy(sinks(p), x->sinks, p->nt * sizeof(size_t));
    for (size_t i = 0; i < p->e; i++) {
        edges(p)[i].from = x->edges[i].from;
        edges(p)[i].to = x->edges[i].to;
        s = mesh_num_import(c, p->domain, &x->edges[i].weight, &edges(p)[i].weight);
        if (s == MESH_OK && p->domain == MESH_DOMAIN_Q && edges(p)[i].weight.numerator.sign < 0)
            s = MESH_INVALID;
        if (s != MESH_OK) {
            mesh_value_release(*out);
            *out = NULL;
            break;
        }
        size_t z = mesh_num_heap_bytes(&edges(p)[i].weight);
        (*out)->meta.info.stored_bytes += z;
        (*out)->meta.retained_bytes += z;
    }
    if (s == MESH_OK && width_per_edge) {
        size_t width = 0;
        s = mesh_api_charge(c, width_work);
        if (s == MESH_OK) {
            const bool within_range =
                p->domain == MESH_DOMAIN_NAT ? natural_path_width(p, &width) : minplus_path_width(p, &width);
            if (!within_range)
                s = MESH_RANGE;
        }
        if (s == MESH_OK)
            (*out)->meta.exponent_upper = width;
        else {
            mesh_value_release(*out);
            *out = NULL;
        }
    }
done:
    mesh_api_end_kernel(c);
    return s;
}
static MeshApiStatus dag_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                               const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    if (req->attr_count)
        return MESH_INVALID;
    MeshDomain d = in[0]->info.domain;
    bool shortest = !strcmp(r->operation_id, "graph.shortest_path"),
         reach = !strcmp(r->operation_id, "graph.reachability");
    if (shortest && d != MESH_DOMAIN_MINPLUS)
        return MESH_UNSUPPORTED;
    size_t n = in[0]->layout[MESH_DAG_VERTICES], e = in[0]->layout[MESH_DAG_EDGES], bits, w, scratch, heap,
           work, live, t;
    if (reach || d == MESH_DOMAIN_BOOL)
        bits = 1;
    else if (d == MESH_DOMAIN_NAT || d == MESH_DOMAIN_MINPLUS)
        bits = (size_t)in[0]->exponent_upper;
    else if (!add(e, n, &t) || !add(t, 4, &t) || !add(in[0]->info.coefficient_bits_upper, 4, &bits) ||
             !mul(bits, t, &bits) || !mul(bits, 4, &bits))
        return MESH_BUDGET;
    size_t coefficients, arithmetic_bits = bits;
    /* Comparing or adding two finite rational operands can materialize
     * cross-products before reduction. The retained path bound stays smaller. */
    if (!reach && d == MESH_DOMAIN_MINPLUS &&
        (!mul(bits, 2, &arithmetic_bits) || !add(arithmetic_bits, 1, &arithmetic_bits)))
        return MESH_BUDGET;
    if (!add(n, 4, &coefficients) ||
        !mesh_num_bound(reach ? MESH_DOMAIN_BOOL : d, arithmetic_bits, &w, &scratch) || !add(n, e, &t) ||
        !add(t, 8, &t) || !mul(t, 8, &t) || !mul(t, w, &work) || !add(work, 16384, &work) ||
        !mul(n, sizeof(MeshNum) + 3 * sizeof(uint64_t), &live) ||
        !mesh_num_heap_bound(d, bits, coefficients, &heap) || !add(live, heap, &live) ||
        !add(live, scratch, &live) || !add(live, 16384, &live))
        return MESH_RANGE;
    *out = shortest ? mesh_api_metadata(MESH_KIND_TUPLE, 0, 0, 0)
                    : mesh_native_scalar_metadata(reach ? MESH_DOMAIN_BOOL : d, bits);
    b->work = work;
    b->live_bytes = live;
    return MESH_OK;
}
static MeshApiStatus dag_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                             const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *mi[] = {&in[0]->meta};
    MeshMetadata mo;
    MeshApiBound bound;
    MeshApiStatus s = dag_probe(r, mi, req, &mo, &bound);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(c, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(c, bound.work);
    if (s != MESH_OK)
        return s;
    WeightedDag *p = in[0]->data.native.payload;
    size_t n = p->n, bytes = n * (sizeof(MeshNum) + 2 * sizeof(uint64_t));
    void *mem = NULL;
    s = mesh_api_alloc(c, bytes, &mem);
    if (s != MESH_OK)
        goto done;
    memset(mem, 0, bytes);
    MeshNum *v = mem;
    uint64_t *prev = (uint64_t *)(v + n), *path = prev + n;
    bool reach = !strcmp(r->operation_id, "graph.reachability"),
         shortest = !strcmp(r->operation_id, "graph.shortest_path");
    MeshDomain d = reach ? MESH_DOMAIN_BOOL : p->domain;
    if (d == MESH_DOMAIN_MINPLUS)
        for (size_t i = 0; i < n; i++)
            v[i].positive_infinity = true;
    for (size_t i = 0; i < n; i++)
        prev[i] = UINT64_MAX;
    for (size_t i = 0; i < p->ns; i++) {
        size_t k = sources(p)[i];
        mesh_num_clear(c, &v[k]);
        s = mesh_num_i64(c, d, d == MESH_DOMAIN_MINPLUS ? 0 : 1, &v[k]);
        if (s != MESH_OK)
            goto clean;
    }
    for (size_t i = 0; i < p->e; i++) {
        Edge *e = &edges(p)[i];
        if (reach) {
            if (!mesh_num_is_zero(p->domain, &e->weight) && !mesh_num_is_zero(d, &v[e->from])) {
                MeshNum z = {0};
                s = mesh_num_i64(c, d, 1, &z);
                if (s != MESH_OK)
                    goto clean;
                mesh_num_clear(c, &v[e->to]);
                v[e->to] = z;
            }
            continue;
        }
        MeshNum term = {0}, sum = {0};
        s = mesh_num_mul(c, d, &v[e->from], &e->weight, &term);
        if (s == MESH_OK && shortest) {
            int cmp;
            s = mesh_num_compare(c, d, &term, &v[e->to], &cmp);
            if (s == MESH_OK && cmp < 0)
                prev[e->to] = e->from;
        }
        if (s == MESH_OK)
            s = mesh_num_add(c, d, &v[e->to], &term, &sum);
        mesh_num_clear(c, &term);
        if (s != MESH_OK) {
            mesh_num_clear(c, &sum);
            goto clean;
        }
        mesh_num_clear(c, &v[e->to]);
        v[e->to] = sum;
    }
    {
        MeshNum sum = {0};
        if (d == MESH_DOMAIN_MINPLUS)
            sum.positive_infinity = true;
        size_t best = SIZE_MAX;
        for (size_t i = 0; i < p->nt; i++) {
            size_t k = sinks(p)[i];
            if (shortest) {
                int cmp;
                s = mesh_num_compare(c, d, &v[k], &sum, &cmp);
                if (s != MESH_OK)
                    break;
                if (cmp < 0)
                    best = k;
            }
            MeshNum z = {0};
            s = mesh_num_add(c, d, &sum, &v[k], &z);
            if (s != MESH_OK) {
                mesh_num_clear(c, &z);
                break;
            }
            mesh_num_clear(c, &sum);
            sum = z;
        }
        if (s == MESH_OK && shortest && best == SIZE_MAX)
            s = MESH_INVALID;
        if (s == MESH_OK && !shortest)
            s = mesh_native_number(c, d, &sum, out);
        if (s == MESH_OK && shortest) {
            size_t len = 0;
            for (size_t k = best; k != SIZE_MAX; k = (size_t)prev[k])
                path[len++] = k;
            for (size_t i = 0; i < len / 2; i++) {
                uint64_t z = path[i];
                path[i] = path[len - i - 1];
                path[len - i - 1] = z;
            }
            MeshValue *parts[2] = {NULL, NULL};
            s = mesh_native_number(c, d, &sum, &parts[0]);
            if (s == MESH_OK)
                s = mesh_native_u64_vector(c, path, len, &parts[1]);
            if (s == MESH_OK)
                s = mesh_native_tuple(c, parts, 2, out);
            if (parts[0])
                mesh_value_release(parts[0]);
            if (parts[1])
                mesh_value_release(parts[1]);
        }
        mesh_num_clear(c, &sum);
    }
clean:
    for (size_t i = 0; i < n; i++)
        mesh_num_clear(c, &v[i]);
    mesh_api_free(c, mem, bytes);
done:
    mesh_api_end_kernel(c);
    return s;
}
static void dag_destroy(MeshValue *v)
{
    WeightedDag *p = v->data.native.payload;
    for (size_t i = 0; i < p->e; i++)
        mesh_num_clear(v->context, &edges(p)[i].weight);
}
#define R(name, out)                                                                                         \
    {"S35",           "S35.numeric_dag." name ".v1", "graph." name,    1,    {MESH_KIND_WEIGHTED_DAG},       \
     MESH_KIND_##out, MESH_PRECISION_EXACT,          &mesh_dag_module, false}
static const MeshBuiltinRoute routes[] = {R("path_total", NUM_NAT), R("reachability", NUM_BOOL),
                                          R("shortest_path", TUPLE)};
#undef R
const MeshNativeModule mesh_dag_module = {.routes = routes,
                                          .route_count = sizeof routes / sizeof routes[0],
                                          .import = dag_import,
                                          .probe = dag_probe,
                                          .run = dag_run,
                                          .destroy = dag_destroy};

/* The integer format stores one source and sink and checked int64 weights. */
MeshApiStatus mesh_process_import_dag(MeshContext *ctx, const void *input, size_t size, MeshValue **out)
{
    if (!input || size != sizeof(MeshDagInput))
        return MESH_INVALID;
    const MeshDagInput *x = input;
    size_t bytes, work, live;
    if (!x->vertex_count || x->source >= x->vertex_count || x->sink >= x->vertex_count ||
        (x->edge_count && !x->edges))
        return MESH_INVALID;
    if (x->edge_count > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    if (!mesh_api_mul_size(x->edge_count, sizeof(MeshDagEdge), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(Dag), &bytes) || !mesh_api_mul_size(bytes, 3, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_api_add_size(bytes, sizeof(MeshValue), &live))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < x->edge_count; i++) {
        const MeshDagEdge *e = &x->edges[i];
        if (e->from >= e->to || e->to >= x->vertex_count || (i && x->edges[i - 1].from > e->from)) {
            s = MESH_INVALID;
            goto done_dag;
        }
    }
    MeshMetadata m = mesh_api_metadata(MESH_KIND_DAG, bytes, 0, x->edge_count);
    m.layout[MESH_DAG_VERTICES] = x->vertex_count;
    m.layout[MESH_DAG_EDGES] = x->edge_count;
    m.info.coefficient_bits_upper = 64;
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s == MESH_OK) {
        Dag *p = (*out)->data.native.payload;
        p->vertices = x->vertex_count;
        p->edges = x->edge_count;
        p->source = x->source;
        p->sink = x->sink;
        if (x->edge_count)
            memcpy(p->data, x->edges, x->edge_count * sizeof(MeshDagEdge));
    }
done_dag:
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_process_run_dag(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                   const MeshRequest *req, MeshValue **out)
{
    if (r->input_count != 1)
        return MESH_INVALID;
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_process_probe_dag(r, im, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    Dag *p = in[0]->data.native.payload;
    size_t n = p->vertices, bytes = n * (sizeof(int64_t) + 2 * sizeof(uint64_t));
    void *mem = NULL;
    s = mesh_api_alloc(ctx, bytes, &mem);
    if (s != MESH_OK)
        goto done;
    memset(mem, 0, bytes);
    int64_t *values = mem;
    uint64_t *seen = (uint64_t *)(values + n), *prev = seen + n;
    bool shortest = !strcmp(r->operation_id, "graph.shortest_path"),
         reach = !strcmp(r->operation_id, "graph.reachability");
    seen[p->source] = 1;
    values[p->source] = shortest ? 0 : 1;
    for (size_t k = 0; k < p->edges; k++) {
        MeshDagEdge e = p->data[k];
        if (!shortest && !reach && e.weight < 0) {
            s = MESH_INVALID;
            goto done;
        }
        if (!seen[e.from])
            continue;
        if (shortest) {
            int64_t v;
            if (!mesh_process_plus(values[e.from], e.weight, &v)) {
                s = MESH_RANGE;
                goto done;
            }
            if (!seen[e.to] || v < values[e.to]) {
                seen[e.to] = 1;
                values[e.to] = v;
                prev[e.to] = e.from;
            }
        } else if (reach) {
            seen[e.to] = 1;
            values[e.to] = 1;
        } else {
            int64_t term, v;
            if (e.weight < 0) {
                s = MESH_INVALID;
                goto done;
            }
            if (!mesh_process_times(values[e.from], e.weight, &term) ||
                !mesh_process_plus(values[e.to], term, &v)) {
                s = MESH_RANGE;
                goto done;
            }
            values[e.to] = v;
            seen[e.to] = 1;
        }
    }
    if (shortest) {
        if (!seen[p->sink]) {
            s = MESH_INVALID;
            goto done;
        }
        size_t len = 0;
        uint64_t at = p->sink;
        while (1) {
            seen[len++] = at;
            if (at == p->source)
                break;
            at = prev[at];
        }
        for (size_t i = 0; i < len / 2; i++) {
            uint64_t t = seen[i];
            seen[i] = seen[len - 1 - i];
            seen[len - 1 - i] = t;
        }
        MeshValue *v[2] = {NULL, NULL};
        MeshNum x = {0};
        s = mesh_num_i64(ctx, MESH_DOMAIN_Z, values[p->sink], &x);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, MESH_DOMAIN_Z, &x, &v[0]);
        mesh_num_clear(ctx, &x);
        if (s == MESH_OK)
            s = mesh_native_u64_vector(ctx, seen, len, &v[1]);
        if (s == MESH_OK)
            s = mesh_native_tuple(ctx, v, 2, out);
        if (v[0])
            mesh_value_release(v[0]);
        if (v[1])
            mesh_value_release(v[1]);
    } else {
        MeshDomain domain = reach ? MESH_DOMAIN_BOOL : MESH_DOMAIN_NAT;
        MeshNum x = {0};
        s = mesh_num_i64(ctx, domain, values[p->sink], &x);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, domain, &x, out);
        mesh_num_clear(ctx, &x);
    }
done:
    if (mem)
        mesh_api_free(ctx, mem, bytes);
    mesh_api_end_kernel(ctx);
    return s;
}
