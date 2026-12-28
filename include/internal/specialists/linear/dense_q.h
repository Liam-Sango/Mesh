#ifndef MESH_LINEAR_DENSE_Q_H
#define MESH_LINEAR_DENSE_Q_H

/* Row-major rational kernels shared by spectral transforms and projections.
 * Views borrow canonical vector storage. A dot product adds into the supplied
 * accumulator, which may start with an existing rational value. */
#include "api/native.h"
#include "core/vector.h"

static inline MeshApiStatus dense_visit(MeshContext *ctx, size_t units)
{
    return mesh_api_v2(ctx) ? mesh_api_charge(ctx, units) : MESH_OK;
}

static inline MeshApiStatus dense_entries(const MeshValue *v, const MeshNum **x)
{
    const uint64_t *ids;
    size_t n;
    MeshApiStatus s = mesh_vector_view(v, &n, &ids, x);
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        s = dense_visit(v->context, 2);
        if (s == MESH_OK && ids[i] != i)
            return MESH_INVALID;
    }
    return s;
}

static inline MeshApiStatus dense_dot(MeshContext *ctx, size_t n, const MeshNum *a, size_t da,
                                      const MeshNum *b, size_t db, MeshNum *out)
{
    for (size_t i = 0; i < n; ++i) {
        MeshNum product = {0}, next = {0};
        MeshApiStatus s = dense_visit(ctx, 3);
        if (s == MESH_OK)
            s = mesh_num_mul(ctx, MESH_DOMAIN_Q, a + i * da, b + i * db, &product);
        if (s == MESH_OK)
            s = mesh_num_add(ctx, MESH_DOMAIN_Q, out, &product, &next);
        mesh_num_clear(ctx, &product);
        if (s != MESH_OK)
            return s;
        mesh_num_clear(ctx, out);
        *out = next;
    }
    return MESH_OK;
}

static inline MeshApiStatus dense_check(MeshContext *ctx, const MeshNum *x, const MeshNum *y)
{
    int cmp;
    MeshApiStatus s = mesh_num_compare(ctx, MESH_DOMAIN_Q, x, y, &cmp);
    return s == MESH_OK && cmp ? MESH_GUARANTEE : s;
}

/* Accumulate each phase at its own width. Q operations on integers with
 * no division take the integer path through rational_compute: denominators
 * are one and fraction reduction does no division. */
static inline bool dense_cost_add(MeshDomain domain, size_t bits, size_t steps, size_t *work)
{
    size_t unit, scratch, cost;
    return mesh_num_bound(domain, bits, &unit, &scratch) &&
           mesh_api_mul_size(steps, unit, &cost) &&
           mesh_api_add_size(*work, cost, work);
}

static inline MeshApiStatus dense_bound_with_work(const MeshMetadata *out, size_t bits, size_t work,
                                                 size_t cells, MeshApiBound *bound)
{
    size_t unit, scratch, heap, bytes;
    if (!out->info.bounds_known ||
        !mesh_num_bound(MESH_DOMAIN_Q, bits, &unit, &scratch) ||
        !mesh_api_mul_size(cells, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(cells, 8, &cells) ||
        !mesh_num_heap_bound(MESH_DOMAIN_Q, bits, cells, &heap) ||
        !mesh_api_add_size(heap, bytes, &bytes) ||
        !mesh_api_add_size(scratch, bytes, &bytes) ||
        !mesh_api_add_size(bytes, out->retained_bytes, &bound->live_bytes) ||
        !mesh_api_add_size(work, out->info.stored_bytes, &bound->work))
        return MESH_RANGE;
    return MESH_OK;
}

static inline MeshApiStatus dense_bound(const MeshMetadata *out, size_t bits, size_t steps,
                                       size_t cells, MeshApiBound *bound)
{
    size_t work = 0;
    if (!dense_cost_add(MESH_DOMAIN_Q, bits, steps, &work))
        return MESH_RANGE;
    return dense_bound_with_work(out, bits, work, cells, bound);
}

/* Preserve the planner's upper bound during admission, then publish the
 * measured width so a subsequent operation need not compound that bound. */
static inline void dense_measure(MeshValue *v, const MeshNum *entries, size_t n)
{
    size_t bits = 0;
    for (size_t i = 0; i < n; ++i) {
        const size_t width = mesh_num_bits(MESH_DOMAIN_Q, entries + i);
        if (width > bits)
            bits = width;
    }
    v->meta.info.coefficient_bits_upper = bits;
}

static inline void dense_clear(MeshContext *ctx, MeshNum *values, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        mesh_num_clear(ctx, values + i);
}

#endif
