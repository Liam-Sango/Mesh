/* S22 — banded linear operators. */
/* Store a square matrix in row bands with fixed lower and upper bandwidths. Boundary padding must
 * be zero. The tridiagonal solve needs rational or interval coefficients and a provably
 * nonzero pivot at every step. */
/* For band width b, storage and application cost O(Nb). Multiplication costs O(N b₁ b₂). The
 * tridiagonal solve takes O(N) scalar operations. */

#include "specialists/linear/matrix_module.h"

static MeshApiStatus band_metadata(MeshDomain d, size_t n, size_t l, size_t u, size_t bits,
                                   MeshMetadata *meta)
{
    size_t width, count, bytes, heap;
    if (!mesh_api_add_size(l, u, &width) || !mesh_api_add_size(width, 1, &width) ||
        !mesh_api_mul_size(n, width, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
        !mesh_num_heap_bound(d, bits, count, &heap))
        return MESH_RANGE;
    *meta = mesh_api_metadata(MESH_KIND_BANDED, bytes, 0, 0);
    meta->layout[MESH_BAND_DIMENSION] = n;
    meta->layout[MESH_BAND_LOWER] = l;
    meta->layout[MESH_BAND_UPPER] = u;
    meta->layout[MESH_MATRIX_CELLS] = count;
    meta->info.domain = d;
    meta->info.guarantee = d == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    meta->info.coefficient_bits_upper = bits;
    if (!mesh_api_add_size(meta->retained_bytes, heap, &meta->retained_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static MeshApiStatus import_certified_diagonal(MeshContext *ctx, const MeshCertifiedDiagonalI64Input *input,
                                               MeshValue **out)
{
    const size_t n = input->dimension;
    size_t count, work, copy_work;
    if (!mesh_api_mul_size(n, n, &count) || count > SIZE_MAX / sizeof *input->values)
        return MESH_RANGE;
    if (count != input->value_count || (count && !input->values))
        return MESH_INVALID;
    MeshMetadata meta;
    MeshApiStatus status = band_metadata(MESH_DOMAIN_Z, n, 0, 0, 0, &meta);
    if (status != MESH_OK)
        return status;
    /* Count the dense scan and the bounded conversion of each retained i64.
     * The native constructor charges the payload copy/initialization. */
    const size_t payload = meta.info.stored_bytes ? meta.info.stored_bytes : 1;
    if ((!n && !mesh_api_add_size(meta.retained_bytes, 1, &meta.retained_bytes)) ||
        !mesh_api_mul_size(count, 8, &work) || !mesh_api_mul_size(n, 256, &copy_work) ||
        !mesh_api_add_size(work, copy_work, &work) || !mesh_api_add_size(work, payload, &work) ||
        !mesh_api_add_size(work, 16, &work))
        return MESH_RANGE;
    status = mesh_api_admit(ctx, work, meta.retained_bytes);
    if (status == MESH_OK)
        status = mesh_api_begin_kernel(ctx, work);
    if (status != MESH_OK)
        return status;

    for (size_t row = 0; row < n && status == MESH_OK; ++row) {
        for (size_t column = 0; column < n; ++column) {
            if (row != column && input->values[row * n + column] != 0) {
                status = MESH_INVALID;
                break;
            }
        }
    }
    MeshValue *value = NULL;
    if (status == MESH_OK)
        status = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &value);
    for (size_t row = 0; row < n && status == MESH_OK; ++row) {
        status =
            mesh_num_i64(ctx, MESH_DOMAIN_Z, input->values[row * n + row], &mesh_matrix_cells(value)[row]);
        if (status == MESH_OK) {
            const size_t bits = mesh_num_bits(MESH_DOMAIN_Z, &mesh_matrix_cells(value)[row]);
            if (bits > value->meta.info.coefficient_bits_upper)
                value->meta.info.coefficient_bits_upper = bits;
        }
    }
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    mesh_api_end_kernel(ctx);
    return status;
}

MeshApiStatus mesh_matrix_import_band(MeshContext *ctx, const char *id, const void *input, size_t sz,
                                      MeshValue **out)
{
    if (!strcmp(id, "linear.dense_diagonal_certified@1")) {
        if (!input || sz != sizeof(MeshCertifiedDiagonalI64Input))
            return MESH_INVALID;
        return import_certified_diagonal(ctx, input, out);
    }
    if (strcmp(id, "linear.banded@1"))
        return MESH_UNSUPPORTED;
    if (!input || sz != sizeof(MeshBandedInput))
        return MESH_INVALID;
    const MeshBandedInput *p = input;
    size_t width, count, bytes;
    if (!mesh_matrix_supported(p->domain))
        return MESH_UNSUPPORTED;
    if ((p->dimension && (p->lower >= p->dimension || p->upper >= p->dimension)) ||
        (!p->dimension && (p->lower || p->upper)))
        return MESH_INVALID;
    if (!mesh_api_add_size(p->lower, p->upper, &width) || !mesh_api_add_size(width, 1, &width) ||
        !mesh_api_mul_size(p->dimension, width, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &bytes))
        return MESH_RANGE;
    if (count != p->value_count || (count && !p->values))
        return MESH_INVALID;
    size_t work = 512;
    /* Charge band-slot location, padding validation and number bookkeeping
     * separately from clearing the payload and importing each number. */
    if (!mesh_matrix_matrix_add_work(count, 2 * sizeof(MeshNum) + 48, &work))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_charge(ctx, work);
    if (s != MESH_OK)
        return s;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_BANDED, bytes, 0, 0);
    meta.layout[MESH_BAND_DIMENSION] = p->dimension;
    meta.layout[MESH_BAND_LOWER] = p->lower;
    meta.layout[MESH_BAND_UPPER] = p->upper;
    meta.layout[MESH_MATRIX_CELLS] = count;
    meta.info.domain = p->domain;
    meta.info.guarantee = p->domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, bytes, &v);
    if (s != MESH_OK)
        return s;
    size_t bits = 1, heap = 0;
    for (size_t i = 0; i < count; i++) {
        s = mesh_num_import(ctx, p->domain, &p->values[i], &mesh_matrix_cells(v)[i]);
        if (s != MESH_OK)
            goto fail;
        size_t row = i / width, diag = i % width;
        if ((diag < p->lower && p->lower - diag > row) ||
            (diag >= p->lower && diag - p->lower >= p->dimension - row))
            if (!mesh_num_is_zero(p->domain, &mesh_matrix_cells(v)[i])) {
                s = MESH_INVALID;
                goto fail;
            }
        size_t b = mesh_num_bits(p->domain, &mesh_matrix_cells(v)[i]);
        if (b > bits)
            bits = b;
        if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&mesh_matrix_cells(v)[i]), &heap)) {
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

MeshApiStatus mesh_matrix_probe_band(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                     const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (!strcmp(route->operation_id, "linear.compose") ||
        !strcmp(route->operation_id, "linear.solve_tridiagonal")) {
        bool solve = !strcmp(route->operation_id, "linear.solve_tridiagonal");
        size_t n = in[0]->layout[MESH_BAND_DIMENSION], l = in[0]->layout[MESH_BAND_LOWER],
               u = in[0]->layout[MESH_BAND_UPPER], ops, sw, ss, heap;
        const MeshDomain d = in[0]->info.domain;
        const size_t fixed_bits = mesh_matrix_fixed_coefficient_bits(d);
        size_t bits = fixed_bits, arithmetic_bits = 0;
        const size_t rhs_dimension_slot = solve ? MESH_VECTOR_LENGTH : MESH_BAND_DIMENSION;
        if (req->attr_count || in[1]->layout[rhs_dimension_slot] != n || in[1]->info.domain != d)
            return MESH_INVALID;
        if (solve && (l > 1 || u > 1 || (d != MESH_DOMAIN_Q && d != MESH_DOMAIN_INTERVAL)))
            return MESH_UNSUPPORTED;
        if (!fixed_bits && (!mesh_api_add_size(in[0]->info.coefficient_bits_upper,
                                               in[1]->info.coefficient_bits_upper, &bits) ||
                            !mesh_api_add_size(bits, 2, &bits)))
            return MESH_RANGE;
        if (solve) {
            if (!mesh_api_add_size(n, 1, &ops))
                return MESH_RANGE;
            if (mesh_api_v2(ctx) && !fixed_bits) {
                /* Clear each augmented row by the product of its at most
                 * l+u+1 matrix denominators and one RHS denominator. Every
                 * minor has at most 4^n terms. Prefix solves and the full
                 * backward-substituted solution are ratios of these minors. */
                size_t row_bits;
                if (!mesh_api_mul_size(l + u + 1, in[0]->info.coefficient_bits_upper, &row_bits) ||
                    !mesh_api_add_size(row_bits, in[1]->info.coefficient_bits_upper, &row_bits) ||
                    !mesh_api_add_size(row_bits, 2, &row_bits) ||
                    !mesh_api_mul_size(n, row_bits, &bits) ||
                    !mesh_api_mul_size(2, bits, &arithmetic_bits))
                    return MESH_RANGE;
                /* Forward pivots and adjusted RHS have the previous
                 * leading minor and the current row scale in the
                 * denominator. Backward products multiply two ratios. */
            } else if (!fixed_bits) {
                size_t power = 0;
                for (size_t dim = n; dim; dim >>= 1)
                    power++;
                if (!mesh_api_add_size(bits, power + 2, &bits) || !mesh_api_mul_size(bits, ops, &bits) ||
                    !mesh_api_mul_size(bits, ops, &bits) || !mesh_api_mul_size(bits, 4, &bits))
                    return MESH_RANGE;
            }
            if (!mesh_api_mul_size(ops, 8, &ops))
                return MESH_RANGE;
            MeshApiStatus s = mesh_vector_metadata(d, n, bits, out);
            if (s != MESH_OK)
                return s;
        } else {
            size_t l2 = in[1]->layout[MESH_BAND_LOWER], u2 = in[1]->layout[MESH_BAND_UPPER], lo, up, w1, w2;
            if (!mesh_api_add_size(l, l2, &lo) || !mesh_api_add_size(u, u2, &up))
                return MESH_RANGE;
            if (n && lo >= n)
                lo = n - 1;
            if (n && up >= n)
                up = n - 1;
            if (!mesh_api_add_size(l, u, &w1) || !mesh_api_add_size(w1, 1, &w1) ||
                !mesh_api_add_size(l2, u2, &w2) || !mesh_api_add_size(w2, 1, &w2) ||
                !mesh_api_mul_size(n, w1, &ops) || !mesh_api_mul_size(ops, w2, &ops))
                return MESH_RANGE;
            /* Each output entry is one dot product. The overlap of a
             * row and a column contains at most min(w1,w2) factors.
             * A product of their denominators clears every prefix. */
            size_t terms = ops;
            if (mesh_api_v2(ctx) && d == MESH_DOMAIN_Q && n)
                terms = w1 < w2 ? w1 : w2;
            if (!fixed_bits && (!mesh_api_add_size(terms, 1, &terms) ||
                                !mesh_api_mul_size(bits, terms, &bits)))
                return MESH_RANGE;
            MeshApiStatus s = band_metadata(d, n, lo, up, bits, out);
            if (s != MESH_OK)
                return s;
        }
        if (!arithmetic_bits)
            arithmetic_bits = bits;
        if (!mesh_num_bound(d, arithmetic_bits, &sw, &ss) || !mesh_api_add_size(ops, 1, &ops) ||
            !mesh_api_mul_size(ops, sw, &bound->work) ||
            !mesh_api_mul_size(bound->work, solve ? 2 : 8, &bound->work) ||
            !mesh_api_add_size(bound->work, 4096, &bound->work) ||
            !mesh_api_add_size(solve ? n : 0, 8, &heap) || !mesh_num_heap_bound(d, arithmetic_bits, heap, &heap) ||
            !mesh_api_add_size(out->retained_bytes, ss, &bound->live_bytes) ||
            !mesh_api_add_size(bound->live_bytes, heap, &bound->live_bytes) ||
            !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
            return MESH_RANGE;
        if (solve) {
            size_t tmp;
            if (!mesh_api_mul_size(n, sizeof(MeshNum), &tmp) ||
                !mesh_api_add_size(bound->live_bytes, tmp, &bound->live_bytes) ||
                (mesh_api_v2(ctx) &&
                 (!mesh_api_add_size(bound->work, mesh_api_byte_work(tmp), &bound->work) ||
                  !mesh_matrix_matrix_add_work(n, 4, &bound->work))))
                return MESH_RANGE;
        }
        return MESH_OK;
    }
    if (!strcmp(route->operation_id, "linear.transpose")) {
        if (req->attr_count)
            return MESH_INVALID;
        *out = *in[0];
        out->layout[MESH_BAND_LOWER] = in[0]->layout[MESH_BAND_UPPER];
        out->layout[MESH_BAND_UPPER] = in[0]->layout[MESH_BAND_LOWER];
        const MeshDomain d = in[0]->info.domain;
        const size_t bits = in[0]->info.coefficient_bits_upper;
        const size_t limbs = bits / 32 + (bits % 32 != 0);
        size_t work = 512, copy = 3 * sizeof(MeshNum) + 96, heap;
        /* Include the initialized payload, coordinate visits and the
         * padded/active entry writes. Exact limb work covers reservation,
         * copying and heap initialization for each number. */
        if ((d != MESH_DOMAIN_INTERVAL &&
             !mesh_matrix_matrix_add_work(limbs, (d == MESH_DOMAIN_Q ? 2 : 1) * (2 * sizeof(uint32_t) + 1),
                                          &copy)) ||
            !mesh_api_add_size(work, out->info.stored_bytes, &work) ||
            !mesh_matrix_matrix_add_work(in[0]->layout[MESH_MATRIX_CELLS], copy, &work) ||
            !mesh_num_heap_bound(d, bits, 1, &heap) ||
            !mesh_api_add_size(out->retained_bytes, heap, &bound->live_bytes) ||
            !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
            return MESH_RANGE;
        bound->work = work;
        return MESH_OK;
    }
    /* Reuse the CSR application bound with every stored band slot charged
     * as a possible nonzero, including the zero padding near the edges. */
    MeshMetadata fake = *in[0];
    fake.layout[MESH_MATRIX_COLUMNS] = fake.layout[MESH_BAND_DIMENSION];
    fake.layout[MESH_CSR_NNZ] = in[0]->layout[MESH_MATRIX_CELLS];
    const MeshMetadata *args[] = {&fake, in[1]};
    return mesh_matrix_probe_csr(route, args, req, out, bound);
}

static MeshApiStatus band_compose(MeshContext *ctx, const MeshValue *const *in, const MeshMetadata *const *im,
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
    size_t n = meta.layout[MESH_BAND_DIMENSION], lo = meta.layout[MESH_BAND_LOWER],
           wo = lo + meta.layout[MESH_BAND_UPPER] + 1;
    size_t la = im[0]->layout[MESH_BAND_LOWER], wa = la + im[0]->layout[MESH_BAND_UPPER] + 1,
           lb = im[1]->layout[MESH_BAND_LOWER], wb = lb + im[1]->layout[MESH_BAND_UPPER] + 1;
    for (size_t i = 0; s == MESH_OK && i < n; i++)
        for (size_t k = 0; s == MESH_OK && k < wo; k++)
            s = mesh_num_i64(ctx, meta.info.domain, 0, &mesh_matrix_cells(result)[i * wo + k]);
    for (size_t i = 0; s == MESH_OK && i < n; i++)
        for (size_t a = 0; s == MESH_OK && a < wa; a++) {
            if ((a < la && la - a > i) || (a >= la && a - la >= n - i))
                continue;
            size_t j = a < la ? i - (la - a) : i + (a - la);
            for (size_t b = 0; s == MESH_OK && b < wb; b++) {
                if ((b < lb && lb - b > j) || (b >= lb && b - lb >= n - j))
                    continue;
                size_t k = b < lb ? j - (lb - b) : j + (b - lb), d = k < i ? lo - (i - k) : lo + (k - i);
                s = mesh_matrix_add_product(ctx, meta.info.domain, &mesh_matrix_cells(result)[i * wo + d],
                                            &mesh_matrix_cells(in[0])[i * wa + a],
                                            &mesh_matrix_cells(in[1])[j * wb + b]);
            }
        }
    if (s == MESH_OK)
        *out = result;
    else if (result)
        mesh_value_release(result);
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus band_solve_tridiagonal(MeshContext *ctx, const MeshValue *const *in,
                                            const MeshMetadata *const *im, MeshMetadata meta,
                                            MeshApiBound bound, MeshValue **out)
{
    MeshApiStatus s;
    size_t len;
    const uint64_t *ids;
    const MeshNum *rhs;
    s = mesh_vector_view(in[1], &len, &ids, &rhs);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < len; i++) {
        if (mesh_api_v2(ctx)) {
            /* Visit, load, compare. This prefix precedes kernel admission. */
            s = mesh_api_charge(ctx, 3);
            if (s != MESH_OK)
                return s;
            bound.work -= 3;
        }
        if (ids[i] != i)
            return MESH_INVALID;
    }
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    MeshValue *result = NULL;
    uint64_t *outids = NULL;
    MeshNum *y = NULL, *c = NULL;
    MeshNum pivot = {0}, prod = {0}, temp = {0}, zero = {0};
    size_t bytes = 0, n = im[0]->layout[MESH_BAND_DIMENSION], lo = im[0]->layout[MESH_BAND_LOWER],
           up = im[0]->layout[MESH_BAND_UPPER], w = lo + up + 1;
    s = mesh_vector_new(ctx, &meta, &result, &outids, &y);
    if (s == MESH_OK && n) {
        if (!mesh_api_mul_size(n, sizeof(MeshNum), &bytes))
            s = MESH_RANGE;
        else
            s = mesh_api_alloc(ctx, bytes, (void **)&c);
        if (s == MESH_OK && mesh_api_v2(ctx)) {
            /* Fund initialization and the mandatory cleanup walk together. */
#ifdef MESH_BENCH_RECOUNT
            mesh_recount_expected(meta.layout[MESH_VECTOR_LENGTH] + bytes / 4 + (bytes % 4 != 0));
#endif
            s = mesh_api_charge(ctx, mesh_api_byte_work(bytes) + n);
            if (s != MESH_OK) {
                mesh_api_free(ctx, c, bytes);
                c = NULL;
            }
        }
        if (s == MESH_OK)
            memset(c, 0, bytes);
    }
    if (s == MESH_OK)
        s = mesh_num_i64(ctx, meta.info.domain, 0, &zero);
    for (size_t i = 0; s == MESH_OK && i < n; i++) {
        outids[i] = i;
        const MeshNum *diag = &mesh_matrix_cells(in[0])[i * w + lo];
        const MeshNum *sub = lo ? &mesh_matrix_cells(in[0])[i * w + lo - 1] : &zero;
        const MeshNum *super = up ? &mesh_matrix_cells(in[0])[i * w + lo + 1] : &zero;
        if (i) {
            s = mesh_num_mul(ctx, meta.info.domain, sub, &c[i - 1], &prod);
            if (s == MESH_OK)
                s = mesh_num_sub(ctx, meta.info.domain, diag, &prod, &pivot);
            mesh_num_clear(ctx, &prod);
            if (s == MESH_OK)
                s = mesh_num_mul(ctx, meta.info.domain, sub, &y[i - 1], &prod);
            if (s == MESH_OK)
                s = mesh_num_sub(ctx, meta.info.domain, &rhs[i], &prod, &temp);
            mesh_num_clear(ctx, &prod);
        } else {
            s = mesh_num_copy(ctx, diag, &pivot);
            if (s == MESH_OK)
                s = mesh_num_copy(ctx, &rhs[i], &temp);
        }
        if (s == MESH_OK)
            s = mesh_num_div(ctx, meta.info.domain, super, &pivot, &c[i]);
        if (s == MESH_OK)
            s = mesh_num_div(ctx, meta.info.domain, &temp, &pivot, &y[i]);
        mesh_num_clear(ctx, &pivot);
        mesh_num_clear(ctx, &temp);
    }
    for (size_t i = n; s == MESH_OK && i > 1; i--) {
        s = mesh_num_mul(ctx, meta.info.domain, &c[i - 2], &y[i - 1], &prod);
        if (s == MESH_OK)
            s = mesh_num_sub(ctx, meta.info.domain, &y[i - 2], &prod, &temp);
        mesh_num_clear(ctx, &prod);
        if (s == MESH_OK) {
            mesh_num_clear(ctx, &y[i - 2]);
            y[i - 2] = temp;
            memset(&temp, 0, sizeof temp);
        }
    }
    mesh_num_clear(ctx, &pivot);
    mesh_num_clear(ctx, &prod);
    mesh_num_clear(ctx, &temp);
    mesh_num_clear(ctx, &zero);
    if (c) {
        for (size_t i = 0; i < n; i++)
            mesh_num_clear(ctx, &c[i]);
        mesh_api_free(ctx, c, bytes);
    }
    if (s == MESH_OK)
        *out = result;
    else if (result)
        mesh_value_release(result);
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus band_transpose(MeshContext *ctx, const MeshValue *const *in, MeshMetadata meta,
                                    MeshApiBound bound, MeshValue **out)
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
    size_t dim = meta.layout[MESH_BAND_DIMENSION], lower = meta.layout[MESH_BAND_LOWER],
           width = lower + meta.layout[MESH_BAND_UPPER] + 1;
    for (size_t i = 0; s == MESH_OK && i < dim; i++)
        for (size_t k = 0; s == MESH_OK && k < width; k++) {
            if ((k < lower && lower - k > i) || (k >= lower && k - lower >= dim - i))
                s = mesh_num_i64(ctx, meta.info.domain, 0, &mesh_matrix_cells(result)[i * width + k]);
            else {
                size_t j = k < lower ? i - (lower - k) : i + (k - lower);
                s = mesh_num_copy(ctx, &mesh_matrix_cells(in[0])[j * width + width - 1 - k],
                                  &mesh_matrix_cells(result)[i * width + k]);
            }
        }
    if (s == MESH_OK)
        *out = result;
    else if (result)
        mesh_value_release(result);
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_matrix_run_band(MeshContext *ctx, const MeshBuiltinRoute *route,
                                   const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_matrix_probe_band(ctx, route, im, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    if (!strcmp(route->operation_id, "linear.compose"))
        return band_compose(ctx, in, im, meta, bound, out);
    if (!strcmp(route->operation_id, "linear.solve_tridiagonal"))
        return band_solve_tridiagonal(ctx, in, im, meta, bound, out);
    if (!strcmp(route->operation_id, "linear.transpose"))
        return band_transpose(ctx, in, meta, bound, out);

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
    for (size_t i = 0; i < n; i++)
        if (ids[i] != i) {
            s = MESH_INVALID;
            goto done;
        }
    uint64_t *o;
    MeshNum *y;
    size_t lower = im[0]->layout[MESH_BAND_LOWER], width = lower + im[0]->layout[MESH_BAND_UPPER] + 1;
    s = mesh_vector_new(ctx, &meta, &v, &o, &y);
    if (s != MESH_OK)
        goto done;
    for (size_t i = 0; i < n; i++) {
        o[i] = i;
        s = mesh_num_i64(ctx, im[0]->info.domain, 0, &y[i]);
        if (s != MESH_OK)
            goto done;
        for (size_t k = 0; k < width; k++) {
            if ((k < lower && lower - k > i) || (k >= lower && k - lower >= n - i))
                continue;
            size_t j = k < lower ? i - (lower - k) : i + (k - lower);
            s = mesh_matrix_add_product(ctx, im[0]->info.domain, &y[i],
                                        &mesh_matrix_cells(in[0])[i * width + k], &x[j]);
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
