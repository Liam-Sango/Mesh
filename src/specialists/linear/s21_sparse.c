/* S21 — sparse matrices. */
/* Store sorted nonzeros by row. Column-compressed input converts to the same row representation.
 * Offsets must be monotone. Each row needs strictly increasing in-range column indices and no
 * explicit zeros. */
/* Applying an N×M matrix with k entries costs O(N+M+k), including the input labels. Composition
 * also charges for sparse accumulation, sorting and possible fill. */

#include "specialists/linear/matrix_module.h"

static MeshApiStatus csr_metadata(MeshDomain d, size_t rows, size_t columns, size_t nnz, size_t bits,
                                  MeshMetadata *meta)
{
    size_t idx, nums, bytes, heap;
    if (!mesh_api_add_size(rows, 1, &idx) || !mesh_api_add_size(idx, nnz, &idx) ||
        !mesh_api_mul_size(idx, sizeof(size_t), &idx) ||
        !mesh_api_add_size(idx, (_Alignof(MeshNum) - idx % _Alignof(MeshNum)) % _Alignof(MeshNum), &idx) ||
        !mesh_api_mul_size(nnz, sizeof(MeshNum), &nums) || !mesh_api_add_size(idx, nums, &bytes) ||
        !mesh_num_heap_bound(d, bits, nnz, &heap))
        return MESH_RANGE;
    *meta = mesh_api_metadata(MESH_KIND_CSR, bytes, 0, 0);
    meta->layout[MESH_MATRIX_ROWS] = rows;
    meta->layout[MESH_MATRIX_COLUMNS] = columns;
    meta->layout[MESH_CSR_NNZ] = nnz;
    meta->info.domain = d;
    meta->info.terms_upper = nnz;
    meta->info.coefficient_bits_upper = bits;
    meta->info.guarantee = d == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    if (!mesh_api_add_size(meta->retained_bytes, heap, &meta->retained_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

bool mesh_matrix_matrix_add_work(size_t count, size_t units, size_t *total)
{
    size_t work;
    return mesh_api_mul_size(count, units, &work) && mesh_api_add_size(*total, work, total);
}

MeshApiStatus mesh_matrix_import_csr(MeshContext *ctx, const char *id, const void *input, size_t sz,
                                     MeshValue **out)
{
    if (strcmp(id, "linear.csr@1"))
        return MESH_UNSUPPORTED;
    if (!input || sz != sizeof(MeshCsrInput))
        return MESH_INVALID;
    const MeshCsrInput *p = input;
    size_t rows1;
    if (!mesh_matrix_supported(p->domain) && p->domain != MESH_DOMAIN_GF2)
        return MESH_UNSUPPORTED;
    if (!mesh_api_add_size(p->rows, 1, &rows1))
        return MESH_RANGE;
    if (p->row_offset_count != rows1 || p->column_index_count != p->nnz || p->value_count != p->nnz ||
        !p->row_offsets || (p->nnz && (!p->column_indices || !p->values)))
        return MESH_INVALID;
    size_t indices, work = 512;
    /* The native allocation separately charges its payload clear and
     * numeric import charges its limb operations. Include the CSR index
     * copies by byte, structure validation, and per-value bookkeeping. */
    if (!mesh_api_add_size(rows1, p->nnz, &indices) ||
        !mesh_matrix_matrix_add_work(indices, sizeof(size_t), &work) ||
        !mesh_matrix_matrix_add_work(p->rows, 24, &work) ||
        !mesh_matrix_matrix_add_work(p->nnz, 2 * sizeof(MeshNum) + 48, &work))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_charge(ctx, work);
    if (s != MESH_OK)
        return s;
    if (p->row_offsets[0] || p->row_offsets[p->rows] != p->nnz)
        return MESH_INVALID;
    for (size_t i = 0; i < p->rows; i++) {
        size_t first = p->row_offsets[i], end = p->row_offsets[i + 1];
        if (first > end || end > p->nnz)
            return MESH_INVALID;
        for (size_t j = first; j < end; j++)
            if (p->column_indices[j] >= p->columns ||
                (j > first && p->column_indices[j - 1] >= p->column_indices[j]))
                return MESH_INVALID;
    }
    MeshMetadata meta;
    s = csr_metadata(p->domain, p->rows, p->columns, p->nnz, 1, &meta);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s != MESH_OK)
        return s;
    memcpy(mesh_matrix_rowptr(v), p->row_offsets, rows1 * sizeof(size_t));
    if (p->nnz)
        memcpy(mesh_matrix_colidx(v), p->column_indices, p->nnz * sizeof(size_t));
    size_t bits = 1, heap = 0;
    for (size_t i = 0; i < p->nnz; i++) {
        s = mesh_num_import(ctx, p->domain, &p->values[i], &mesh_matrix_csrvalues(v)[i]);
        if (s != MESH_OK)
            goto fail;
        if (mesh_num_is_zero(p->domain, &mesh_matrix_csrvalues(v)[i])) {
            s = MESH_INVALID;
            goto fail;
        }
        size_t b = mesh_num_bits(p->domain, &mesh_matrix_csrvalues(v)[i]);
        if (b > bits)
            bits = b;
        if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&mesh_matrix_csrvalues(v)[i]), &heap)) {
            s = MESH_RANGE;
            goto fail;
        }
    }
    v->meta.info.coefficient_bits_upper = bits;
    if (!mesh_api_add_size(v->meta.retained_bytes, heap, &v->meta.retained_bytes)) {
        s = MESH_RANGE;
        goto fail;
    }
    s = mesh_api_check_metadata(ctx, &v->meta);
    if (s != MESH_OK)
        goto fail;
    *out = v;
    return MESH_OK;
fail:
    mesh_value_release(v);
    return s;
}

/* Strictly ordered columns allow one contribution per shared index.
 * Integers need carry bits for the sum. For Q, the product of the term
 * denominators also bounds unreduced cross-products of partial sums. */
static bool csr_dot_bits(const MeshMetadata *a, const MeshMetadata *b, size_t terms, size_t *bits)
{
    const MeshDomain d = a->info.domain;
    *bits = mesh_matrix_fixed_coefficient_bits(d);
    if (*bits)
        return true;
    if (!terms) {
        *bits = 1;
        return true;
    }
    return mesh_api_add_size(a->info.coefficient_bits_upper, b->info.coefficient_bits_upper, bits) &&
           (d != MESH_DOMAIN_Q || mesh_api_mul_size(*bits, terms, bits)) &&
           mesh_api_add_size(*bits, mesh_api_ceil_log2(terms), bits);
}

static MeshApiStatus csr_probe_compose(const MeshMetadata *a, const MeshMetadata *b, MeshMetadata *out,
                                       MeshApiBound *bound)
{
    const MeshDomain d = a->info.domain;
    const size_t rows = a->layout[MESH_MATRIX_ROWS], inner = a->layout[MESH_MATRIX_COLUMNS],
                 columns = b->layout[MESH_MATRIX_COLUMNS], left = a->layout[MESH_CSR_NNZ],
                 right = b->layout[MESH_CSR_NNZ];
    const size_t active_rows = rows < left ? rows : left;
    const size_t active_columns = columns < right ? columns : right;
    /* A left entry meets at most one right entry in each active column,
     * and a right entry meets at most one left entry in each active row.
     * Each output position is in the Cartesian product of these supports. */
    size_t cap, by_left = SIZE_MAX, by_right = SIZE_MAX;
    (void)mesh_api_mul_size(left, active_columns, &by_left);
    (void)mesh_api_mul_size(right, active_rows, &by_right);
    const size_t products = by_left < by_right ? by_left : by_right;
    if (products == SIZE_MAX || !mesh_api_mul_size(active_rows, active_columns, &cap))
        return MESH_BUDGET;

    size_t terms = inner < left ? inner : left;
    if (right < terms)
        terms = right;
    size_t bits;
    if (!csr_dot_bits(a, b, terms, &bits))
        return MESH_RANGE;
    MeshApiStatus s = csr_metadata(d, rows, columns, cap, bits, out);
    if (s != MESH_OK)
        return s;

    size_t scalar, scratch, heap, per_product, swaps, work = 4096;
    /* Each product scans at most one row's accumulator, then multiplies
     * and adds. A row of k survivors has at most k*(k-1)/2 sort swaps.
     * Across rows their count is bounded by cap*(active_columns/2). */
    if (!mesh_num_bound(d, bits, &scalar, &scratch) || !mesh_api_mul_size(scalar, 2, &per_product) ||
        !mesh_api_add_size(per_product, 32, &per_product) ||
        !mesh_matrix_matrix_add_work(active_columns, 8, &per_product) ||
        !mesh_api_mul_size(cap, active_columns / 2, &swaps) ||
        !mesh_api_add_size(work, out->info.stored_bytes, &work) ||
        !mesh_matrix_matrix_add_work(rows, 32, &work) ||
        !mesh_matrix_matrix_add_work(left, 32, &work) ||
        !mesh_matrix_matrix_add_work(products, per_product, &work) ||
        !mesh_matrix_matrix_add_work(cap, 4 * sizeof(MeshNum) + 64, &work) ||
        !mesh_matrix_matrix_add_work(swaps, 3 * (sizeof(MeshNum) + sizeof(size_t)) + 16, &work))
        return MESH_RANGE;
    /* The old accumulator can coexist with a product and its replacement.
     * Include both scalars in addition to the numeric scratch for temporary
     * limb allocations, including padding before compaction. */
    if (!mesh_num_heap_bound(d, bits, 2, &heap) || !mesh_api_add_size(scratch, heap, &scratch) ||
        !mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    bound->work = work;
    return MESH_OK;
}

MeshApiStatus mesh_matrix_probe_csr(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                    const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshDomain d = in[0]->info.domain;
    size_t n = in[0]->layout[MESH_MATRIX_ROWS], m = in[0]->layout[MESH_MATRIX_COLUMNS],
           nnz = in[0]->layout[MESH_CSR_NNZ], ops, sw, ss, heap;
    size_t bits = mesh_matrix_fixed_coefficient_bits(d);
    if (!strcmp(route->operation_id, "linear.compose")) {
        if (req->attr_count || in[1]->layout[MESH_MATRIX_ROWS] != m || in[1]->info.domain != d)
            return MESH_INVALID;
        return csr_probe_compose(in[0], in[1], out, bound);
    }
    if (!strcmp(route->operation_id, "linear.add")) {
        if (req->attr_count || in[1]->layout[MESH_MATRIX_ROWS] != n ||
            in[1]->layout[MESH_MATRIX_COLUMNS] != m || in[1]->info.domain != d)
            return MESH_INVALID;
        size_t cap;
        if (!mesh_api_add_size(nnz, in[1]->layout[MESH_CSR_NNZ], &cap) ||
            (!bits && (!mesh_api_add_size(in[0]->info.coefficient_bits_upper,
                                          in[1]->info.coefficient_bits_upper, &bits) ||
                       !mesh_api_add_size(bits, 2, &bits))))
            return MESH_RANGE;
        MeshApiStatus s = csr_metadata(d, n, m, cap, bits, out);
        if (s != MESH_OK)
            return s;
        if (!mesh_num_bound(d, bits, &sw, &ss) || !mesh_api_add_size(cap, n, &cap) ||
            !mesh_api_add_size(cap, 1, &cap) || !mesh_api_mul_size(cap, sw, &bound->work) ||
            !mesh_api_mul_size(bound->work, 4, &bound->work) ||
            !mesh_api_add_size(bound->work, 4096, &bound->work) ||
            !mesh_api_add_size(out->retained_bytes, ss, &bound->live_bytes) ||
            !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
            return MESH_RANGE;
        return MESH_OK;
    }
    if (!strcmp(route->operation_id, "linear.transpose")) {
        if (req->attr_count)
            return MESH_INVALID;
        const size_t width = in[0]->info.coefficient_bits_upper;
        MeshApiStatus s = csr_metadata(d, m, n, nnz, width, out);
        if (s != MESH_OK)
            return s;
        size_t tmp, work = 512, copy = 3 * sizeof(MeshNum) + 96;
        const size_t limbs = width / 32 + (width % 32 != 0);
        /* Count payload initialization, reverse row-pointer prefix sums,
         * both nonzero visits and the value copies. Each exact limb is
         * reserved, copied and may be zeroed in heap storage. */
        if ((d != MESH_DOMAIN_INTERVAL &&
             !mesh_matrix_matrix_add_work(limbs, (d == MESH_DOMAIN_Q ? 2 : 1) * (2 * sizeof(uint32_t) + 1),
                                          &copy)) ||
            !mesh_api_add_size(work, out->info.stored_bytes, &work) ||
            !mesh_matrix_matrix_add_work(n, 32, &work) || !mesh_matrix_matrix_add_work(m, 32, &work) ||
            !mesh_matrix_matrix_add_work(nnz, copy, &work) || !mesh_api_mul_size(m, sizeof(size_t), &tmp) ||
            !mesh_api_add_size(out->retained_bytes, tmp, &bound->live_bytes) ||
            !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
            return MESH_RANGE;
        bound->work = work;
        return MESH_OK;
    }
    if (req->attr_count || in[1]->layout[MESH_VECTOR_LENGTH] != m || in[1]->info.domain != d)
        return MESH_INVALID;
    if (!mesh_api_add_size(nnz, 1, &ops) || !csr_dot_bits(in[0], in[1], m < nnz ? m : nnz, &bits))
        return MESH_RANGE;
    MeshApiStatus s = mesh_vector_metadata(d, n, bits, out);
    if (s != MESH_OK)
        return s;
    if (!mesh_num_bound(d, bits, &sw, &ss) || !mesh_api_add_size(ops, n, &ops) ||
        !mesh_api_mul_size(ops, sw, &bound->work) || !mesh_api_mul_size(bound->work, 4, &bound->work) ||
        !mesh_api_add_size(bound->work, 4096, &bound->work) || !mesh_num_heap_bound(d, bits, 3, &heap) ||
        !mesh_matrix_matrix_add_work(m, 8, &bound->work) || !mesh_api_add_size(ss, heap, &ss) ||
        !mesh_api_add_size(ss, out->retained_bytes, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static MeshApiStatus csr_compose(MeshContext *ctx, const MeshValue *const *in, const MeshMetadata *const *im,
                                 MeshMetadata meta, MeshApiBound bound, MeshValue **out)
{
    MeshApiStatus s;
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    MeshValue *result = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &result);
    size_t rows = im[0]->layout[MESH_MATRIX_ROWS], used = 0;
    MeshNum *values = result ? mesh_matrix_csrvalues(result) : NULL;
    for (size_t i = 0; s == MESH_OK && i < rows; i++) {
        size_t first = used;
        for (size_t a = mesh_matrix_rowptr(in[0])[i]; s == MESH_OK && a < mesh_matrix_rowptr(in[0])[i + 1];
             a++) {
            size_t mid = mesh_matrix_colidx(in[0])[a];
            for (size_t b = mesh_matrix_rowptr(in[1])[mid];
                 s == MESH_OK && b < mesh_matrix_rowptr(in[1])[mid + 1]; b++) {
                size_t col = mesh_matrix_colidx(in[1])[b], k = first;
                while (k < used && mesh_matrix_colidx(result)[k] != col)
                    k++;
                if (k == used) {
                    mesh_matrix_colidx(result)[used] = col;
                    s = mesh_num_i64(ctx, meta.info.domain, 0, &values[used]);
                    if (s != MESH_OK)
                        break;
                    used++;
                }
                s = mesh_matrix_add_product(ctx, meta.info.domain, &values[k],
                                            &mesh_matrix_csrvalues(in[0])[a],
                                            &mesh_matrix_csrvalues(in[1])[b]);
            }
        }
        /* Remove zeros, then sort this row without allocating a dense map. */
        size_t keep = first;
        for (size_t k = first; s == MESH_OK && k < used; k++) {
            if (mesh_num_is_zero(meta.info.domain, &values[k]))
                mesh_num_clear(ctx, &values[k]);
            else {
                if (keep != k) {
                    values[keep] = values[k];
                    memset(&values[k], 0, sizeof(MeshNum));
                    mesh_matrix_colidx(result)[keep] = mesh_matrix_colidx(result)[k];
                }
                keep++;
            }
        }
        used = keep;
        for (size_t k = first + 1; k < used; k++)
            for (size_t j = k; j > first && mesh_matrix_colidx(result)[j] < mesh_matrix_colidx(result)[j - 1];
                 j--) {
                size_t c = mesh_matrix_colidx(result)[j];
                mesh_matrix_colidx(result)[j] = mesh_matrix_colidx(result)[j - 1];
                mesh_matrix_colidx(result)[j - 1] = c;
                MeshNum t = values[j];
                values[j] = values[j - 1];
                values[j - 1] = t;
            }
        mesh_matrix_rowptr(result)[i + 1] = used;
    }
    if (s == MESH_OK) {
        size_t offset = mesh_matrix_csr_index_bytes(rows, used);
        /* Cancellation can shrink the column array. Move cells before changing the offset. */
        memmove((unsigned char *)result->data.native.payload + offset, values, used * sizeof(MeshNum));
        result->meta.layout[MESH_CSR_NNZ] = used;
        result->meta.info.terms_upper = used;
        *out = result;
    } else if (result)
        mesh_value_release(result);
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus csr_add(MeshContext *ctx, const MeshValue *const *in, const MeshMetadata *const *im,
                             MeshMetadata meta, MeshApiBound bound, MeshValue **out)
{
    MeshApiStatus s;
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    MeshValue *result = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &result);
    size_t rows = im[0]->layout[MESH_MATRIX_ROWS], used = 0;
    MeshNum *values = result ? mesh_matrix_csrvalues(result) : NULL;
    for (size_t i = 0; s == MESH_OK && i < rows; i++) {
        size_t a = mesh_matrix_rowptr(in[0])[i], ae = mesh_matrix_rowptr(in[0])[i + 1],
               b = mesh_matrix_rowptr(in[1])[i], be = mesh_matrix_rowptr(in[1])[i + 1];
        while (s == MESH_OK && (a < ae || b < be)) {
            size_t ca = a < ae ? mesh_matrix_colidx(in[0])[a] : SIZE_MAX,
                   cb = b < be ? mesh_matrix_colidx(in[1])[b] : SIZE_MAX;
            size_t col = ca < cb ? ca : cb;
            if (ca == cb) {
                s = mesh_num_add(ctx, meta.info.domain, &mesh_matrix_csrvalues(in[0])[a++],
                                 &mesh_matrix_csrvalues(in[1])[b++], &values[used]);
            } else if (ca < cb)
                s = mesh_num_copy(ctx, &mesh_matrix_csrvalues(in[0])[a++], &values[used]);
            else
                s = mesh_num_copy(ctx, &mesh_matrix_csrvalues(in[1])[b++], &values[used]);
            if (s == MESH_OK && mesh_num_is_zero(meta.info.domain, &values[used]))
                mesh_num_clear(ctx, &values[used]);
            else if (s == MESH_OK)
                mesh_matrix_colidx(result)[used++] = col;
        }
        mesh_matrix_rowptr(result)[i + 1] = used;
    }
    if (s == MESH_OK) {
        size_t offset = mesh_matrix_csr_index_bytes(rows, used);
        /* Cancellation can shrink the column array. Move cells before changing the offset. */
        memmove((unsigned char *)result->data.native.payload + offset, values, used * sizeof(MeshNum));
        result->meta.layout[MESH_CSR_NNZ] = used;
        result->meta.info.terms_upper = used;
        *out = result;
    } else if (result)
        mesh_value_release(result);
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus csr_transpose(MeshContext *ctx, const MeshValue *const *in,
                                   const MeshMetadata *const *im, MeshMetadata meta, MeshApiBound bound,
                                   MeshValue **out)
{
    MeshApiStatus s;
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    MeshValue *result = NULL;
    size_t *next = NULL, bytes = 0;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &result);
    size_t rows = im[0]->layout[MESH_MATRIX_ROWS], cols = im[0]->layout[MESH_MATRIX_COLUMNS],
           nnz = im[0]->layout[MESH_CSR_NNZ];
    if (s == MESH_OK && cols) {
        if (!mesh_api_mul_size(cols, sizeof(size_t), &bytes))
            s = MESH_RANGE;
        else
            s = mesh_api_alloc(ctx, bytes, (void **)&next);
    }
    if (s == MESH_OK) {
        for (size_t j = 0; j < nnz; j++)
            mesh_matrix_rowptr(result)[mesh_matrix_colidx(in[0])[j] + 1]++;
        for (size_t i = 0; i < cols; i++) {
            mesh_matrix_rowptr(result)[i + 1] += mesh_matrix_rowptr(result)[i];
            next[i] = mesh_matrix_rowptr(result)[i];
        }
        for (size_t i = 0; i < rows && s == MESH_OK; i++)
            for (size_t j = mesh_matrix_rowptr(in[0])[i]; j < mesh_matrix_rowptr(in[0])[i + 1]; j++) {
                size_t k = next[mesh_matrix_colidx(in[0])[j]]++;
                mesh_matrix_colidx(result)[k] = i;
                s = mesh_num_copy(ctx, &mesh_matrix_csrvalues(in[0])[j], &mesh_matrix_csrvalues(result)[k]);
                if (s != MESH_OK)
                    break;
            }
    }
    if (next)
        mesh_api_free(ctx, next, bytes);
    if (s == MESH_OK)
        *out = result;
    else if (result)
        mesh_value_release(result);
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_matrix_run_csr(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                                  const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_matrix_probe_csr(route, im, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    if (!strcmp(route->operation_id, "linear.compose"))
        return csr_compose(ctx, in, im, meta, bound, out);
    if (!strcmp(route->operation_id, "linear.add"))
        return csr_add(ctx, in, im, meta, bound, out);
    if (!strcmp(route->operation_id, "linear.transpose"))
        return csr_transpose(ctx, in, im, meta, bound, out);

    /* The remaining route applies the matrix to an explicit vector. */
    size_t n;
    const uint64_t *ids;
    const MeshNum *x;
    s = mesh_vector_view(in[1], &n, &ids, &x);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    for (size_t i = 0; i < n; ++i)
        if (ids[i] != i) {
            s = MESH_INVALID;
            goto done;
        }
    uint64_t *o;
    MeshNum *y;
    s = mesh_vector_new(ctx, &meta, &v, &o, &y);
    if (s != MESH_OK)
        goto done;
    for (size_t i = 0; i < im[0]->layout[MESH_MATRIX_ROWS]; i++) {
        o[i] = i;
        s = mesh_num_i64(ctx, im[0]->info.domain, 0, &y[i]);
        if (s != MESH_OK)
            goto done;
        for (size_t j = mesh_matrix_rowptr(in[0])[i]; j < mesh_matrix_rowptr(in[0])[i + 1]; j++) {
            s = mesh_matrix_add_product(ctx, im[0]->info.domain, &y[i], &mesh_matrix_csrvalues(in[0])[j],
                                        &x[mesh_matrix_colidx(in[0])[j]]);
            if (s != MESH_OK)
                goto done;
        }
    }
    *out = v;
    v = NULL;
done:
    if (v)
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}
