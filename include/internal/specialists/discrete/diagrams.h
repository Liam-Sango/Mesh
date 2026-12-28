#ifndef MESH_INTERNAL_DISCRETE_DIAGRAMS_H
#define MESH_INTERNAL_DISCRETE_DIAGRAMS_H

#include "api/native.h"
#include "core/numeric.h"
#include <mesh/formats/diagrams.h>
#include <string.h>

/* Terminals have level n. Numeric terminals may be interleaved with decisions
 * in an apply result, but children still precede their parents. */
typedef struct {
    MeshBddNode edge;
    MeshNum number;
    size_t head, next; /* one-based chains, zero means end */
} DiagramCell;
/* Cells occupy the capacity-sized region, followed by axis labels.
 * Publishing updates used-cell metadata while labels stay at capacity. */
typedef struct {
    size_t n, used, root, capacity;
    DiagramCell cells[];
} Diagram;

enum { DD_AXES, DD_CELLS, DD_LEAVES };
static inline uint64_t *dd_axes(Diagram *d)
{
    return (uint64_t *)(void *)(d->cells + d->capacity);
}

static inline MeshApiStatus dd_axis(const MeshValue *v, const char *name, size_t i, MeshAxisGroup *out)
{
    Diagram *d = v->data.native.payload;
    if (strcmp(name, "domain") || i >= d->n)
        return MESH_INVALID;
    *out = (MeshAxisGroup){dd_axes(d)[i], 1, 2};
    return MESH_OK;
}

static inline bool dd_add(size_t a, size_t b, size_t *z)
{
    return mesh_api_add_size(a, b, z);
}
static inline bool dd_mul(size_t a, size_t b, size_t *z)
{
    return mesh_api_mul_size(a, b, z);
}

static inline bool dd_meta(MeshDomain domain, size_t n, size_t cap, size_t leaves, size_t bits,
                           MeshMetadata *out, size_t *payload)
{
    size_t labels, heap, bytes;
    if (!dd_mul(n, sizeof(uint64_t), &labels) || !dd_mul(cap, sizeof(DiagramCell), &bytes) ||
        !dd_add(bytes, labels, &bytes) || !dd_add(bytes, sizeof(Diagram), payload) ||
        !mesh_num_heap_bound(domain, bits, leaves, &heap) || !dd_add(*payload, heap, &bytes))
        return false;
    *out = mesh_api_metadata(domain == MESH_DOMAIN_BOOL ? MESH_KIND_ZDD : MESH_KIND_ADD, bytes, n, cap);
    out->layout[DD_AXES] = n;
    out->layout[DD_CELLS] = cap;
    out->layout[DD_LEAVES] = leaves;
    out->info.domain = domain;
    out->info.coefficient_bits_upper = bits;
    return out->info.bounds_known;
}

/* Include a dense pair map, a traversal stack, numeric temporaries and
 * retained coefficients. Charge worst-case hash collisions at every entry,
 * including scans of canonical limbs. */
static inline bool dd_cost(size_t n, size_t cells, size_t unique, MeshDomain domain, size_t bits,
                           size_t operations, MeshApiBound *b)
{
    size_t slots, scans, scalar, scratch, heap;
    return dd_add(n, cells, &slots) && dd_add(slots, 16, &slots) &&
           dd_mul(slots, 512, &b->live_bytes) && dd_mul(slots, 512, &b->work) &&
           dd_mul(unique, unique, &scans) && dd_mul(scans, bits / 8 + 16, &scans) &&
           dd_add(b->work, scans, &b->work) && mesh_num_bound(domain, bits, &scalar, &scratch) &&
           dd_mul(operations, scalar, &scalar) && dd_add(b->work, scalar, &b->work) &&
           dd_add(b->live_bytes, scratch, &b->live_bytes) &&
           mesh_num_heap_bound(domain, bits, slots, &heap) && dd_mul(heap, 3, &heap) &&
           dd_add(b->live_bytes, heap, &b->live_bytes);
}

static inline MeshApiStatus dd_begin(MeshContext *c, MeshApiBound b, size_t cells, size_t bits)
{
    if (cells > c->config.budget.max_terms || bits > c->config.budget.max_coefficient_bits)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_admit(c, b.work, b.live_bytes);
    return s == MESH_OK ? mesh_api_begin_kernel(c, b.work) : s;
}

static inline MeshApiStatus dd_create(MeshContext *c, const MeshMetadata *m, size_t bytes,
                                      const uint64_t *axes, MeshValue **out)
{
    MeshApiStatus s = mesh_native_new(c, m, bytes, out);
    if (s != MESH_OK)
        return s;
    Diagram *d = (*out)->data.native.payload;
    d->n = m->layout[DD_AXES];
    d->capacity = m->layout[DD_CELLS];
    if (d->n)
        memcpy(dd_axes(d), axes, d->n * sizeof(uint64_t));
    if (m->kind == MESH_KIND_ZDD) {
        d->cells[0].edge.level = d->cells[1].edge.level = d->n;
        d->used = 2;
    }
    return MESH_OK;
}

static inline void dd_publish(MeshValue *v)
{
    Diagram *d = v->data.native.payload;
    v->meta.info.terms_upper = v->meta.layout[DD_CELLS] = d->used;
    size_t leaves = 0, bytes = v->data.native.bytes;
    for (size_t i = 0; i < d->used; ++i)
        if (d->cells[i].edge.level == d->n) {
            ++leaves;
            bytes += mesh_num_heap_bytes(&d->cells[i].number);
        }
    v->meta.layout[DD_LEAVES] = leaves;
    v->meta.retained_bytes = v->meta.retained_bytes - v->meta.info.stored_bytes + bytes;
    v->meta.info.stored_bytes = bytes;
}

static inline bool dd_order(size_t n, const uint64_t *axes, size_t leaves, size_t count,
                            const MeshBddNode *nodes)
{
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < i; ++j)
            if (axes[i] == axes[j])
                return false;
    for (size_t i = 0; i < count; ++i) {
        MeshBddNode x = nodes[i];
        if (x.level >= n || x.low >= leaves + i || x.high >= leaves + i ||
            (x.low >= leaves && nodes[x.low - leaves].level <= x.level) ||
            (x.high >= leaves && nodes[x.high - leaves].level <= x.level))
            return false;
    }
    return true;
}

/* Hash collisions never establish identity. Always compare the full key.
 * Each cell contributes one bucket even when reduction leaves it unused. */
static inline size_t dd_insert(Diagram *d, size_t bucket)
{
    const size_t id = d->used++;
    d->cells[id].next = d->cells[bucket].head;
    d->cells[bucket].head = id + 1;
    return id;
}

static inline size_t dd_node(Diagram *d, bool zdd, size_t level, size_t low, size_t high)
{
    if (zdd ? high == 0 : low == high)
        return low;
    size_t bucket = ((level * 257u + low) * 65537u + high) % d->capacity;
    for (size_t link = d->cells[bucket].head; link; link = d->cells[link - 1].next) {
        size_t i = link - 1;
        MeshBddNode x = d->cells[i].edge;
        if (x.level == level && x.low == low && x.high == high)
            return i;
    }
    d->cells[d->used].edge = (MeshBddNode){level, low, high};
    return dd_insert(d, bucket);
}

static inline bool dd_point(const MeshRequest *req, size_t n)
{
    const MeshAttr *a = mesh_native_attr(req, "input", MESH_ATTR_U64_LIST);
    return req->attr_count == 1 && a && a->as.u64_list.length == n && (!n || a->as.u64_list.data);
}

static inline MeshApiStatus dd_eval(MeshContext *c, Diagram *d, MeshDomain domain,
                                    const MeshRequest *req, MeshValue **out)
{
    const uint64_t *p = mesh_native_attr(req, "input", MESH_ATTR_U64_LIST)->as.u64_list.data;
    size_t id = d->root;
    for (size_t k = 0; k < d->n; ++k) {
        MeshBddNode x = d->cells[id].edge;
        if (p[k] > 1)
            return MESH_INVALID;
        if (x.level == k)
            id = p[k] ? x.high : x.low;
        else if (domain == MESH_DOMAIN_BOOL && p[k])
            id = 0;
    }
    if (domain != MESH_DOMAIN_BOOL)
        return mesh_native_number(c, domain, &d->cells[id].number, out);
    MeshNum v = {0};
    MeshApiStatus s = mesh_num_u64(c, domain, id, &v);
    if (s == MESH_OK)
        s = mesh_native_number(c, domain, &v, out);
    mesh_num_clear(c, &v);
    return s;
}

typedef MeshApiStatus (*DiagramTerminal)(MeshContext *, Diagram *, Diagram *, Diagram *, size_t, size_t,
                                         MeshDomain, bool, size_t *);

/* As in S32, each pending child strictly advances the level. ZDD high
 * cofactors at a missing axis are empty, even at the unit terminal. */
static inline MeshApiStatus dd_apply(MeshContext *c, Diagram *a, Diagram *b, Diagram *z, MeshDomain domain,
                                     bool product, DiagramTerminal terminal)
{
    const bool zdd = domain == MESH_DOMAIN_BOOL;
    const size_t width = b->used, pairs = a->used * width;
    const size_t bytes = (pairs + a->n + 1) * sizeof(size_t);
    void *mem = NULL;
    MeshApiStatus s = mesh_api_alloc(c, bytes, &mem);
    if (s != MESH_OK)
        return s;
    size_t *memo = mem, *stack = memo + pairs;
    memset(memo, 0xff, pairs * sizeof *memo);
    size_t depth = 1;
    stack[0] = a->root * width + b->root;
    while (depth && s == MESH_OK) {
        size_t k = stack[depth - 1], i = k / width, j = k % width;
        MeshBddNode x = a->cells[i].edge, y = b->cells[j].edge;
        size_t level = x.level < y.level ? x.level : y.level;
        if (level == a->n)
            s = terminal(c, a, b, z, i, j, domain, product, &memo[k]);
        else {
            if (x.level != level)
                x = (MeshBddNode){level, i, zdd ? 0 : i};
            if (y.level != level)
                y = (MeshBddNode){level, j, zdd ? 0 : j};
            size_t lo = x.low * width + y.low, hi = x.high * width + y.high;
            if (memo[lo] == SIZE_MAX || memo[hi] == SIZE_MAX) {
                stack[depth++] = memo[lo] == SIZE_MAX ? lo : hi;
                continue;
            }
            memo[k] = dd_node(z, zdd, level, memo[lo], memo[hi]);
        }
        --depth;
    }
    z->root = memo[stack[0]];
    mesh_api_free(c, mem, bytes);
    return s;
}
#endif
