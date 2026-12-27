/* S36 — finite graph reachability. */
/* Find reachable vertices, a shortest unweighted witness or strongly connected components in a
 * directed graph. Use valid CSR offsets and endpoints. Cycles and repeated edges are allowed.
 * The source reaches itself. */
/* Breadth-first search and component labeling each take O(V+E) work and space, plus explicit
 * output. */

#include "api/native.h"
#include <mesh/formats/structured_discrete.h>
#include <string.h>

enum { MESH_GRAPH_VERTICES = 0, MESH_GRAPH_EDGES = 1 };

typedef struct {
    size_t n, e;
} Graph;
static size_t *offsets(Graph *g)
{
    return (size_t *)(g + 1);
}
static size_t *edges(Graph *g)
{
    return offsets(g) + g->n + 1;
}
static bool workspace_bytes(size_t vertices, size_t edges_count, size_t *bytes)
{
    size_t indices, result;
    return mesh_api_mul_size(vertices, 7, &indices) && mesh_api_add_size(indices, edges_count, &indices) &&
           mesh_api_add_size(indices, 2, &indices) && mesh_api_mul_size(indices, sizeof(size_t), &indices) &&
           mesh_api_mul_size(vertices, sizeof(uint64_t), &result) &&
           mesh_api_add_size(indices, result, bytes) && mesh_api_add_size(*bytes, _Alignof(uint64_t), bytes);
}
static bool graph_add_work(size_t count, size_t units, size_t *total)
{
    size_t work;
    return mesh_api_mul_size(count, units, &work) && mesh_api_add_size(*total, work, total);
}
static MeshApiStatus import_graph(MeshContext *c, const char *id, const void *arg, size_t size,
                                  MeshValue **out)
{
    if (strcmp(id, "graph.csr@1"))
        return MESH_UNSUPPORTED;
    if (!arg || size != sizeof(MeshGraphCsrInput))
        return MESH_INVALID;
    const MeshGraphCsrInput *x = arg;
    size_t count, copied, bytes, live, work = 512;
    if (!x->offsets || (x->edge_count && !x->destinations))
        return MESH_INVALID;
    if (x->vertex_count > c->config.budget.max_terms || x->edge_count > c->config.budget.max_terms)
        return MESH_BUDGET;
    if (!mesh_api_add_size(x->vertex_count, 1, &count) || !mesh_api_add_size(count, x->edge_count, &count) ||
        !mesh_api_mul_size(count, sizeof(size_t), &copied) ||
        !mesh_api_add_size(copied, sizeof(Graph), &bytes) || !mesh_api_add_size(work, bytes, &work) ||
        !mesh_api_add_size(work, copied, &work) || !graph_add_work(x->vertex_count, 24, &work) ||
        !graph_add_work(x->edge_count, 12, &work) || !mesh_api_add_size(bytes, sizeof(MeshValue), &live))
        return MESH_RANGE;
    /* Charge the retained payload clear and CSR copy by byte, plus
     * the indexed validation and loop control for offsets and edges. */
    MeshApiStatus s = mesh_api_admit(c, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(c, work);
    if (s != MESH_OK)
        return s;
    if (x->offsets[0] != 0 || x->offsets[x->vertex_count] != x->edge_count)
        s = MESH_INVALID;
    for (size_t i = 0; s == MESH_OK && i < x->vertex_count; ++i)
        if (x->offsets[i] > x->offsets[i + 1] || x->offsets[i + 1] > x->edge_count)
            s = MESH_INVALID;
    for (size_t i = 0; s == MESH_OK && i < x->edge_count; ++i)
        if (x->destinations[i] >= x->vertex_count)
            s = MESH_INVALID;
    if (s == MESH_OK) {
        MeshMetadata m = mesh_api_metadata(MESH_KIND_GRAPH_CSR, bytes, 0, x->edge_count);
        m.layout[MESH_GRAPH_VERTICES] = x->vertex_count;
        m.layout[MESH_GRAPH_EDGES] = x->edge_count;
        m.info.domain = MESH_DOMAIN_BOOL;
        s = mesh_native_new(c, &m, bytes, out);
        if (s == MESH_OK) {
            Graph *g = (*out)->data.native.payload;
            g->n = x->vertex_count;
            g->e = x->edge_count;
            memcpy(offsets(g), x->offsets, (g->n + 1) * sizeof(size_t));
            if (g->e)
                memcpy(edges(g), x->destinations, g->e * sizeof(size_t));
        }
    }
    mesh_api_end_kernel(c);
    return s;
}
static MeshApiStatus reachability_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                        const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    size_t n = in[0]->layout[MESH_GRAPH_VERTICES], e = in[0]->layout[MESH_GRAPH_EDGES], work = 512, scratch,
           len, payload;
    bool scc = !strcmp(r->operation_id, "graph.scc");
    bool path = !strcmp(r->operation_id, "graph.witness_path");
    const MeshAttr *source = mesh_native_attr(req, "source", MESH_ATTR_U64);
    const MeshAttr *target = mesh_native_attr(req, "target", MESH_ATTR_U64);
    if (scc ? req->attr_count != 0
            : (req->attr_count != (path ? 2u : 1u) || !source || source->as.u64 >= n ||
               (path && (!target || target->as.u64 >= n))))
        return MESH_INVALID;
    len = path || scc ? n : n / 64 + (n % 64 != 0);
    if (!workspace_bytes(n, e, &scratch) || !mesh_api_mul_size(len, sizeof(uint64_t), &payload) ||
        !mesh_api_add_size(work, scratch, &work) || !graph_add_work(payload ? payload : 1, 2, &work))
        return MESH_RANGE;
    /* In addition to clearing scratch and initializing/copying the
     * retained result, BFS visits each vertex and edge at most once.
     * Count the parent initialization, queue and index steps, and the
     * output sweep. Path recovery adds a parent walk and reversal. SCC
     * makes two reverse-graph construction sweeps, then at most one
     * forward and reverse DFS edge visit each; include stack setup,
     * index and push/pop steps, component labeling and output. */
    if (!graph_add_work(n, scc ? 160 : path ? 64 : 40, &work) || !graph_add_work(e, scc ? 128 : 32, &work))
        return MESH_RANGE;
    if (scc) {
        /* Reverse cursors copy n+1 indices, then the visited array clears n. */
        if (!graph_add_work(n, 2 * sizeof(size_t), &work) || !mesh_api_add_size(work, sizeof(size_t), &work))
            return MESH_RANGE;
    } else if (!path && !mesh_api_add_size(work, payload, &work)) { /* Clear the bitset in scratch. */
        return MESH_RANGE;
    }
    *out = mesh_api_metadata(MESH_KIND_U64_VECTOR, payload, 0, 0);
    out->layout[MESH_VECTOR_LENGTH] = len;
    b->work = work;
    return mesh_api_add_size(scratch, out->retained_bytes, &b->live_bytes) ? MESH_OK : MESH_RANGE;
}
static MeshApiStatus reachability_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *m[] = {&in[0]->meta};
    MeshMetadata om;
    MeshApiBound b;
    Graph *g = in[0]->data.native.payload;
    size_t n = g->n, e = g->e, bytes;
    if (!workspace_bytes(n, e, &bytes))
        return MESH_RANGE;
    MeshApiStatus s = reachability_probe(r, m, req, &om, &b);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(c, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(c, b.work);
    if (s != MESH_OK)
        return s;
    void *mem = NULL;
    s = mesh_api_alloc(c, bytes, &mem);
    if (s != MESH_OK)
        goto done;
    memset(mem, 0, bytes);
    size_t *a = mem, *b1 = a + n, *c1 = b1 + n, *d = c1 + n, *rev = d + n, *re = rev + n + 1, *cur = re + e,
           *extra = cur + n + 1;
    uintptr_t p = (uintptr_t)(extra + n);
    p += (_Alignof(uint64_t) - p % _Alignof(uint64_t)) % _Alignof(uint64_t);
    uint64_t *result = (uint64_t *)p;
    bool scc = !strcmp(r->operation_id, "graph.scc"), path = !strcmp(r->operation_id, "graph.witness_path");
    if (!scc) {
        size_t source = (size_t)mesh_native_attr(req, "source", MESH_ATTR_U64)->as.u64;
        for (size_t i = 0; i < n; i++)
            a[i] = SIZE_MAX;
        size_t head = 0, tail = 0;
        a[source] = source;
        b1[tail++] = source;
        while (head < tail) {
            size_t v = b1[head++];
            for (size_t j = offsets(g)[v]; j < offsets(g)[v + 1]; j++) {
                size_t w = edges(g)[j];
                if (a[w] == SIZE_MAX) {
                    a[w] = v;
                    b1[tail++] = w;
                }
            }
        }
        if (path) {
            size_t v = (size_t)mesh_native_attr(req, "target", MESH_ATTR_U64)->as.u64, len = 0;
            if (a[v] == SIZE_MAX)
                s = MESH_INVALID;
            else {
                for (;;) {
                    c1[len++] = v;
                    if (v == source)
                        break;
                    v = a[v];
                }
                for (size_t i = 0; i < len / 2; i++) {
                    size_t z = c1[i];
                    c1[i] = c1[len - 1 - i];
                    c1[len - 1 - i] = z;
                }
                for (size_t i = 0; i < len; i++)
                    result[i] = (uint64_t)c1[i];
                s = mesh_native_u64_vector(c, result, len, out);
            }
        } else {
            size_t words = n / 64 + (n % 64 != 0);
            uint64_t *bits = result;
            memset(bits, 0, words * sizeof(*bits));
            for (size_t i = 0; i < n; i++)
                if (a[i] != SIZE_MAX)
                    bits[i / 64] |= UINT64_C(1) << (i % 64);
            s = mesh_native_u64_vector(c, bits, words, out);
        }
    } else {
        for (size_t i = 0; i < e; i++)
            rev[edges(g)[i] + 1]++;
        for (size_t i = 0; i < n; i++)
            rev[i + 1] += rev[i];
        memcpy(cur, rev, (n + 1) * sizeof(size_t));
        for (size_t v = 0; v < n; v++)
            for (size_t j = offsets(g)[v]; j < offsets(g)[v + 1]; j++)
                re[cur[edges(g)[j]]++] = v;
        size_t order = 0;
        for (size_t start = 0; start < n; start++)
            if (!a[start]) {
                size_t top = 0;
                b1[top] = start;
                c1[top++] = offsets(g)[start];
                a[start] = 1;
                while (top) {
                    size_t v = b1[top - 1], *j = &c1[top - 1];
                    if (*j < offsets(g)[v + 1]) {
                        size_t w = edges(g)[(*j)++];
                        if (!a[w]) {
                            a[w] = 1;
                            b1[top] = w;
                            c1[top++] = offsets(g)[w];
                        }
                    } else {
                        d[order++] = v;
                        top--;
                    }
                }
            }
        memset(a, 0, n * sizeof(size_t));
        size_t label = 0;
        while (order) {
            size_t v = d[--order];
            if (a[v])
                continue;
            size_t top = 0;
            b1[top++] = v;
            a[v] = 1;
            while (top) {
                v = b1[--top];
                extra[v] = label;
                for (size_t j = rev[v]; j < rev[v + 1]; j++) {
                    size_t w = re[j];
                    if (!a[w]) {
                        a[w] = 1;
                        b1[top++] = w;
                    }
                }
            }
            label++;
        }
        for (size_t i = 0; i < n; i++)
            result[i] = (uint64_t)extra[i];
        s = mesh_native_u64_vector(c, result, n, out);
    }
    mesh_api_free(c, mem, bytes);
done:
    mesh_api_end_kernel(c);
    return s;
}
#define R(name)                                                                                              \
    {"S36",                                                                                                  \
     "S36.csr." name ".v1",                                                                                  \
     "graph." name,                                                                                          \
     1,                                                                                                      \
     {MESH_KIND_GRAPH_CSR},                                                                                  \
     MESH_KIND_U64_VECTOR,                                                                                   \
     MESH_PRECISION_EXACT,                                                                                   \
     &mesh_structured_discrete_module,                                                                       \
     false}
extern const MeshNativeModule mesh_structured_discrete_module;
static const MeshBuiltinRoute routes[] = {R("reachability"), R("witness_path"), R("scc")};
const MeshNativeModule mesh_structured_discrete_module = {.routes = routes,
                                                          .route_count = sizeof routes / sizeof routes[0],
                                                          .import = import_graph,
                                                          .probe = reachability_probe,
                                                          .run = reachability_run};
