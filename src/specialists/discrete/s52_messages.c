/* Upward messages include the subtree. Downward messages contain its
 * complement. The first upward cell reduces the empty root boundary. */
#include "specialists/discrete/inference.h"

static void clear_row(MeshContext *c, const Inference *m, MeshNum *row)
{
    for (size_t h = 0; h < m->stride; ++h)
        mesh_num_clear(c, row + h);
}

static MeshApiStatus copy_row(MeshContext *c, const Inference *m, MeshNum *dst, const MeshNum *src)
{
    clear_row(c, m, dst);
    for (size_t h = 0; h < m->stride; ++h) {
        MeshApiStatus s = mesh_num_copy(c, src + h, dst + h);
        if (s != MESH_OK)
            return s;
    }
    return MESH_OK;
}

static MeshNum *boundary(const Inference *m, const InferenceBag *b, const size_t *x, MeshNum *table)
{
    size_t state = inf_index(m, b->shared, b->separator, x);
    return table + (b->edge + state) * m->stride;
}

static MeshApiStatus local(MeshContext *c, const Inference *m, const InferenceBag *b,
                           const size_t *x, MeshNum *row)
{
    clear_row(c, m, row);
    MeshApiStatus s = mesh_num_i64(c, m->domain, m->domain == MESH_DOMAIN_MINPLUS ? 0 : 1, row);
    for (size_t j = b->factor; s == MESH_OK && j != SIZE_MAX; j = m->factor[j].next) {
        const InferenceFactor *f = m->factor + j;
        size_t index = f->start + inf_index(m, f->count, f->axes, x);
        s = inf_product(c, m, row, m->table + index * m->stride);
    }
    return s;
}

/* Prefixes contain local factors, the parent message and earlier siblings.
 * Sweep backward for the remaining siblings. This works even at zero mass. */
static MeshApiStatus distribute(MeshContext *c, const Inference *m, const InferenceBag *b,
                                size_t cell, const size_t *x, MeshNum *up, MeshNum *down,
                                MeshNum *prefix)
{
    size_t d = m->stride, count = 0;
    MeshNum *suffix = prefix + (m->max_degree + 1) * d;
    MeshNum *omit = suffix + d;
    size_t *children = (size_t *)(void *)(omit + d);
    MeshApiStatus s = local(c, m, b, x, prefix);
    if (s == MESH_OK && b != m->bag)
        s = inf_product(c, m, prefix, boundary(m, b, x, down));
    for (size_t j = b->child; j != SIZE_MAX && s == MESH_OK; j = m->bag[j].sibling) {
        children[count++] = j;
        MeshNum *next = prefix + count * d;
        s = copy_row(c, m, next, next - d);
        if (s == MESH_OK)
            s = inf_product(c, m, next, boundary(m, m->bag + j, x, up));
    }
    if (s == MESH_OK)
        s = copy_row(c, m, down + (m->edges + b->offset + cell) * d, prefix + count * d);
    clear_row(c, m, suffix);
    if (s == MESH_OK)
        s = mesh_num_i64(c, m->domain, m->domain == MESH_DOMAIN_MINPLUS ? 0 : 1, suffix);
    while (count && s == MESH_OK) {
        const InferenceBag *child = m->bag + children[--count];
        s = copy_row(c, m, omit, prefix + count * d);
        if (s == MESH_OK)
            s = inf_product(c, m, omit, suffix);
        if (s == MESH_OK)
            s = inf_add_pair(c, m, boundary(m, child, x, down), omit);
        if (s == MESH_OK && count)
            s = inf_product(c, m, suffix, boundary(m, child, x, up));
    }
    return s;
}

size_t inf_workspace(const Inference *m)
{
    return inf_mul(inf_add(m->max_degree, 3), m->stride);
}

MeshApiStatus inf_pass(MeshContext *c, const Inference *m, size_t *x, MeshNum *up,
                       MeshNum *down, MeshNum *scratch)
{
    /* Additive identity is infinity for min-plus and zero otherwise. */
    for (size_t i = 0; i < m->edges * m->stride; ++i) {
        mesh_num_clear(c, up + i);
        up[i].positive_infinity = m->domain == MESH_DOMAIN_MINPLUS;
        if (down)
            down[i].positive_infinity = up[i].positive_infinity;
    }
    MeshApiStatus s = MESH_OK;
    for (size_t i = m->bags; i && s == MESH_OK; --i) {
        const InferenceBag *b = m->bag + i - 1;
        for (size_t t = 0; t < b->cells && s == MESH_OK; ++t) {
            inf_decode(m, b->count, b->axes, t, x);
            s = local(c, m, b, x, scratch);
            for (size_t j = b->child; s == MESH_OK && j != SIZE_MAX; j = m->bag[j].sibling)
                s = inf_product(c, m, scratch, boundary(m, m->bag + j, x, up));
            if (s == MESH_OK)
                s = inf_add_pair(c, m, boundary(m, b, x, up), scratch);
        }
    }
    if (down)
        for (size_t i = 0; i < m->bags && s == MESH_OK; ++i) {
            const InferenceBag *b = m->bag + i;
            for (size_t t = 0; t < b->cells && s == MESH_OK; ++t) {
                inf_decode(m, b->count, b->axes, t, x);
                s = distribute(c, m, b, t, x, up, down, scratch);
            }
        }
    return s;
}
