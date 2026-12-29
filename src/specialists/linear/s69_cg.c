/* S69. Exact rational PCG with identity or positive diagonal preconditioning.
 * S70 shares the capped rational vector operations and workspace accounting. */
#include "specialists/linear/krylov.h"
#include "specialists/linear/pattern.h"

#define Q MESH_DOMAIN_Q

MeshApiStatus mesh_krylov_bound(size_t bits, size_t cells, size_t ops, size_t extra, MeshApiBound *bound)
{
    /* Even a rejected addition can have two cross products and a carry. */
    size_t wide = 1, scalar, scratch, heap;
    if (cells == SIZE_MAX || !mesh_matrix_matrix_add_work(2, bits, &wide) ||
        !mesh_num_bound(Q, wide, &scalar, &scratch) ||
        !mesh_num_heap_bound(Q, bits, cells + 1, &heap) ||
        !mesh_matrix_matrix_add_work(ops, scalar, &bound->work) ||
        !mesh_matrix_matrix_add_work(cells, sizeof(MeshNum) + 64, &bound->work) ||
        !mesh_api_add_size(bound->work, 1024, &bound->work) ||
        !mesh_api_add_size(bound->live_bytes, extra, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, scratch, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, heap, &bound->live_bytes) ||
        !mesh_matrix_matrix_add_work(cells, sizeof(MeshNum), &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_krylov_open(MeshKrylov *k, MeshContext *ctx, const MeshValue *a, const MeshValue *b,
                               const MeshRequest *req, size_t count)
{
    const MeshAttr *cap = mesh_native_attr(req, "bits", MESH_ATTR_U64);
    const uint64_t *ids;
    *k = (MeshKrylov){.ctx = ctx, .a = a, .bits = cap ? (size_t)cap->as.u64 : 64, .count = count};
    KRYLOV_TRY(mesh_vector_view(b, &k->n, &ids, &k->b));
    for (size_t i = 0; i < k->n; ++i) {
        if (ids[i] != i)
            return MESH_INVALID;
        if (mesh_num_bits(Q, k->b + i) > k->bits)
            return MESH_BUDGET;
    }
    for (size_t i = 0; i < a->meta.layout[MESH_CSR_NNZ]; ++i)
        if (mesh_num_bits(Q, mesh_matrix_csrvalues(a) + i) > k->bits)
            return MESH_BUDGET;
    size_t bytes;
    if (!mesh_api_mul_size(count, sizeof *k->cells, &bytes))
        return MESH_RANGE;
    MeshApiStatus status;
    k->cells = mesh_api_alloc_storage(ctx, bytes, &status);
    KRYLOV_TRY(status);
    for (size_t i = 0; i < count; ++i)
        k->cells[i] = (MeshNum){0};
    return MESH_OK;
}

void mesh_krylov_close(MeshKrylov *k)
{
    if (k->cells) {
        for (size_t i = 0; i < k->count; ++i)
            mesh_num_clear(k->ctx, k->cells + i);
        mesh_api_free(k->ctx, k->cells, k->count * sizeof(MeshNum));
    }
    mesh_num_clear(k->ctx, &k->product);
}

MeshApiStatus mesh_krylov_set(MeshKrylov *k, MeshNum *dest, const MeshNum *src)
{
    mesh_num_clear(k->ctx, dest);
    return mesh_num_copy(k->ctx, src, dest);
}

MeshApiStatus mesh_krylov_op(MeshKrylov *k, MeshNum *dest, MeshKrylovOp op, const MeshNum *a,
                             const MeshNum *b)
{
    MeshNum t = {0};
    KRYLOV_TRY(op(k->ctx, Q, a, b, &t));
    if (mesh_num_bits(Q, &t) > k->bits) {
        mesh_num_clear(k->ctx, &t);
        return MESH_BUDGET;
    }
    mesh_num_clear(k->ctx, dest);
    *dest = t;
    return MESH_OK;
}

static MeshApiStatus accumulate(MeshKrylov *k, MeshNum *out, const MeshNum *base, const MeshNum *x,
                                const MeshNum *y, bool subtract)
{
    KRYLOV_TRY(mesh_krylov_op(k, &k->product, mesh_num_mul, x, y));
    return mesh_krylov_op(k, out, subtract ? mesh_num_sub : mesh_num_add, base, &k->product);
}

MeshApiStatus mesh_krylov_dot(MeshKrylov *k, MeshNum *out, const MeshNum *x, const MeshNum *y)
{
    mesh_num_clear(k->ctx, out);
    for (size_t i = 0; i < k->n; ++i)
        KRYLOV_TRY(accumulate(k, out, out, x + i, y + i, false));
    return MESH_OK;
}

/* Compute Ax, or recompute the residual directly from the imported RHS. */
MeshApiStatus mesh_krylov_apply(MeshKrylov *k, MeshNum *out, const MeshNum *x, bool residual)
{
    const size_t *rows = mesh_matrix_rowptr(k->a), *cols = mesh_matrix_colidx(k->a);
    const MeshNum *a = mesh_matrix_csrvalues(k->a);
    for (size_t i = 0; i < k->n; ++i) {
        if (residual)
            KRYLOV_TRY(mesh_krylov_set(k, out + i, k->b + i));
        else
            mesh_num_clear(k->ctx, out + i);
        for (size_t j = rows[i]; j < rows[i + 1]; ++j)
            KRYLOV_TRY(accumulate(k, out + i, out + i, a + j, x + cols[j], residual));
    }
    return MESH_OK;
}

MeshApiStatus mesh_krylov_update(MeshKrylov *k, MeshNum *out, const MeshNum *base, const MeshNum *scale,
                                 const MeshNum *x, bool subtract)
{
    for (size_t i = 0; i < k->n; ++i)
        KRYLOV_TRY(accumulate(k, out + i, base + i, scale, x + i, subtract));
    return MESH_OK;
}

bool mesh_krylov_zero(const MeshKrylov *k, const MeshNum *x)
{
    for (size_t i = 0; i < k->n; ++i)
        if (!mesh_num_is_zero(Q, x + i))
            return false;
    return true;
}

MeshApiStatus mesh_cg_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                            const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    const size_t n = in[0]->layout[MESH_MATRIX_ROWS], nnz = in[0]->layout[MESH_CSR_NNZ];
    const MeshAttr *steps = mesh_native_attr(req, "iterations", MESH_ATTR_U64);
    const MeshAttr *jacobi = mesh_native_attr(req, "jacobi", MESH_ATTR_U64);
    const MeshAttr *cap = mesh_native_attr(req, "bits", MESH_ATTR_U64);
    if (in[0]->info.domain != Q || in[1]->info.domain != Q)
        return MESH_UNSUPPORTED;
    if (n != in[0]->layout[MESH_MATRIX_COLUMNS] || n != in[1]->layout[MESH_VECTOR_LENGTH] ||
        !steps || !steps->as.u64 || steps->as.u64 > n || !jacobi || jacobi->as.u64 > 1 ||
        req->attr_count != (cap ? 3u : 2u) || (cap && (!cap->as.u64 || cap->as.u64 > SIZE_MAX)))
        return MESH_INVALID;
    const size_t bits = cap ? (size_t)cap->as.u64 : 64;
    /* Two dot products, three updates, diagonal solve, two quotients
     * and one sparse product per iteration. Include setup and final check. */
    size_t cells = 6, ops = 2, step = 2, indices;
    if (!mesh_matrix_matrix_add_work(n, 6, &cells) || !mesh_api_mul_size(n, sizeof(size_t), &indices) ||
        !mesh_matrix_matrix_add_work(nnz, 2, &step) || !mesh_matrix_matrix_add_work(n, 11, &step) ||
        !mesh_matrix_matrix_add_work((size_t)steps->as.u64, step, &ops) ||
        !mesh_matrix_matrix_add_work(nnz, 4, &ops) || !mesh_matrix_matrix_add_work(n, 10, &ops))
        return MESH_RANGE;
    KRYLOV_TRY(mesh_vector_metadata(Q, n + 3, bits, out));
    *bound = (MeshApiBound){out->info.stored_bytes, out->retained_bytes};
    return mesh_krylov_bound(bits, cells, ops, indices, bound);
}

static MeshApiStatus check_spd(MeshKrylov *k, MeshNum *diag, MeshNum *mu, MeshNum *margin, size_t *cursor)
{
    KRYLOV_TRY(mesh_pattern_symmetric(k->ctx, k->a, cursor, true));
    const size_t *rows = mesh_matrix_rowptr(k->a), *cols = mesh_matrix_colidx(k->a);
    const MeshNum *a = mesh_matrix_csrvalues(k->a);
    for (size_t i = 0; i < k->n; ++i) {
        mesh_num_clear(k->ctx, margin);
        for (size_t j = rows[i]; j < rows[i + 1]; ++j) {
            if (cols[j] == i)
                KRYLOV_TRY(mesh_krylov_set(k, diag + i, a + j));
            else {
                MeshNum absval = a[j]; /* borrowed */
                if (absval.numerator.sign < 0)
                    absval.numerator.sign = 1;
                KRYLOV_TRY(mesh_krylov_op(k, margin, mesh_num_add, margin, &absval));
            }
        }
        KRYLOV_TRY(mesh_krylov_op(k, margin, mesh_num_sub, diag + i, margin));
        if (margin->numerator.sign <= 0)
            return MESH_GUARANTEE;
        int cmp;
        KRYLOV_TRY(mesh_num_compare(k->ctx, Q, margin, mu, &cmp));
        if (!i || cmp < 0)
            KRYLOV_TRY(mesh_krylov_set(k, mu, margin));
    }
    return MESH_OK;
}

static MeshApiStatus pcg(MeshKrylov *k, size_t steps, bool jacobi, size_t *cursor, const MeshMetadata *meta,
                         MeshValue **out)
{
    const size_t n = k->n;
    MeshNum *x = k->cells, *r = x + n, *z = r + n, *p = z + n, *ap = p + n, *d = ap + n;
    MeshNum *mu = d + n, *rho = mu + 1, *previous = rho + 1, *scale = previous + 1;
    MeshNum *norm = scale + 1, *error = norm + 1;
    KRYLOV_TRY(check_spd(k, d, mu, scale, cursor));
    for (size_t i = 0; i < n; ++i)
        KRYLOV_TRY(mesh_krylov_set(k, r + i, k->b + i));
    for (size_t j = 0; j < steps && !mesh_krylov_zero(k, r); ++j) {
        if (jacobi)
            for (size_t i = 0; i < n; ++i)
                KRYLOV_TRY(mesh_krylov_op(k, z + i, mesh_num_div, r + i, d + i));
        const MeshNum *pre = jacobi ? z : r;
        KRYLOV_TRY(mesh_krylov_dot(k, rho, r, pre));
        if (j) {
            KRYLOV_TRY(mesh_krylov_op(k, scale, mesh_num_div, rho, previous));
            KRYLOV_TRY(mesh_krylov_update(k, p, pre, scale, p, false));
        } else {
            for (size_t i = 0; i < n; ++i)
                KRYLOV_TRY(mesh_krylov_set(k, p + i, pre + i));
        }
        KRYLOV_TRY(mesh_krylov_apply(k, ap, p, false));
        KRYLOV_TRY(mesh_krylov_dot(k, scale, p, ap));
        if (scale->numerator.sign <= 0)
            return MESH_GUARANTEE;
        KRYLOV_TRY(mesh_krylov_op(k, scale, mesh_num_div, rho, scale));
        KRYLOV_TRY(mesh_krylov_update(k, x, x, scale, p, false));
        KRYLOV_TRY(mesh_krylov_update(k, r, r, scale, ap, true));
        MeshNum *swap = rho;
        rho = previous;
        previous = swap;
    }
    /* At a largest error coordinate, |Ae|_i >= mu ||e||_inf. */
    KRYLOV_TRY(mesh_krylov_apply(k, r, x, true));
    for (size_t i = 0; i < n; ++i) {
        if (r[i].numerator.sign < 0)
            r[i].numerator.sign = 1;
        int cmp;
        KRYLOV_TRY(mesh_num_compare(k->ctx, Q, r + i, norm, &cmp));
        if (cmp > 0)
            KRYLOV_TRY(mesh_krylov_set(k, norm, r + i));
    }
    KRYLOV_TRY(mesh_krylov_op(k, error, mesh_num_div, norm, mu));
    uint64_t *ids;
    MeshNum *report;
    KRYLOV_TRY(mesh_vector_new(k->ctx, meta, out, &ids, &report));
    /* Subsequent calls need only the widths actually delivered. */
    MeshMetadata *actual = &(*out)->meta;
    actual->info.coefficient_bits_upper = 0;
    actual->retained_bytes = sizeof(MeshValue) + (*out)->data.native.bytes;
    for (size_t i = 0; i < n + 3; ++i) {
        MeshNum *src = i < n ? x + i : (i == n ? norm : (i == n + 1 ? mu : error));
        size_t bits = mesh_num_bits(Q, src);
        if (bits > actual->info.coefficient_bits_upper)
            actual->info.coefficient_bits_upper = bits;
        /* Bounded by the preflight heap estimate at k->bits. */
        actual->retained_bytes += mesh_num_heap_bytes(src);
        ids[i] = i;
        report[i] = *src;
        *src = (MeshNum){0};
    }
    return MESH_OK;
}

MeshApiStatus mesh_cg_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                          const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, &in[1]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    KRYLOV_TRY(mesh_cg_probe(route, im, req, &meta, &bound));
    KRYLOV_TRY(mesh_api_admit(ctx, bound.work, bound.live_bytes));
    KRYLOV_TRY(mesh_api_begin_kernel(ctx, bound.work));
    const size_t n = im[0]->layout[MESH_MATRIX_ROWS];
    const size_t steps = (size_t)mesh_native_attr(req, "iterations", MESH_ATTR_U64)->as.u64;
    const bool jacobi = mesh_native_attr(req, "jacobi", MESH_ATTR_U64)->as.u64 != 0;
    MeshKrylov k;
    size_t *cursor = NULL;
    MeshApiStatus s = mesh_krylov_open(&k, ctx, in[0], in[1], req, 6 * n + 6);
    if (s == MESH_OK)
        cursor = mesh_api_alloc_storage(ctx, n * sizeof(size_t), &s);
    if (s == MESH_OK)
        s = pcg(&k, steps, jacobi, cursor, &meta, out);
    mesh_api_free(ctx, cursor, n * sizeof(size_t));
    mesh_krylov_close(&k);
    mesh_api_end_kernel(ctx);
    return s;
}
