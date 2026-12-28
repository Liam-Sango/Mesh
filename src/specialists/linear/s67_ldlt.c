/* S67. Left-looking rational LDL^T. Store D and strict lower columns,
 * with a private copy of the symbolic indices for independent RHS reuse. */
#include "specialists/linear/pattern.h"

#define Q MESH_DOMAIN_Q

void mesh_ldlt_destroy(MeshValue *value)
{
    if (value->data.native.payload) {
        const size_t count = value->meta.layout[PATTERN_N] + value->meta.layout[PATTERN_EDGES];
        for (size_t i = 0; i < count; ++i)
            mesh_num_clear(value->context, mesh_matrix_cells(value) + i);
    }
}

static MeshApiStatus factor_metadata(const MeshMetadata *a, const MeshMetadata *pattern, MeshMetadata *out)
{
    const size_t n = pattern->layout[PATTERN_N], edges = pattern->layout[PATTERN_EDGES];
    if (a->layout[MESH_MATRIX_ROWS] != n || a->layout[MESH_MATRIX_COLUMNS] != n)
        return MESH_INVALID;
    /* Multiply every minor by the product of all input denominators.
     * Each determinant term then has one numerator OR denominator per
     * entry and there are at most n! terms. Schur entries and multipliers
     * are ratios of such minors, including before a failed pivot. */
    size_t bits = 1, count, heap, bytes;
    if (!mesh_matrix_matrix_add_work(a->layout[MESH_CSR_NNZ], a->info.coefficient_bits_upper, &bits) ||
        !mesh_matrix_matrix_add_work(n, mesh_api_ceil_log2(n), &bits) ||
        !mesh_api_add_size(n, edges, &count) || !mesh_num_heap_bound(Q, bits, count, &heap) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(bytes, pattern->info.stored_bytes - sizeof(size_t), &bytes))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_LDLT, bytes, 0, 0);
    memcpy(out->layout, pattern->layout, sizeof(out->layout));
    out->info.domain = Q;
    out->info.coefficient_bits_upper = bits;
    out->info.terms_upper = count;
    return mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ? MESH_OK : MESH_RANGE;
}

MeshApiStatus mesh_ldlt_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                              const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const bool factor = route->output == MESH_KIND_LDLT;
    const MeshMetadata *pattern = in[factor ? 1 : 0];
    const size_t n = pattern->layout[PATTERN_N], edges = pattern->layout[PATTERN_EDGES];
    if (req->attr_count)
        return MESH_INVALID;
    if (in[0]->info.domain != Q || (!factor && in[1]->info.domain != Q))
        return MESH_UNSUPPORTED;
    size_t ops = 0, bits, workspace = 0, work = 1024;
    if (factor) {
        MeshApiStatus s = factor_metadata(in[0], pattern, out);
        if (s != MESH_OK)
            return s;
        /* One symmetry comparison per pair and at most one copy per
         * entry. Each prior column updates c(c+1)/2 positions. */
        if (!mesh_api_mul_size(out->info.coefficient_bits_upper, 2, &bits) ||
            !mesh_matrix_matrix_add_work(in[0]->layout[MESH_CSR_NNZ], 2, &ops) ||
            !mesh_matrix_matrix_add_work(edges, 3, &ops) ||
            !mesh_api_add_size(ops, pattern->layout[PATTERN_SQUARES], &ops) ||
            !mesh_matrix_matrix_add_work(n + 1, 3 * sizeof(size_t), &workspace) ||
            !mesh_matrix_matrix_add_work(edges, 2 * sizeof(size_t), &workspace) ||
            !mesh_matrix_matrix_add_work(in[0]->layout[MESH_CSR_NNZ], 48, &work))
            return MESH_RANGE;
    } else {
        if (in[1]->layout[MESH_VECTOR_LENGTH] != n)
            return MESH_INVALID;
        /* Forward updates are augmented Schur entries. In back substitution
         * the divided RHS and the current L column share a leading-minor
         * denominator, and solved coordinates share the full determinant.
         * Thus even a partial sum needs only two minor widths plus log n. */
        size_t minor = pattern->info.coefficient_bits_upper;
        if (!mesh_matrix_matrix_add_work(n, in[1]->info.coefficient_bits_upper, &minor) ||
            !mesh_api_mul_size(minor, 2, &bits) ||
            !mesh_api_add_size(bits, mesh_api_ceil_log2(n + 1) + 1, &bits) ||
            !mesh_matrix_matrix_add_work(n, 2, &ops) || !mesh_matrix_matrix_add_work(edges, 4, &ops))
            return MESH_RANGE;
        MeshApiStatus s = mesh_vector_metadata(Q, n, minor, out);
        if (s != MESH_OK)
            return s;
        /* The in-place vector can temporarily be wider than the solution. */
        if (!mesh_num_heap_bound(Q, bits, n, &workspace))
            return MESH_RANGE;
    }
    size_t scalar, scratch, heap;
    if (!mesh_num_bound(Q, bits, &scalar, &scratch) || !mesh_num_heap_bound(Q, bits, 3, &heap) ||
        !mesh_matrix_matrix_add_work(ops, scalar, &work) ||
        !mesh_matrix_matrix_add_work(n + edges, 256, &work) ||
        !mesh_api_add_size(work, out->info.stored_bytes, &bound->work) ||
        !mesh_api_add_size(workspace, scratch, &workspace) ||
        !mesh_api_add_size(workspace, heap, &workspace) ||
        !mesh_api_add_size(workspace, out->retained_bytes, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static MeshApiStatus divide(MeshContext *ctx, MeshNum *x, const MeshNum *d)
{
    MeshNum result = {0};
    MeshApiStatus s = mesh_num_div(ctx, Q, x, d, &result);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, x);
        *x = result;
    }
    return s;
}

static MeshApiStatus subtract_product(MeshContext *ctx, MeshNum *x, const MeshNum *a, const MeshNum *b)
{
    MeshNum product = {0}, result = {0};
    MeshApiStatus s = mesh_num_mul(ctx, Q, a, b, &product);
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, x, &product, &result);
    mesh_num_clear(ctx, &product);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, x);
        *x = result;
    }
    return s;
}

static MeshApiStatus factorize(MeshContext *ctx, const MeshValue *a, const MeshValue *pattern,
                               MeshValue *factor, size_t *scratch)
{
    const size_t n = factor->meta.layout[PATTERN_N], edges = factor->meta.layout[PATTERN_EDGES];
    MeshPattern p = mesh_pattern_view(factor);
    memcpy(p.order, mesh_pattern_view(pattern).order, (2 * n + 1 + edges) * sizeof(size_t));
    MeshNum *d = mesh_matrix_cells(factor), *l = d + n;
    size_t *pos = scratch, *slot = pos + n, *head = slot + n, *next = head + n, *column = next + edges;
    MeshApiStatus s = mesh_pattern_symmetric(ctx, a, pos, true);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < n; ++i) {
        pos[p.order[i]] = i;
        slot[i] = SIZE_MAX;
        head[i] = edges;
    }
    /* Inverted lists visit contributing columns in pivot order. */
    for (size_t j = n; j-- > 0;)
        for (size_t k = p.offset[j]; k < p.offset[j + 1]; ++k) {
            column[k] = j;
            next[k] = head[p.row[k]];
            head[p.row[k]] = k;
        }

    for (size_t i = 0; i < n; ++i) {
        size_t row = p.order[i];
        slot[i] = i;
        for (size_t k = p.offset[i]; k < p.offset[i + 1]; ++k)
            slot[p.row[k]] = n + k;
        for (size_t k = mesh_matrix_rowptr(a)[row]; k < mesh_matrix_rowptr(a)[row + 1]; ++k) {
            size_t j = pos[mesh_matrix_colidx(a)[k]];
            if (j < i)
                continue;
            if (slot[j] == SIZE_MAX)
                return MESH_INVALID;
            s = mesh_num_copy(ctx, mesh_matrix_csrvalues(a) + k, d + slot[j]);
            if (s != MESH_OK)
                return s;
        }
        for (size_t k = head[i]; k != edges; k = next[k]) {
            size_t j = column[k];
            MeshNum scale = {0};
            s = mesh_num_mul(ctx, Q, d + j, l + k, &scale);
            /* Later neighbors of j form a clique, so the entire suffix
             * has a slot in column i, including the diagonal. */
            for (size_t h = k; s == MESH_OK && h < p.offset[j + 1]; ++h)
                s = subtract_product(ctx, d + slot[p.row[h]], &scale, l + h);
            mesh_num_clear(ctx, &scale);
            if (s != MESH_OK)
                return s;
        }
        if (d[i].numerator.sign <= 0)
            return MESH_GUARANTEE;
        for (size_t k = p.offset[i]; k < p.offset[i + 1]; ++k) {
            s = divide(ctx, l + k, d + i);
            if (s != MESH_OK)
                return s;
            slot[p.row[k]] = SIZE_MAX;
        }
    }
    return MESH_OK;
}

static MeshApiStatus solve(MeshContext *ctx, const MeshValue *factor, const MeshValue *rhs,
                           const MeshMetadata *m, MeshValue **out)
{
    const MeshPattern p = mesh_pattern_view(factor);
    const uint64_t *ids;
    const MeshNum *b;
    size_t n;
    MeshApiStatus s = mesh_vector_view(rhs, &n, &ids, &b);
    if (s != MESH_OK)
        return s;
    const MeshNum *d = mesh_matrix_cells(factor), *l = d + n;
    uint64_t *labels;
    MeshNum *x;
    s = mesh_vector_new(ctx, m, out, &labels, &x);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        labels[i] = i;
        s = ids[i] == i ? mesh_num_copy(ctx, b + i, x + i) : MESH_INVALID;
    }
    /* Keep the workspace in original vertex coordinates throughout. */
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        MeshNum *y = x + p.order[i];
        for (size_t k = p.offset[i]; s == MESH_OK && k < p.offset[i + 1]; ++k)
            s = subtract_product(ctx, x + p.order[p.row[k]], l + k, y);
        if (s == MESH_OK)
            s = divide(ctx, y, d + i);
    }
    for (size_t i = n; s == MESH_OK && i-- > 0;)
        for (size_t k = p.offset[i]; s == MESH_OK && k < p.offset[i + 1]; ++k)
            s = subtract_product(ctx, x + p.order[i], l + k, x + p.order[p.row[k]]);
    /* Later calls can use the actual solution widths. The factor still
     * needs its minor bound for other right-hand sides. */
    if (s == MESH_OK) {
        MeshValue *v = *out;
        v->meta.retained_bytes = sizeof *v + v->data.native.bytes;
        v->meta.info.coefficient_bits_upper = 0;
        for (size_t i = 0; i < n; ++i) {
            size_t bits = mesh_num_bits(Q, x + i);
            if (bits > v->meta.info.coefficient_bits_upper)
                v->meta.info.coefficient_bits_upper = bits;
            if (!mesh_api_add_size(v->meta.retained_bytes, mesh_num_heap_bytes(x + i),
                                   &v->meta.retained_bytes))
                return MESH_BUDGET;
        }
    }
    return s;
}

MeshApiStatus mesh_ldlt_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                            const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, &in[1]->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_ldlt_probe(route, im, req, &m, &b);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    if (route->output == MESH_KIND_LDLT) {
        size_t bytes = (3 * (m.layout[PATTERN_N] + 1) + 2 * m.layout[PATTERN_EDGES]) * sizeof(size_t);
        size_t *scratch = NULL;
        s = mesh_api_alloc(ctx, bytes, (void **)&scratch);
        if (s == MESH_OK)
            s = mesh_native_new(ctx, &m, m.info.stored_bytes, &v);
        if (s == MESH_OK)
            s = factorize(ctx, in[0], in[1], v, scratch);
        mesh_api_free(ctx, scratch, bytes);
    } else
        s = solve(ctx, in[0], in[1], &m, &v);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}
