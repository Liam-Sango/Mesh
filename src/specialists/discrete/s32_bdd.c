/* S32 — ordered decision diagrams. */
/* Represent Boolean functions by reduced ordered binary decision diagrams with terminals 0 and 1.
 * Children must precede parents and move to later levels. Duplicate nodes and equal branches
 * are invalid. */
/* Apply admits up to (U+2)(V+2) pairs for U and V decision nodes. Linear uniqueness scans can
 * make work quadratic in this pair bound. */

#include "api/native.h"
#include "core/numeric.h"
#include <mesh/formats/structured_discrete.h>
#include <string.h>

enum { MESH_BDD_VARIABLES = 0, MESH_BDD_NODES = 1 };

typedef struct {
    size_t n, count, root, cap;
} Bdd;
static uint64_t *axes(Bdd *b)
{
    return (uint64_t *)(b + 1);
}
static MeshBddNode *nodes(Bdd *b)
{
    return (MeshBddNode *)(void *)(axes(b) + b->n);
}
static size_t level(const Bdd *b, size_t id)
{
    return id < 2 ? b->n : nodes((Bdd *)b)[id - 2].level;
}
static bool bytes_for(size_t n, size_t cap, size_t *out)
{
    size_t a, b;
    return mesh_api_mul_size(n, sizeof(uint64_t), &a) && mesh_api_mul_size(cap, sizeof(MeshBddNode), &b) &&
           mesh_api_add_size(a, b, &a) && mesh_api_add_size(a, sizeof(Bdd), out);
}
static MeshMetadata meta(size_t n, size_t cap)
{
    size_t bytes = 0;
    (void)bytes_for(n, cap, &bytes);
    MeshMetadata m = mesh_api_metadata(MESH_KIND_BDD, bytes, n, cap);
    m.layout[MESH_BDD_VARIABLES] = n;
    m.layout[MESH_BDD_NODES] = cap;
    m.info.domain = MESH_DOMAIN_BOOL;
    m.info.coefficient_bits_upper = 1;
    return m;
}
static MeshApiStatus make(MeshContext *c, size_t n, size_t cap, MeshValue **out)
{
    size_t bytes;
    if (!bytes_for(n, cap, &bytes))
        return MESH_RANGE;
    MeshMetadata m = meta(n, cap);
    MeshApiStatus s = mesh_native_new(c, &m, bytes, out);
    if (s == MESH_OK) {
        Bdd *b = (*out)->data.native.payload;
        b->n = n;
        b->count = 0;
        b->root = 0;
        b->cap = cap;
    }
    return s;
}
static MeshApiStatus import_bdd(MeshContext *c, const char *id, const void *arg, size_t size, MeshValue **out)
{
    if (strcmp(id, "bool.robdd@1"))
        return MESH_UNSUPPORTED;
    if (!arg || size != sizeof(MeshBddInput))
        return MESH_INVALID;
    const MeshBddInput *x = arg;
    size_t total, work, bytes, live;
    if ((x->axis_count && !x->axis_ids) || (x->node_count && !x->nodes) ||
        !mesh_api_add_size(x->node_count, 2, &total) || x->root >= total)
        return MESH_INVALID;
    if (x->axis_count > c->config.budget.max_terms || x->node_count > c->config.budget.max_terms)
        return MESH_BUDGET;
    if (!mesh_api_add_size(x->node_count, x->axis_count, &work) || !mesh_api_add_size(work, 1, &work) ||
        !mesh_api_mul_size(work, work, &work) || !mesh_api_mul_size(work, 8, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !bytes_for(x->axis_count, x->node_count, &bytes) ||
        !mesh_api_add_size(bytes, sizeof(MeshValue), &live))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_admit(c, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(c, work);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; s == MESH_OK && i < x->axis_count; i++)
        for (size_t j = 0; j < i; j++)
            if (x->axis_ids[i] == x->axis_ids[j]) {
                s = MESH_INVALID;
                break;
            }
    for (size_t i = 0; s == MESH_OK && i < x->node_count; i++) {
        MeshBddNode a = x->nodes[i];
        if (a.level >= x->axis_count || a.low >= i + 2 || a.high >= i + 2 || a.low == a.high ||
            (a.low >= 2 && x->nodes[a.low - 2].level <= a.level) ||
            (a.high >= 2 && x->nodes[a.high - 2].level <= a.level)) {
            s = MESH_INVALID;
            break;
        }
        for (size_t j = 0; j < i; j++)
            if (x->nodes[j].level == a.level && x->nodes[j].low == a.low && x->nodes[j].high == a.high) {
                s = MESH_INVALID;
                break;
            }
    }
    if (s == MESH_OK)
        s = make(c, x->axis_count, x->node_count, out);
    if (s == MESH_OK) {
        Bdd *b = (*out)->data.native.payload;
        b->count = x->node_count;
        b->root = x->root;
        if (b->n)
            memcpy(axes(b), x->axis_ids, b->n * sizeof(uint64_t));
        if (b->count)
            memcpy(nodes(b), x->nodes, b->count * sizeof(MeshBddNode));
    }
    mesh_api_end_kernel(c);
    return s;
}
/* Unique reduction; returned IDs always point to previously emitted children. */
static size_t unique(Bdd *b, size_t lev, size_t lo, size_t hi)
{
    if (lo == hi)
        return lo;
    for (size_t i = 0; i < b->count; i++) {
        MeshBddNode x = nodes(b)[i];
        if (x.level == lev && x.low == lo && x.high == hi)
            return i + 2;
    }
    if (b->count == b->cap)
        return SIZE_MAX;
    nodes(b)[b->count] = (MeshBddNode){lev, lo, hi};
    return b->count++ + 2;
}

static MeshApiStatus bdd_axis(const MeshValue *value, const char *space, size_t i, MeshAxisGroup *out)
{
    Bdd *b = value->data.native.payload;
    if (strcmp(space, "domain") || i >= b->n)
        return MESH_INVALID;
    *out = (MeshAxisGroup){axes(b)[i], 1, 2};
    return MESH_OK;
}

static void publish_count(MeshValue *value)
{
    const Bdd *b = value->data.native.payload;
    value->meta.layout[MESH_BDD_NODES] = b->count;
    value->meta.info.terms_upper = b->count;
}

/* A unary rewrite can bypass a branch, or inherit unused import nodes.
 * Mark reachable IDs in reverse topological order, then renumber forward. */
static void prune(Bdd *b, size_t *map)
{
    memset(map, 0, (b->count + 2) * sizeof *map);
    map[b->root] = 1;
    MeshBddNode *table = nodes(b);
    for (size_t i = b->count + 2; i-- > 2;)
        if (map[i]) {
            map[table[i - 2].low] = 1;
            map[table[i - 2].high] = 1;
        }
    map[0] = 0;
    map[1] = 1;
    size_t kept = 0;
    for (size_t i = 0; i < b->count; ++i)
        if (map[i + 2]) {
            MeshBddNode node = table[i];
            table[kept] = (MeshBddNode){node.level, map[node.low], map[node.high]};
            map[i + 2] = kept++ + 2;
        }
    b->count = kept;
    b->root = map[b->root];
}

/* A child pair always advances past the selected decision level. One
 * pending pair per axis, plus a terminal pair, bounds the traversal stack. */
static MeshApiStatus apply(Bdd *a, Bdd *b, Bdd *z, bool is_and, size_t *map, size_t *stack)
{
    const size_t na = a->count + 2, nb = b->count + 2;
    const size_t absorbing = is_and ? 0 : 1;
    memset(map, 0xff, na * nb * sizeof *map);
    const size_t root = a->root * nb + b->root;
    size_t depth = 1;
    stack[0] = root;
    while (depth) {
        const size_t pair = stack[depth - 1], i = pair / nb, j = pair % nb;
        if (i == absorbing || j == absorbing) {
            map[pair] = absorbing;
        } else if (i < 2 && j < 2) {
            map[pair] = !absorbing;
        } else {
            const size_t la = level(a, i), lb = level(b, j), lev = la < lb ? la : lb;
            const MeshBddNode x = la == lev ? nodes(a)[i - 2] : (MeshBddNode){0, i, i};
            const MeshBddNode y = lb == lev ? nodes(b)[j - 2] : (MeshBddNode){0, j, j};
            const size_t lo = x.low * nb + y.low, hi = x.high * nb + y.high;
            if (map[lo] == SIZE_MAX) {
                stack[depth++] = lo;
                continue;
            }
            if (map[hi] == SIZE_MAX) {
                stack[depth++] = hi;
                continue;
            }
            map[pair] = unique(z, lev, map[lo], map[hi]);
            if (map[pair] == SIZE_MAX)
                return MESH_BUDGET;
        }
        --depth;
    }
    z->root = map[root];
    return MESH_OK;
}

static MeshApiStatus bdd_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                               const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const char *op = r->operation_id;
    size_t n = in[0]->layout[MESH_BDD_VARIABLES], u = in[0]->layout[MESH_BDD_NODES], v = 0, pairs = 0,
           cap = u, work, live, bytes, t;
    bool binary = !strcmp(op, "predicate.and") || !strcmp(op, "predicate.or"),
         eval = !strcmp(op, "function.evaluate"), count = !strcmp(op, "constraints.count"),
         witness = !strcmp(op, "constraints.witness"), condition = !strcmp(op, "function.condition");
    if (binary) {
        if (req->attr_count || n != in[1]->layout[MESH_BDD_VARIABLES])
            return MESH_INVALID;
        v = in[1]->layout[MESH_BDD_NODES];
        if (!mesh_api_add_size(u, 2, &u) || !mesh_api_add_size(v, 2, &v) || !mesh_api_mul_size(u, v, &pairs))
            return MESH_RANGE;
        cap = pairs;
    } else if (eval) {
        const MeshAttr *a = mesh_native_attr(req, "input", MESH_ATTR_U64_LIST);
        if (req->attr_count != 1 || !a || a->as.u64_list.length != n || (n && !a->as.u64_list.data))
            return MESH_INVALID;
    } else if (condition) {
        if (req->attr_count != 2 || !mesh_native_attr(req, "axis", MESH_ATTR_U64) ||
            !mesh_native_attr(req, "value", MESH_ATTR_BOOL))
            return MESH_INVALID;
    } else if (req->attr_count)
        return MESH_INVALID;
    if (!bytes_for(n, cap, &bytes) || !mesh_api_add_size(cap, n, &t) || !mesh_api_add_size(t, 8, &t) ||
        !mesh_api_mul_size(t, t, &work) || !mesh_api_mul_size(work, 64, &work) ||
        !mesh_api_add_size(work, 16384, &work) || !mesh_api_mul_size(t, 128, &live) ||
        !mesh_api_add_size(live, bytes, &live) || !mesh_api_add_size(live, 16384, &live))
        return MESH_RANGE;
    if (count) {
        size_t bits, scalarwork, scratch, heap, numbytes;
        if (!mesh_api_add_size(n, 1, &bits) ||
            !mesh_num_bound(MESH_DOMAIN_NAT, bits, &scalarwork, &scratch) ||
            !mesh_num_heap_bound(MESH_DOMAIN_NAT, bits, u + 4, &heap) ||
            !mesh_api_mul_size(u + 4, sizeof(MeshNum), &numbytes) || !mesh_api_add_size(live, heap, &live) ||
            !mesh_api_add_size(live, numbytes, &live) || !mesh_api_add_size(live, scratch, &live) ||
            !mesh_api_mul_size(work, scalarwork, &work))
            return MESH_RANGE;
        *out = mesh_native_scalar_metadata(MESH_DOMAIN_NAT, bits);
    } else if (eval)
        *out = mesh_native_scalar_metadata(MESH_DOMAIN_BOOL, 1);
    else if (witness) {
        if (!mesh_api_mul_size(n, sizeof(uint64_t), &bytes))
            return MESH_RANGE;
        *out = mesh_api_metadata(MESH_KIND_U64_VECTOR, bytes, 0, 0);
        out->layout[MESH_VECTOR_LENGTH] = n;
    } else
        *out = meta(n, cap);
    bound->work = work;
    bound->live_bytes = live;
    return MESH_OK;
}
static MeshApiStatus bdd_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *mi[] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata mo;
    MeshApiBound bound;
    MeshApiStatus s = bdd_probe(r, mi, req, &mo, &bound);
    if (s != MESH_OK)
        return s;
    size_t cap = mo.layout[MESH_BDD_NODES];
    if (mo.kind == MESH_KIND_BDD && cap > c->config.budget.max_terms)
        return MESH_BUDGET;
    if (mo.kind == MESH_KIND_NUM_NAT &&
        mo.info.coefficient_bits_upper > c->config.budget.max_coefficient_bits)
        return MESH_BUDGET;
    s = mesh_api_admit(c, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(c, bound.work);
    if (s != MESH_OK)
        return s;
    Bdd *a = in[0]->data.native.payload;
    const char *op = r->operation_id;
    size_t n = a->n;
    bool binary = !strcmp(op, "predicate.and") || !strcmp(op, "predicate.or");
    if (binary) {
        Bdd *b = in[1]->data.native.payload;
        for (size_t i = 0; i < n; i++)
            if (axes(a)[i] != axes(b)[i]) {
                s = MESH_INVALID;
                goto done;
            }
        /* Each pair of nodes, including both terminals, identifies one subproblem. Memoization uses
         * the first part of the allocation. The remaining slots form the explicit traversal stack. */
        const size_t pairs = (a->count + 2) * (b->count + 2);
        const size_t bytes = (pairs + n + 1) * sizeof(size_t);
        void *mem = NULL;
        s = mesh_api_alloc(c, bytes, &mem);
        if (s != MESH_OK)
            goto done;
        size_t *map = mem;
        MeshValue *result = NULL;
        s = make(c, n, cap, &result);
        if (s != MESH_OK) {
            mesh_api_free(c, mem, bytes);
            goto done;
        }
        Bdd *z = result->data.native.payload;
        if (n)
            memcpy(axes(z), axes(a), n * sizeof(uint64_t));
        s = apply(a, b, z, !strcmp(op, "predicate.and"), map, map + pairs);
        if (s == MESH_OK) {
            publish_count(result);
            *out = result;
        } else
            mesh_value_release(result);
        mesh_api_free(c, mem, bytes);
    } else if (!strcmp(op, "predicate.not") || !strcmp(op, "function.condition")) {
        bool condition = !strcmp(op, "function.condition"), val = false;
        size_t axis = SIZE_MAX;
        if (condition) {
            uint64_t id = mesh_native_attr(req, "axis", MESH_ATTR_U64)->as.u64;
            val = mesh_native_attr(req, "value", MESH_ATTR_BOOL)->as.boolean;
            for (size_t i = 0; i < n; i++)
                if (axes(a)[i] == id) {
                    axis = i;
                    break;
                }
            if (axis == SIZE_MAX) {
                s = MESH_INVALID;
                goto done;
            }
        }
        size_t bytes = (a->count + 2) * sizeof(size_t);
        void *mem = NULL;
        s = mesh_api_alloc(c, bytes, &mem);
        if (s != MESH_OK)
            goto done;
        size_t *map = mem;
        map[0] = condition ? 0 : 1;
        map[1] = condition ? 1 : 0;
        MeshValue *result = NULL;
        s = make(c, n, cap, &result);
        if (s == MESH_OK) {
            Bdd *z = result->data.native.payload;
            if (n)
                memcpy(axes(z), axes(a), n * sizeof(uint64_t));
            for (size_t i = 0; i < a->count; i++) {
                MeshBddNode x = nodes(a)[i];
                size_t k = x.level == axis ? (val ? map[x.high] : map[x.low])
                                           : unique(z, x.level, map[x.low], map[x.high]);
                if (k == SIZE_MAX) {
                    s = MESH_BUDGET;
                    break;
                }
                map[i + 2] = k;
            }
            if (s == MESH_OK) {
                z->root = map[a->root];
                prune(z, map);
                publish_count(result);
                *out = result;
            } else
                mesh_value_release(result);
        }
        mesh_api_free(c, mem, bytes);
    } else if (!strcmp(op, "function.evaluate")) {
        const MeshAttr *attr = mesh_native_attr(req, "input", MESH_ATTR_U64_LIST);
        const uint64_t *point = attr->as.u64_list.data;
        for (size_t i = 0; i < n; i++)
            if (point[i] > 1) {
                s = MESH_INVALID;
                goto done;
            }
        size_t id = a->root;
        while (id >= 2) {
            MeshBddNode x = nodes(a)[id - 2];
            id = point[x.level] ? x.high : x.low;
        }
        MeshNum z = {0};
        s = mesh_num_u64(c, MESH_DOMAIN_BOOL, id, &z);
        if (s == MESH_OK)
            s = mesh_native_number(c, MESH_DOMAIN_BOOL, &z, out);
        mesh_num_clear(c, &z);
    } else if (!strcmp(op, "constraints.witness")) {
        if (!a->root) {
            s = MESH_INVALID;
            goto done;
        }
        size_t bytes = n * sizeof(uint64_t);
        void *mem = NULL;
        s = mesh_api_alloc(c, bytes, &mem);
        if (s != MESH_OK)
            goto done;
        uint64_t *result = mem;
        if (bytes)
            memset(result, 0, bytes);
        size_t id = a->root;
        while (id >= 2) {
            MeshBddNode x = nodes(a)[id - 2];
            if (x.low)
                id = x.low;
            else {
                result[x.level] = 1;
                id = x.high;
            }
        }
        s = mesh_native_u64_vector(c, result, n, out);
        mesh_api_free(c, mem, bytes);
    } else {
        /* Nodes reference earlier children. Count from the terminals up and include the choices for
         * variables skipped by a reduced edge. */
        size_t count = a->count + 2, bytes = count * sizeof(MeshNum);
        void *mem = NULL;
        s = mesh_api_alloc(c, bytes, &mem);
        if (s != MESH_OK)
            goto done;
        MeshNum *nums = mem;
        memset(nums, 0, bytes);
        s = mesh_num_u64(c, MESH_DOMAIN_NAT, 1, &nums[1]);
        for (size_t i = 0; i < a->count && s == MESH_OK; i++) {
            MeshBddNode x = nodes(a)[i];
            MeshNum lo = {0}, hi = {0};
            s = mesh_num_shift(c, &nums[x.low], level(a, x.low) - x.level - 1, &lo);
            if (s == MESH_OK)
                s = mesh_num_shift(c, &nums[x.high], level(a, x.high) - x.level - 1, &hi);
            if (s == MESH_OK)
                s = mesh_num_add(c, MESH_DOMAIN_NAT, &lo, &hi, &nums[i + 2]);
            mesh_num_clear(c, &lo);
            mesh_num_clear(c, &hi);
        }
        MeshNum result = {0};
        if (s == MESH_OK)
            s = mesh_num_shift(c, &nums[a->root], level(a, a->root), &result);
        if (s == MESH_OK)
            s = mesh_native_number(c, MESH_DOMAIN_NAT, &result, out);
        mesh_num_clear(c, &result);
        for (size_t i = 0; i < count; i++)
            mesh_num_clear(c, &nums[i]);
        mesh_api_free(c, mem, bytes);
    }
done:
    mesh_api_end_kernel(c);
    return s;
}
extern const MeshNativeModule mesh_bdd_module;
#define R(name, op, n, out)                                                                                  \
    {"S32",                                                                                                  \
     "S32.robdd." name ".v1",                                                                                \
     op,                                                                                                     \
     n,                                                                                                      \
     {MESH_KIND_BDD, MESH_KIND_BDD},                                                                         \
     MESH_KIND_##out,                                                                                        \
     MESH_PRECISION_EXACT,                                                                                   \
     &mesh_bdd_module,                                                                                       \
     false}
static const MeshBuiltinRoute routes[] = {R("and", "predicate.and", 2, BDD),
                                          R("or", "predicate.or", 2, BDD),
                                          R("not", "predicate.not", 1, BDD),
                                          R("condition", "function.condition", 1, BDD),
                                          R("evaluate", "function.evaluate", 1, NUM_BOOL),
                                          R("count", "constraints.count", 1, NUM_NAT),
                                          R("witness", "constraints.witness", 1, U64_VECTOR)};
const MeshNativeModule mesh_bdd_module = {.routes = routes,
                                          .route_count = sizeof routes / sizeof routes[0],
                                          .import = import_bdd,
                                          .probe = bdd_probe,
                                          .run = bdd_run,
                                          .axis = bdd_axis};
