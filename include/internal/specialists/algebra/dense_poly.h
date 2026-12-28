#ifndef MESH_INTERNAL_DENSE_POLY_H
#define MESH_INTERNAL_DENSE_POLY_H

/* S76 and S77 share exact arithmetic, checked scratch storage and canonical
 * dense vectors. No partial output or scratch cell escapes a failed call. */
#include "api/native.h"
#include "core/vector.h"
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

static inline MeshApiStatus poly_bits(const MeshRequest *req, size_t *bits)
{
    const MeshAttr *attr = mesh_native_attr(req, "bits", MESH_ATTR_U64);
    if (req->attr_count != (size_t)(attr != NULL) || (attr && (!attr->as.u64 || attr->as.u64 > SIZE_MAX)))
        return MESH_INVALID;
    *bits = attr ? (size_t)attr->as.u64 : 64;
    return MESH_OK;
}

/* A rejected result may have two cross products and a carry before
 * normalization. Integer indices used for differentiation can exceed bits. */
static inline MeshApiStatus poly_bound(const MeshMetadata *out, size_t n, size_t count, size_t ops,
                                       MeshApiBound *bound)
{
    const size_t bits = out->info.coefficient_bits_upper;
    const size_t index = mesh_api_ceil_log2(n) + 1;
    const size_t wide = poly_sum(poly_mul(2, bits > index ? bits : index), 1);
    size_t work, scratch, heap;
    if (wide == SIZE_MAX || !mesh_num_bound(MESH_DOMAIN_Q, wide, &work, &scratch) ||
        !mesh_num_heap_bound(MESH_DOMAIN_Q, bits, poly_sum(count, 1), &heap))
        return MESH_BUDGET;
    size_t bytes = poly_sum(out->retained_bytes, poly_mul(count, sizeof(MeshNum)));
    bound->live_bytes = poly_sum(bytes, poly_sum(heap, scratch));
    bound->work = poly_sum(poly_mul(ops, work), poly_sum(1024, poly_mul(2, bound->live_bytes)));
    return bound->work == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

static inline MeshApiStatus poly_open(DensePoly *p, size_t count)
{
    if (count) {
        size_t bytes = count * sizeof(MeshNum); /* checked by poly_bound */
        POLY_TRY(mesh_api_alloc(p->ctx, bytes, (void **)&p->cells));
        memset(p->cells, 0, bytes);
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

static inline MeshApiStatus poly_view(const DensePoly *p, const MeshValue *v, const MeshNum **entries)
{
    size_t n;
    const uint64_t *ids;
    POLY_TRY(mesh_vector_view(v, &n, &ids, entries));
    for (size_t i = 0; i < n; ++i) {
        if (ids[i] != i)
            return MESH_INVALID;
        if (mesh_num_bits(MESH_DOMAIN_Q, *entries + i) > p->bits)
            return MESH_BUDGET;
    }
    return MESH_OK;
}

static inline MeshApiStatus poly_vector(DensePoly *p, const MeshMetadata *meta, MeshValue **out,
                                        MeshNum **coefficients)
{
    uint64_t *ids;
    POLY_TRY(mesh_vector_new(p->ctx, meta, out, &ids, coefficients));
    for (size_t i = 0; i < meta->layout[MESH_VECTOR_LENGTH]; ++i)
        ids[i] = i;
    return MESH_OK;
}

static inline void poly_measure(MeshValue *v, const MeshNum *cells, size_t count)
{
    size_t width = 0, retained = sizeof(MeshValue) + v->data.native.bytes;
    for (size_t i = 0; i < count; ++i) {
        const size_t bits = mesh_num_bits(MESH_DOMAIN_Q, cells + i);
        if (bits > width)
            width = bits;
        retained += mesh_num_heap_bytes(cells + i);
    }
    v->meta.info.coefficient_bits_upper = width;
    v->meta.retained_bytes = retained;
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
    if (mesh_num_bits(MESH_DOMAIN_Q, &t) > p->bits) {
        mesh_num_clear(p->ctx, &t);
        return MESH_BUDGET;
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
    for (size_t i = 0; i < nx && i < limit; ++i)
        for (size_t j = 0; j < ny && j < limit - i; ++j)
            POLY_TRY(poly_accumulate(p, dst + i + j, x + i, y + j, false));
    return MESH_OK;
}

#endif
