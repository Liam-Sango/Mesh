/* S11 — binary linear constraints. */
/* Solve Ax=b over GF(2), intersect constraints by stacking rows or eliminate hidden variables.
 * Use distinct variable IDs and equation IDs within their respective lists. An inconsistent
 * system has count zero and no witness. */
/* For m equations and n variables, elimination uses at most m min(m,n) packed row additions and
 * O(m(1+ceil(n/64))) scratch words. */

#include "specialists/discrete/discrete_module.h"

/* Small augmented byte matrices used by the bounded control routes. */
size_t mesh_discrete_eliminate(uint8_t *a, size_t m, size_t n, const size_t *order, size_t cols)
{
    size_t rank = 0, stride = n + 1;
    for (size_t z = 0; z < cols && rank < m; z++) {
        size_t c = order ? order[z] : z, p = rank;
        while (p < m && !a[p * stride + c])
            p++;
        if (p == m)
            continue;
        if (p != rank)
            for (size_t j = 0; j < stride; j++) {
                uint8_t t = a[p * stride + j];
                a[p * stride + j] = a[rank * stride + j];
                a[rank * stride + j] = t;
            }
        for (size_t i = 0; i < m; i++)
            if (i != rank && a[i * stride + c])
                for (size_t j = 0; j < stride; j++)
                    a[i * stride + j] ^= a[rank * stride + j];
        rank++;
    }
    return rank;
}

bool mesh_discrete_inconsistent(const uint8_t *a, size_t m, size_t n)
{
    for (size_t i = 0; i < m; i++) {
        bool any = false;
        for (size_t j = 0; j < n; j++)
            any |= a[i * (n + 1) + j] != 0;
        if (!any && a[i * (n + 1) + n])
            return true;
    }
    return false;
}

/* A hidden-column order projects onto the remaining coordinates. Reduced
 * pivot rows additionally give a witness with all nonpivot variables zero. */
size_t mesh_discrete_eliminate_packed(uint64_t *rows, size_t m, size_t stride, const size_t *order,
                                      size_t cols, bool reduced)
{
    size_t rank = 0;
    for (size_t z = 0; z < cols && rank < m; z++) {
        size_t c = order ? order[z] : z, p = rank;
        while (p < m && !mesh_discrete_bit_at(rows + p * stride, c))
            p++;
        if (p == m)
            continue;
        uint64_t *basis = rows + rank * stride, *pivot = rows + p * stride;
        /* A nonsequential column order can leave retained bits in early words. */
        const size_t first_word = order ? 0 : c / 64;
        if (p != rank)
            for (size_t j = first_word; j < stride; ++j) {
                const uint64_t value = basis[j];
                basis[j] = pivot[j];
                pivot[j] = value;
            }
        for (size_t i = reduced ? 0 : rank + 1; i < m; ++i) {
            uint64_t *row = rows + i * stride;
            if (i != rank && mesh_discrete_bit_at(row, c))
                for (size_t j = first_word; j < stride; ++j)
                    row[j] ^= basis[j];
        }
        rank++;
    }
    return rank;
}

MeshApiStatus mesh_discrete_copy_packed_rows(MeshContext *ctx, LinearView x, bool image,
                                             const MeshAttr *target, uint64_t **out, size_t *stride,
                                             size_t *bytes)
{
    if (!mesh_discrete_augmented_bytes(x.m, x.w, stride, bytes))
        return MESH_RANGE;
    uint64_t *rows = NULL;
    if (*bytes) {
        MeshApiStatus s;
        rows = mesh_api_alloc_storage(ctx, *bytes, &s);
        if (s != MESH_OK)
            return s;
    }
    for (size_t i = 0; i < x.m; ++i) {
        uint64_t rhs = !image && mesh_discrete_bit_at(x.b, i);
        if (target) {
            const uint64_t value = target->as.u64_list.data[i];
            if (value > 1) {
                mesh_api_free(ctx, rows, *bytes);
                return MESH_INVALID;
            }
            rhs ^= value;
        }
        if (x.w)
            memcpy(rows + i * *stride, x.a + i * x.w, x.w * sizeof(uint64_t));
        rows[i * *stride + x.w] = rhs;
    }
    *out = rows;
    return MESH_OK;
}

MeshApiStatus mesh_discrete_run_packed_count(MeshContext *ctx, LinearView x, bool image,
                                             const MeshAttr *target, MeshValue **out)
{
    size_t stride, bytes;
    uint64_t *rows = NULL;
    MeshApiStatus s = mesh_discrete_copy_packed_rows(ctx, x, image, target, &rows, &stride, &bytes);
    if (s != MESH_OK)
        return s;
    const size_t rank = mesh_discrete_eliminate_packed(rows, x.m, stride, NULL, x.n, false);
    bool consistent = true;
    for (size_t i = rank; !image && i < x.m && consistent; ++i)
        consistent = rows[i * stride + x.w] == 0;
    s = mesh_native_count_pow2(ctx, image ? rank : x.n - rank, consistent ? 1 : 0, out);
    if (bytes)
        mesh_api_free(ctx, rows, bytes);
    return s;
}
