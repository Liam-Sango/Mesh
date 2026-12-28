#ifndef MESH_INTERNAL_DENSE_POLY_H
#define MESH_INTERNAL_DENSE_POLY_H

/* S76 and S77 share exact arithmetic, checked scratch storage and canonical
 * dense vectors. No partial output or scratch cell escapes a failed call. */
#include "api/native.h"
#include "core/vector.h"
#include <limits.h>
#include <string.h>

#define POLY_TRY(call)                                                                                      \
    do {                                                                                                    \
        MeshApiStatus status_ = (call);                                                                      \
        if (status_ != MESH_OK)                                                                             \
            return status_;                                                                                 \
    } while (0)

typedef struct {
    MeshContext *ctx;
    size_t bits, count;
    MeshNum *cells;
    MeshNum index, product;
} DensePoly;

typedef MeshApiStatus (*PolyOperation)(MeshContext *, MeshDomain, const MeshNum *, const MeshNum *,
                                        MeshNum *);

/* A run may probe once in the planner and again in the module. Each probe
 * can take two size_t logarithms, with three units per visited bit. */
enum { POLY_PROBE_WORK = 6 * sizeof(size_t) * CHAR_BIT + 16 };

static inline size_t poly_sum(size_t x, size_t y)
{
    size_t z;
    return mesh_api_add_size(x, y, &z) ? z : SIZE_MAX;
}

static inline size_t poly_mul(size_t x, size_t y)
{
    size_t z;
    return mesh_api_mul_size(x, y, &z) ? z : SIZE_MAX;
}

static inline MeshApiStatus poly_visit(MeshContext *ctx, size_t work)
{
    return mesh_api_v2(ctx) ? mesh_api_charge(ctx, work) : MESH_OK;
}

/* Used only for the contiguous checked MeshNum/uint64_t allocations below.
 * At most two byte passes plus one visit per cell fit inside their byte size. */
static inline MeshApiStatus poly_pass(MeshContext *ctx, size_t bytes, size_t visits, size_t passes)
{
    return mesh_api_v2(ctx) ?
        mesh_api_charge(ctx, passes * mesh_api_byte_work(bytes) + visits) : MESH_OK;
}

static inline MeshApiStatus poly_log(MeshContext *ctx, size_t n, size_t *out)
{
    if (!mesh_api_v2(ctx)) {
        *out = mesh_api_ceil_log2(n);
        return MESH_OK;
    }
    size_t bits = 0;
    for (size_t u = n ? n - 1 : 0; u; u >>= 1) {
        POLY_TRY(poly_visit(ctx, 3)); /* visit, increment and shift */
        ++bits;
    }
    *out = bits;
    return MESH_OK;
}

static inline MeshApiStatus poly_attr(MeshContext *ctx, const MeshRequest *req, const char *key,
                                      const MeshAttr **out)
{
    if (!mesh_api_v2(ctx)) {
        *out = mesh_native_attr(req, key, MESH_ATTR_U64);
        return MESH_OK;
    }
    *out = NULL;
    for (size_t i = 0; i < req->attr_count; ++i) {
        POLY_TRY(poly_visit(ctx, 1));
        const MeshAttr *attr = req->attrs + i;
        if (attr->kind == MESH_ATTR_U64 && attr->key) {
            POLY_TRY(poly_visit(ctx, 1)); /* compare against a fixed key */
            if (!strcmp(attr->key, key)) {
                *out = attr;
                break;
            }
        }
    }
    return MESH_OK;
}

static inline MeshApiStatus poly_bits(MeshContext *ctx, const MeshRequest *req, size_t *bits)
{
    if (req->attr_count > 1)
        return MESH_INVALID;
    const MeshAttr *attr;
    POLY_TRY(poly_attr(ctx, req, "bits", &attr));
    if (req->attr_count != (size_t)(attr != NULL) || (attr && (!attr->as.u64 || attr->as.u64 > SIZE_MAX)))
        return MESH_INVALID;
    *bits = attr ? (size_t)attr->as.u64 : 64;
    return MESH_OK;
}

/* A rejected result may have two cross products and a carry before
 * normalization. Integer indices used for differentiation can exceed bits. */
static inline bool poly_number_bound(MeshContext *ctx, size_t bits, size_t *work, size_t *scratch)
{
    if (mesh_num_bound(MESH_DOMAIN_Q, bits, work, scratch))
        return true;
    if (!mesh_api_incremental(ctx))
        return false;
    /* This is the same Q scratch envelope as mesh_num_bound. A failed
     * whole-work calculation does not remove the checked storage bound. */
    *work = SIZE_MAX;
    return mesh_api_mul_size(bits / 32 + 2, 32 * sizeof(uint32_t), scratch);
}

static inline MeshApiStatus poly_bound(MeshContext *ctx, const MeshMetadata *out, size_t n, size_t count, size_t ops,
                                       MeshApiBound *bound)
{
    const size_t bits = out->info.coefficient_bits_upper;
    size_t log_n;
    POLY_TRY(poly_log(ctx, n, &log_n));
    const size_t index = log_n + 1;
    const size_t wide = poly_sum(poly_mul(2, bits > index ? bits : index), 1);
    size_t work, scratch, heap;
    if (wide == SIZE_MAX || !poly_number_bound(ctx, wide, &work, &scratch) ||
        !mesh_num_heap_bound(MESH_DOMAIN_Q, bits, poly_sum(count, 1), &heap))
        return MESH_BUDGET;
    size_t bytes = poly_sum(out->retained_bytes, poly_mul(count, sizeof(MeshNum)));
    bound->live_bytes = poly_sum(bytes, poly_sum(heap, scratch));
    if (bound->live_bytes == SIZE_MAX)
        return MESH_BUDGET;
    bound->work = poly_sum(poly_mul(ops, work), poly_sum(1024, poly_mul(2, bound->live_bytes)));
    if (mesh_api_v2(ctx))
        bound->work = poly_sum(bound->work, 2 * POLY_PROBE_WORK);
    return bound->work == SIZE_MAX && !mesh_api_incremental(ctx) ? MESH_BUDGET : MESH_OK;
}

static inline MeshApiStatus poly_open(DensePoly *p, size_t count)
{
    if (count) {
        size_t bytes = count * sizeof(MeshNum); /* checked by poly_bound */
        void *memory = NULL;
        POLY_TRY(mesh_api_alloc(p->ctx, bytes, &memory));
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(p->ctx))
            mesh_recount_expected((bytes + 3) / 4 + bytes / sizeof(MeshNum));
#endif
        const MeshApiStatus status = poly_pass(p->ctx, bytes, count, 1);
        if (status != MESH_OK) {
            mesh_api_free(p->ctx, memory, bytes);
            return status;
        }
        p->cells = memset(memory, 0, bytes);
        p->count = count;
    }
    return MESH_OK;
}

static inline void poly_clear(DensePoly *p, MeshNum *cells, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        mesh_num_clear(p->ctx, cells + i);
}

static inline void poly_close(DensePoly *p)
{
    poly_clear(p, p->cells, p->count);
    mesh_api_free(p->ctx, p->cells, p->count * sizeof(MeshNum));
    mesh_num_clear(p->ctx, &p->product);
    mesh_num_clear(p->ctx, &p->index);
}

static inline MeshApiStatus poly_reset(DensePoly *p, MeshNum *cells, size_t n)
{
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(p->ctx)) {
        size_t visits = 0;
        for (size_t remaining = n; remaining != 0; --remaining)
            ++visits;
        mesh_recount_expected(visits);
    }
#endif
    POLY_TRY(poly_visit(p->ctx, n));
    poly_clear(p, cells, n);
    return MESH_OK;
}

static inline MeshApiStatus poly_integer_width(MeshContext *ctx, const MeshInteger *x, size_t *out)
{
    POLY_TRY(poly_visit(ctx, 1));
    *out = 0;
    if (x->size) {
        const uint32_t *digits = x->heap ? x->heap : x->small;
        uint32_t top = digits[x->size - 1];
        POLY_TRY(poly_visit(ctx, 3));
        size_t width = (x->size - 1) * 32 + 1;
        for (unsigned shift = 16; shift;) {
            POLY_TRY(poly_visit(ctx, 3)); /* visit, top shift and comparison */
            const uint32_t upper = top >> shift;
            if (upper) {
                POLY_TRY(poly_visit(ctx, 1));
                width += shift;
                top = upper;
            }
            POLY_TRY(poly_visit(ctx, 1));
            shift >>= 1;
        }
        *out = width;
    }
    return MESH_OK;
}

static inline MeshApiStatus poly_width(MeshContext *ctx, const MeshNum *x, size_t *out)
{
    if (!mesh_api_v2(ctx)) {
        *out = mesh_num_bits(MESH_DOMAIN_Q, x);
        return MESH_OK;
    }
    size_t numerator, denominator;
    POLY_TRY(poly_integer_width(ctx, &x->numerator, &numerator));
    POLY_TRY(poly_integer_width(ctx, &x->denominator, &denominator));
    POLY_TRY(poly_visit(ctx, 1));
    *out = numerator > denominator ? numerator : denominator;
    return MESH_OK;
}

static inline MeshApiStatus poly_view(const DensePoly *p, const MeshValue *v, const MeshNum **entries)
{
    size_t n;
    const uint64_t *ids;
    POLY_TRY(mesh_vector_view(v, &n, &ids, entries));
    for (size_t i = 0; i < n; ++i) {
        POLY_TRY(poly_visit(p->ctx, 2)); /* visit and ID comparison */
        if (ids[i] != i)
            return MESH_INVALID;
        size_t bits;
        POLY_TRY(poly_width(p->ctx, *entries + i, &bits));
        POLY_TRY(poly_visit(p->ctx, 1));
        if (bits > p->bits) {
            if (mesh_api_v2(p->ctx))
                mesh_api_resource_failure(p->ctx, MESH_RESOURCE_COEFFICIENT_WIDTH, bits, p->bits);
            return MESH_BUDGET;
        }
    }
    return MESH_OK;
}

static inline MeshApiStatus poly_vector(DensePoly *p, const MeshMetadata *meta, MeshValue **out,
                                        MeshNum **coefficients)
{
    uint64_t *ids;
    POLY_TRY(mesh_vector_new(p->ctx, meta, out, &ids, coefficients));
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(p->ctx))
        mesh_recount_expected(meta->info.stored_bytes / (sizeof(MeshNum) + sizeof(uint64_t)));
#endif
    POLY_TRY(poly_visit(p->ctx, meta->layout[MESH_VECTOR_LENGTH]));
    for (size_t i = 0; i < meta->layout[MESH_VECTOR_LENGTH]; ++i)
        ids[i] = i;
    return MESH_OK;
}

static inline MeshApiStatus poly_measure(MeshValue *v, const MeshNum *cells, size_t count)
{
    size_t width = 0, retained = sizeof(MeshValue) + v->data.native.bytes;
    for (size_t i = 0; i < count; ++i) {
        POLY_TRY(poly_visit(v->context, 1));
        size_t bits;
        POLY_TRY(poly_width(v->context, cells + i, &bits));
        POLY_TRY(poly_visit(v->context, 4)); /* width comparison, heap sum and scale, retained sum */
        if (bits > width)
            width = bits;
        retained += mesh_num_heap_bytes(cells + i);
    }
    v->meta.info.coefficient_bits_upper = width;
    v->meta.retained_bytes = retained;
    return MESH_OK;
}

static inline MeshApiStatus poly_index(DensePoly *p, size_t i)
{
    mesh_num_clear(p->ctx, &p->index);
    return mesh_num_u64(p->ctx, MESH_DOMAIN_Q, i, &p->index);
}

/* The result may replace either operand, but only after the operation and
 * its width check both succeed. */
static inline MeshApiStatus poly_op(DensePoly *p, MeshNum *dst, PolyOperation op, const MeshNum *a,
                                    const MeshNum *b)
{
    MeshNum t = {0};
    POLY_TRY(op(p->ctx, MESH_DOMAIN_Q, a, b, &t));
    size_t bits;
    MeshApiStatus status = poly_width(p->ctx, &t, &bits);
    if (status == MESH_OK)
        status = poly_visit(p->ctx, 1);
    if (status != MESH_OK || bits > p->bits) {
        mesh_num_clear(p->ctx, &t);
        if (status == MESH_OK && mesh_api_v2(p->ctx))
            mesh_api_resource_failure(p->ctx, MESH_RESOURCE_COEFFICIENT_WIDTH, bits, p->bits);
        return status == MESH_OK ? MESH_BUDGET : status;
    }
    mesh_num_clear(p->ctx, dst);
    *dst = t;
    return MESH_OK;
}

static inline MeshApiStatus poly_accumulate(DensePoly *p, MeshNum *dst, const MeshNum *x,
                                            const MeshNum *y, bool subtract)
{
    POLY_TRY(poly_op(p, &p->product, mesh_num_mul, x, y));
    return poly_op(p, dst, subtract ? mesh_num_sub : mesh_num_add, dst, &p->product);
}

/* Add a product into disjoint storage modulo z^limit. */
static inline MeshApiStatus poly_product(DensePoly *p, MeshNum *dst, size_t limit, const MeshNum *x,
                                         size_t nx, const MeshNum *y, size_t ny)
{
    for (size_t i = 0; i < nx && i < limit; ++i) {
        POLY_TRY(poly_visit(p->ctx, 1));
        for (size_t j = 0; j < ny && j < limit - i; ++j) {
            POLY_TRY(poly_visit(p->ctx, 2)); /* visit and destination index sum */
            POLY_TRY(poly_accumulate(p, dst + i + j, x + i, y + j, false));
        }
    }
    return MESH_OK;
}

#endif
