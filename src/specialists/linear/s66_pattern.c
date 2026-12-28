/* S66. Symbolic Cholesky by elimination-tree reach. The optional width
 * certificate limits allocation at planning time. Execution retains exactly
 * the filled structure, including positions that may cancel numerically. */
#include "specialists/linear/pattern.h"

/* CSR rows are sorted, so the transpose stream must visit each row in order. */
MeshApiStatus mesh_pattern_symmetric(MeshContext *ctx, const MeshValue *a, size_t *cursor, bool numeric)
{
    const size_t n = a->meta.layout[MESH_MATRIX_ROWS];
    const size_t *offset = mesh_matrix_rowptr(a), *column = mesh_matrix_colidx(a);
    memcpy(cursor, offset, n * sizeof(size_t));
    for (size_t i = 0; i < n; ++i)
        for (size_t k = offset[i]; k < offset[i + 1]; ++k) {
            size_t j = column[k], t = cursor[j]++;
            if (t >= offset[j + 1] || column[t] != i)
                return MESH_INVALID;
            if (numeric && i < j) {
                const MeshNum *values = mesh_matrix_csrvalues(a);
                int cmp;
                MeshApiStatus s = mesh_num_compare(ctx, MESH_DOMAIN_Q, values + k, values + t, &cmp);
                if (s != MESH_OK)
                    return s;
                if (cmp)
                    return MESH_INVALID;
            }
        }
    return MESH_OK;
}

static MeshApiStatus pattern_metadata(size_t n, size_t edges, size_t squares, size_t width, MeshMetadata *m)
{
    size_t words, bytes;
    if (!mesh_api_mul_size(n, 2, &words) || !mesh_api_add_size(words, 2, &words) ||
        !mesh_api_add_size(words, edges, &words) || !mesh_api_mul_size(words, sizeof(size_t), &bytes))
        return MESH_RANGE;
    *m = mesh_api_metadata(MESH_KIND_PATTERN, bytes, 0, 0);
    m->layout[PATTERN_N] = n;
    m->layout[PATTERN_EDGES] = edges;
    m->layout[PATTERN_SQUARES] = squares;
    m->layout[PATTERN_WIDTH] = width;
    m->info.terms_upper = n + edges;
    m->info.coefficient_bits_upper = 0;
    return MESH_OK;
}

MeshApiStatus mesh_pattern_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                 const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const size_t n = in[0]->layout[0];
    size_t edges, squares, work = 1024, scratch;
    if (route->output == MESH_KIND_NUM_VECTOR) {
        if (req->attr_count)
            return MESH_INVALID;
        size_t count = 5;
        if (!mesh_matrix_matrix_add_work(n, 3, &count) ||
            !mesh_api_add_size(count, in[0]->layout[PATTERN_EDGES], &count) ||
            !mesh_matrix_matrix_add_work(count, sizeof(MeshNum) + 256, &work))
            return MESH_RANGE;
        MeshApiStatus s = mesh_vector_metadata(MESH_DOMAIN_Z, count, 64, out);
        if (s != MESH_OK)
            return s;
        /* The exact length depends on fill in a preceding graph node. */
        out->info.logical_axis_count_known = false;
        *bound = (MeshApiBound){work, out->retained_bytes};
        return MESH_OK;
    }
    const MeshAttr *order = mesh_native_attr(req, "order", MESH_ATTR_U64_LIST);
    const MeshAttr *cap = mesh_native_attr(req, "width", MESH_ATTR_U64);
    if (in[0]->layout[MESH_MATRIX_COLUMNS] != n || !order || order->as.u64_list.length != n ||
        req->attr_count != (cap ? 2u : 1u) || (cap && cap->as.u64 > (n ? n - 1 : 0)))
        return MESH_INVALID;
    size_t width = cap ? (size_t)cap->as.u64 : (n ? n - 1 : 0);
    /* At most nnz/2 non-isolated edges, so even a high declared
     * width cannot create larger cliques than that component permits. */
    if (width > in[0]->layout[MESH_CSR_NNZ] / 2)
        width = in[0]->layout[MESH_CSR_NNZ] / 2;
    if (!mesh_api_mul_size(n, width, &edges))
        return MESH_RANGE;
    edges -= width * (width + 1) / 2;
    if (!mesh_api_mul_size(edges, width, &squares) ||
        !mesh_api_mul_size(n + 1, 4 * sizeof(size_t), &scratch) ||
        !mesh_matrix_matrix_add_work(n, 160, &work) ||
        !mesh_matrix_matrix_add_work(in[0]->layout[MESH_CSR_NNZ], 64, &work) ||
        !mesh_matrix_matrix_add_work(edges, 64, &work))
        return MESH_RANGE;
    MeshApiStatus s = pattern_metadata(n, edges, squares, width, out);
    if (s != MESH_OK || !mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes))
        return MESH_RANGE;
    bound->work = work;
    return MESH_OK;
}

/* For each row, follow the earlier original neighbors up to their
 * first previously visited ancestor. The first row reaching a column
 * discovers its parent. A second walk emits rows in increasing order. */
static MeshApiStatus analyze(MeshContext *ctx, const MeshValue *a, const uint64_t *order, size_t cap,
                             size_t *scratch, MeshValue **out)
{
    const size_t n = a->meta.layout[MESH_MATRIX_ROWS];
    size_t *pos = scratch, *parent = pos + n, *seen = parent + n, *cursor = seen + n;
    MeshApiStatus s = mesh_pattern_symmetric(ctx, a, cursor, false);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < n; ++i) {
        pos[i] = parent[i] = n;
        cursor[i] = 0;
    }
    for (size_t i = 0; i < n; ++i) {
        if (order[i] >= n || pos[order[i]] != n)
            return MESH_INVALID;
        pos[order[i]] = i;
    }
    size_t original = 0;
    MeshPattern p = {0};
    for (size_t pass = 0; pass < 2; ++pass) {
        for (size_t i = 0; i < n; ++i)
            seen[i] = n;
        for (size_t i = 0; i < n; ++i) {
            const size_t r = order[i];
            for (size_t k = mesh_matrix_rowptr(a)[r]; k < mesh_matrix_rowptr(a)[r + 1]; ++k) {
                size_t j = pos[mesh_matrix_colidx(a)[k]];
                if (!pass && j < i)
                    ++original;
                while (j < i && seen[j] != i) {
                    seen[j] = i;
                    if (pass)
                        p.row[cursor[j]++] = i;
                    else {
                        if (cursor[j] == cap)
                            return MESH_GUARANTEE;
                        ++cursor[j];
                        if (parent[j] == n)
                            parent[j] = i;
                    }
                    j = parent[j];
                }
            }
        }
        if (pass)
            break;
        size_t width = 0, edges = 0, squares = 0;
        for (size_t i = 0; i < n; ++i) {
            if (cursor[i] > width)
                width = cursor[i];
            edges += cursor[i];
            squares += cursor[i] * cursor[i];
        }
        MeshMetadata m;
        s = pattern_metadata(n, edges, squares, width, &m);
        if (s == MESH_OK)
            s = mesh_native_new(ctx, &m, m.info.stored_bytes, out);
        if (s != MESH_OK)
            return s;
        p = mesh_pattern_view(*out);
        p.row[edges] = edges - original;
        for (size_t i = 0; i < n; ++i) {
            p.order[i] = order[i];
            p.offset[i + 1] = p.offset[i] + cursor[i];
            cursor[i] = p.offset[i];
        }
    }
    return MESH_OK;
}

static MeshApiStatus describe(MeshContext *ctx, const MeshValue *a, MeshMetadata *m, MeshValue **out)
{
    MeshPattern p = mesh_pattern_view(a);
    const size_t *layout = a->meta.layout;
    size_t n = layout[PATTERN_N], edges = layout[PATTERN_EDGES];
    const size_t summary[] = {n, edges, p.row[edges], layout[PATTERN_WIDTH], layout[PATTERN_SQUARES]};
    uint64_t *ids;
    MeshNum *values;
    MeshValue *v = NULL;
    m->info.logical_axis_count_known = true;
    MeshApiStatus s = mesh_vector_new(ctx, m, &v, &ids, &values);
    for (size_t k = 0; s == MESH_OK && k < m->layout[MESH_VECTOR_LENGTH]; ++k) {
        size_t x;
        if (k < 5)
            x = summary[k];
        else if (k < 5 + 3 * n) {
            size_t i = (k - 5) / 3, count = p.offset[i + 1] - p.offset[i];
            const size_t column[] = {p.order[i], count ? p.row[p.offset[i]] : n, count};
            x = column[(k - 5) % 3];
        } else
            x = p.row[k - 5 - 3 * n];
        ids[k] = k;
        s = mesh_num_u64(ctx, MESH_DOMAIN_Z, x, values + k);
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

MeshApiStatus mesh_pattern_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                               const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_pattern_probe(route, im, req, &m, &b);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    if (route->output == MESH_KIND_NUM_VECTOR)
        s = describe(ctx, in[0], &m, out);
    else {
        size_t bytes = b.live_bytes - m.retained_bytes;
        size_t *scratch = NULL;
        s = mesh_api_alloc(ctx, bytes, (void **)&scratch);
        if (s == MESH_OK) {
            const MeshAttr *order = mesh_native_attr(req, "order", MESH_ATTR_U64_LIST);
            s = analyze(ctx, in[0], order->as.u64_list.data, m.layout[PATTERN_WIDTH], scratch, out);
        }
        mesh_api_free(ctx, scratch, bytes);
    }
    mesh_api_end_kernel(ctx);
    return s;
}
