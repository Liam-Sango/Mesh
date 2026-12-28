/* S58. A skipped variable cannot belong to the represented subset. */
#include "specialists/discrete/diagrams.h"

static MeshApiStatus import_zdd(MeshContext *c, const char *id, const void *arg, size_t size, MeshValue **out)
{
    if (strcmp(id, "set.zdd@1"))
        return MESH_UNSUPPORTED;
    if (!arg || size != sizeof(MeshZddInput))
        return MESH_INVALID;
    const MeshZddInput *x = arg;
    size_t n = x->axis_count, cap, bytes, total;
    if ((n && !x->axis_ids) || (x->node_count && !x->nodes))
        return MESH_INVALID;
    MeshMetadata m;
    MeshApiBound b;
    if (!dd_add(x->node_count, 2, &cap) || !dd_add(cap, n, &total) ||
        !dd_meta(MESH_DOMAIN_BOOL, n, cap, 2, 1, &m, &bytes) ||
        !dd_cost(n, cap, total, MESH_DOMAIN_BOOL, 1, 0, &b))
        return MESH_RANGE;
    if (x->root >= cap)
        return MESH_INVALID;
    MeshApiStatus s = dd_begin(c, b, cap > n ? cap : n, 1);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    if (!dd_order(n, x->axis_ids, 2, x->node_count, x->nodes))
        s = MESH_INVALID;
    if (s == MESH_OK)
        s = dd_create(c, &m, bytes, x->axis_ids, &v);
    if (s == MESH_OK) {
        Diagram *d = v->data.native.payload;
        d->root = x->root;
        for (size_t i = 0; i < x->node_count; ++i) {
            MeshBddNode e = x->nodes[i];
            if (dd_node(d, true, e.level, e.low, e.high) != i + 2) {
                s = MESH_INVALID;
                break;
            }
        }
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    mesh_api_end_kernel(c);
    return s;
}

static MeshApiStatus zdd_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                               const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const size_t n = in[0]->layout[DD_AXES], u = in[0]->layout[DD_CELLS];
    size_t cells = n, unique = 0, ops = 1, bits = 1, bytes;
    const bool enumerate = !strcmp(r->operation_id, "set.enumerate");
    if (r->output == MESH_KIND_NUM_BOOL) {
        if (!dd_point(req, n))
            return MESH_INVALID;
        *out = mesh_native_scalar_metadata(MESH_DOMAIN_BOOL, 1);
    } else if (!enumerate && req->attr_count)
        return MESH_INVALID;
    else if (r->input_count == 2) {
        if (in[1]->layout[DD_AXES] != n)
            return MESH_INVALID;
        if (!dd_mul(u, in[1]->layout[DD_CELLS], &cells) ||
            !dd_meta(MESH_DOMAIN_BOOL, n, cells, 2, 1, out, &bytes))
            return MESH_RANGE;
        unique = cells;
    } else if (r->output == MESH_KIND_NUM_NAT) {
        cells = ops = u;
        if (!dd_add(n, 1, &bits))
            return MESH_RANGE;
        *out = mesh_native_scalar_metadata(MESH_DOMAIN_NAT, bits);
    } else {
        if (enumerate) {
            const MeshAttr *limit = mesh_native_attr(req, "limit", MESH_ATTR_U64);
            if (req->attr_count != 1 || !limit)
                return MESH_INVALID;
            if (limit->as.u64 > SIZE_MAX || !dd_mul(n, (size_t)limit->as.u64, &cells) ||
                !dd_add(cells, 1, &cells))
                return MESH_RANGE;
        }
        if (!dd_mul(cells, sizeof(uint64_t), &bytes))
            return MESH_RANGE;
        *out = mesh_api_metadata(MESH_KIND_U64_VECTOR, bytes, 0, 0);
        out->layout[MESH_VECTOR_LENGTH] = cells;
    }
    return dd_cost(n, cells, unique, out->info.domain, bits, ops, bound) ? MESH_OK : MESH_RANGE;
}

static MeshApiStatus cardinality(MeshContext *c, Diagram *d, MeshValue **out)
{
    void *mem = NULL;
    size_t bytes = d->used * sizeof(MeshNum);
    MeshApiStatus s = mesh_api_alloc(c, bytes, &mem);
    if (s != MESH_OK)
        return s;
    MeshNum *v = memset(mem, 0, bytes);
    s = mesh_num_u64(c, MESH_DOMAIN_NAT, 1, &v[1]);
    for (size_t i = 2; i < d->used && s == MESH_OK; ++i) {
        MeshBddNode e = d->cells[i].edge;
        s = mesh_num_add(c, MESH_DOMAIN_NAT, &v[e.low], &v[e.high], &v[i]);
    }
    if (s == MESH_OK)
        s = mesh_native_number(c, MESH_DOMAIN_NAT, &v[d->root], out);
    for (size_t i = 0; i < d->used; ++i)
        mesh_num_clear(c, &v[i]);
    mesh_api_free(c, mem, bytes);
    return s;
}

/* A pending low edge records a possible later high edge. High edges are
 * always nonempty, so every descent emits one row before backtracking. */
static MeshApiStatus rows(MeshContext *c, Diagram *d, size_t length, bool header, uint64_t limit,
                          MeshValue **out)
{
    if (!header && !d->root)
        return MESH_INVALID;
    size_t bytes = (length + d->n + 1) * sizeof(uint64_t) + d->n * sizeof(size_t);
    void *mem = NULL;
    MeshApiStatus s = mesh_api_alloc(c, bytes, &mem);
    if (s != MESH_OK)
        return s;
    uint64_t *data = memset(mem, 0, bytes), *row = data + length;
    size_t *stack = (size_t *)(void *)(row + d->n + 1);
    size_t depth = 0, id = d->root, emitted = 0;
    while (id && emitted < limit) {
        while (id > 1) {
            MeshBddNode e = d->cells[id].edge;
            stack[depth++] = id;
            row[e.level] = !e.low;
            id = e.low ? e.low : e.high;
        }
        memcpy(data + header + emitted * d->n, row, d->n * sizeof *row);
        ++emitted;
        id = 0;
        while (depth) {
            MeshBddNode e = d->cells[stack[depth - 1]].edge;
            if (!row[e.level]) {
                row[e.level] = 1;
                id = e.high;
                break;
            }
            row[e.level] = 0;
            --depth;
        }
    }
    if (header)
        data[0] = emitted;
    s = mesh_native_u64_vector(c, data, header + emitted * d->n, out);
    mesh_api_free(c, mem, bytes);
    return s;
}

static MeshApiStatus zdd_terminal(MeshContext *c, Diagram *a, Diagram *b, Diagram *z, size_t i, size_t j,
                                  MeshDomain domain, bool product, size_t *id)
{
    (void)c;
    (void)a;
    (void)b;
    (void)z;
    (void)domain;
    *id = product ? i & j : i | j;
    return MESH_OK;
}

static MeshApiStatus zdd_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                             const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *mi[] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata m;
    MeshApiBound bound;
    MeshApiStatus s = zdd_probe(r, mi, req, &m, &bound);
    if (s != MESH_OK)
        return s;
    s = dd_begin(c, bound, m.kind == MESH_KIND_U64_VECTOR ? m.layout[MESH_VECTOR_LENGTH] : m.info.terms_upper,
                 m.kind == MESH_KIND_NUM_NAT ? m.info.coefficient_bits_upper : 1);
    if (s != MESH_OK)
        return s;
    Diagram *a = in[0]->data.native.payload;
    if (r->input_count == 2) {
        Diagram *b = in[1]->data.native.payload;
        MeshValue *v = NULL;
        if (memcmp(dd_axes(a), dd_axes(b), a->n * sizeof(uint64_t)))
            s = MESH_INVALID;
        else
            s = dd_create(c, &m, m.info.stored_bytes, dd_axes(a), &v);
        if (s == MESH_OK)
            s = dd_apply(c, a, b, v->data.native.payload, MESH_DOMAIN_BOOL,
                         !strcmp(r->operation_id, "set.intersection"), zdd_terminal);
        if (s == MESH_OK) {
            dd_publish(v);
            *out = v;
        } else
            mesh_value_release(v);
    } else if (m.kind == MESH_KIND_NUM_NAT)
        s = cardinality(c, a, out);
    else if (m.kind == MESH_KIND_NUM_BOOL)
        s = dd_eval(c, a, MESH_DOMAIN_BOOL, req, out);
    else {
        const MeshAttr *limit = mesh_native_attr(req, "limit", MESH_ATTR_U64);
        s = rows(c, a, m.layout[MESH_VECTOR_LENGTH], limit != NULL, limit ? limit->as.u64 : 1, out);
    }
    mesh_api_end_kernel(c);
    return s;
}

#define R(name, n, out) \
    {"S58", "S58.zdd." name ".v1", "set." name, n, {MESH_KIND_ZDD, MESH_KIND_ZDD}, \
     MESH_KIND_##out, MESH_PRECISION_EXACT, &mesh_zdd_module, false}
static const MeshBuiltinRoute routes[] = {
    R("union", 2, ZDD), R("intersection", 2, ZDD), R("count", 1, NUM_NAT),
    R("contains", 1, NUM_BOOL), R("witness", 1, U64_VECTOR), R("enumerate", 1, U64_VECTOR)};
const MeshNativeModule mesh_zdd_module = {.routes = routes,
                                          .route_count = sizeof routes / sizeof routes[0],
                                          .import = import_zdd,
                                          .probe = zdd_probe,
                                          .run = zdd_run,
                                          .axis = dd_axis};
