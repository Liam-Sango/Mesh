/* A row stores mass followed by mass-weighted additive statistics.
 * For input masses a and b, statistic h becomes a * b[h] + b * a[h].
 * Update statistics first so every component sees the original masses.
 * A failed product leaves each scratch cell safe to clear. */
#include "specialists/discrete/inference.h"

MeshApiStatus inf_product(MeshContext *c, const Inference *m, MeshNum *a, const MeshNum *b)
{
    for (size_t h = 1; h < m->stride; ++h) {
        MeshNum left = {0}, right = {0}, sum = {0};
        MeshApiStatus s = mesh_num_mul(c, m->domain, a, b + h, &left);
        if (s == MESH_OK)
            s = mesh_num_mul(c, m->domain, b, a + h, &right);
        if (s == MESH_OK)
            s = mesh_num_add(c, m->domain, &left, &right, &sum);
        mesh_num_clear(c, &left);
        mesh_num_clear(c, &right);
        if (s != MESH_OK)
            return s;
        mesh_num_clear(c, a + h);
        a[h] = sum;
    }
    MeshNum result = {0};
    MeshApiStatus s = mesh_num_mul(c, m->domain, a, b, &result);
    if (s == MESH_OK) {
        mesh_num_clear(c, a);
        *a = result;
    }
    return s;
}

MeshApiStatus inf_add_pair(MeshContext *c, const Inference *m, MeshNum *a, const MeshNum *b)
{
    for (size_t h = 0; h < m->stride; ++h) {
        MeshNum result = {0};
        MeshApiStatus s = mesh_num_add(c, m->domain, a + h, b + h, &result);
        if (s != MESH_OK)
            return s;
        mesh_num_clear(c, a + h);
        a[h] = result;
    }
    return MESH_OK;
}
/* Read masses at a stride for marginals or a contiguous root row for
 * statistics. Division is confined to the explicit Q observation. */
MeshApiStatus inf_vector(MeshContext *c, const MeshMetadata *meta, const MeshNum *row, size_t step,
                         bool normalize, MeshValue **out)
{
    if (normalize && row->numerator.sign <= 0)
        return MESH_INVALID;
    MeshValue *v = NULL;
    MeshNum *entries;
    uint64_t *ids;
    MeshApiStatus s = mesh_vector_new(c, meta, &v, &ids, &entries);
    for (size_t j = 0; s == MESH_OK && j < meta->layout[MESH_VECTOR_LENGTH]; ++j) {
        ids[j] = j;
        s = normalize ? mesh_num_div(c, MESH_DOMAIN_Q, row + j + 1, row, entries + j)
                      : mesh_num_copy(c, row + j * step, entries + j);
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}
