/* S20 — low rank matrices. */
/* Store an N×M matrix as UVᵀ with U of shape N×r and V of shape M×r. Supply compatible factors,
 * dimensions and arithmetic. Mesh checks the resulting rank and coefficient bounds. */
/* Storage and matrix-vector work scale with (N+M)r. Composition with rank s forms the r×s cross
 * product and uses O((N+M)rs) arithmetic. */

#include "specialists/linear/matrix_module.h"

static MeshApiStatus metadata(MeshDomain d, size_t n, size_t m, size_t r, size_t bits, MeshMetadata *out)
{
    size_t count, bytes, heap;
    if (!mesh_api_add_size(n, m, &count) || !mesh_api_mul_size(count, r, &count) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) || !mesh_num_heap_bound(d, bits, count, &heap))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_LOW_RANK, bytes, 0, 0);
    out->layout[MESH_MATRIX_ROWS] = n;
    out->layout[MESH_MATRIX_COLUMNS] = m;
    out->layout[MESH_LOW_RANK_RANK] = r;
    out->layout[MESH_MATRIX_CELLS] = count;
    out->info.domain = d;
    out->info.rank_upper = r;
    out->info.coefficient_bits_upper = bits;
    out->info.guarantee = d == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    if (!mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_matrix_import_lr(MeshContext *ctx, const char *id, const void *input, size_t sz,
                                    MeshValue **out)
{
    if (strcmp(id, "linear.low_rank@1"))
        return MESH_UNSUPPORTED;
    if (!input || sz != sizeof(MeshLowRankInput))
        return MESH_INVALID;
    const MeshLowRankInput *p = input;
    size_t uc, vc, total;
    if (!mesh_matrix_supported(p->domain))
        return MESH_UNSUPPORTED;
    if (!mesh_api_mul_size(p->rows, p->rank, &uc) || !mesh_api_mul_size(p->columns, p->rank, &vc) ||
        !mesh_api_add_size(uc, vc, &total))
        return MESH_RANGE;
    if (uc != p->u_count || vc != p->v_count || (uc && !p->u) || (vc && !p->v))
        return MESH_INVALID;
    MeshMetadata meta;
    MeshApiStatus s = metadata(p->domain, p->rows, p->columns, p->rank, 1, &meta);
    if (s != MESH_OK)
        return s;
    size_t work;
    if (!mesh_api_add_size(total, 1, &work))
        return MESH_RANGE;
    s = mesh_api_charge(ctx, work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s != MESH_OK)
        return s;
    size_t bits = 1, heap = 0;
    for (size_t i = 0; i < total; i++) {
        s = mesh_num_import(ctx, p->domain, i < uc ? &p->u[i] : &p->v[i - uc], &mesh_matrix_cells(v)[i]);
        if (s != MESH_OK)
            goto fail;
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

static bool low_rank_product_bits(const MeshMetadata *a, const MeshMetadata *b, size_t *bits)
{
    const size_t m = a->layout[MESH_MATRIX_COLUMNS], r = a->layout[MESH_LOW_RANK_RANK];
    size_t terms, left, right;
    const bool rational = a->info.domain == MESH_DOMAIN_Q;
    /* One output entry of U(V^T x) or U(V^T P) uses one row of U,
     * the V block, and one column of the other operand. A common
     * denominator counts each selected slot once. For integers, each
     * term just contains two factors from a and one from b. */
    return mesh_api_mul_size(m, r, &terms) && mesh_api_add_size(terms, r, &left) &&
           mesh_api_mul_size(rational ? left : 2, a->info.coefficient_bits_upper, &left) &&
           mesh_api_mul_size(rational && m ? m : 1, b->info.coefficient_bits_upper, &right) &&
           mesh_api_add_size(left, right, bits) && mesh_api_add_size(*bits, mesh_api_ceil_log2(terms), bits);
}

MeshApiStatus mesh_matrix_probe_low_rank(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                         const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *a = in[0], *b = route->input_count == 2 ? in[1] : NULL;
    size_t n = a->layout[MESH_MATRIX_ROWS], m = a->layout[MESH_MATRIX_COLUMNS],
           r = a->layout[MESH_LOW_RANK_RANK], nout = n, mout = m, rout = r, ops = 1,
           bits = a->info.coefficient_bits_upper;
    MeshDomain d = a->info.domain;
    if (req->attr_count)
        return MESH_INVALID;
    if (b && b->info.domain != d)
        return MESH_INVALID;
    if (!strcmp(route->operation_id, "linear.apply")) {
        if (b->layout[MESH_VECTOR_LENGTH] != m)
            return MESH_INVALID;
        if (!mesh_api_add_size(n, m, &ops) || !mesh_api_mul_size(ops, r, &ops) ||
            !mesh_api_add_size(ops, n, &ops) || !mesh_api_add_size(ops, r, &ops) ||
            (d != MESH_DOMAIN_INTERVAL && !low_rank_product_bits(a, b, &bits)))
            return MESH_RANGE;
    } else if (!strcmp(route->operation_id, "linear.transpose")) {
        nout = m;
        mout = n;
        ops = a->layout[MESH_MATRIX_CELLS];
    } else if (!strcmp(route->operation_id, "linear.add")) {
        if (b->layout[MESH_MATRIX_ROWS] != n || b->layout[MESH_MATRIX_COLUMNS] != m)
            return MESH_INVALID;
        if (!mesh_api_add_size(r, b->layout[MESH_LOW_RANK_RANK], &rout) ||
            !mesh_api_add_size(a->layout[MESH_MATRIX_CELLS], b->layout[MESH_MATRIX_CELLS], &ops))
            return MESH_RANGE;
        if (b->info.coefficient_bits_upper > bits)
            bits = b->info.coefficient_bits_upper;
    } else if (!strcmp(route->operation_id, "linear.compose")) {
        if (m != b->layout[MESH_MATRIX_ROWS])
            return MESH_INVALID;
        mout = b->layout[MESH_MATRIX_COLUMNS];
        rout = b->layout[MESH_LOW_RANK_RANK];
        size_t copies;
        if (!mesh_api_add_size(m, n, &ops) || !mesh_api_add_size(ops, 1, &ops) ||
            !mesh_api_mul_size(ops, r, &ops) || !mesh_api_mul_size(ops, rout, &ops) ||
            !mesh_api_add_size(n, mout, &copies) || !mesh_api_mul_size(copies, rout, &copies) ||
            !mesh_api_add_size(ops, copies, &ops) ||
            (d != MESH_DOMAIN_INTERVAL && !low_rank_product_bits(a, b, &bits)))
            return MESH_RANGE;
    } else if (!strcmp(route->operation_id, "linear.trace")) {
        if (n != m)
            return MESH_INVALID;
        if (!mesh_api_mul_size(n, r, &ops))
            return MESH_RANGE;
        if (d != MESH_DOMAIN_INTERVAL) {
            size_t slots;
            if (!mesh_api_mul_size(d == MESH_DOMAIN_Q ? ops : 1, 2, &slots) ||
                !mesh_api_mul_size(bits, slots, &bits) ||
                !mesh_api_add_size(bits, mesh_api_ceil_log2(ops), &bits))
                return MESH_RANGE;
        }
    } else
        return MESH_UNSUPPORTED;
    if (d == MESH_DOMAIN_INTERVAL)
        bits = 64;
    else if (!bits)
        bits = 1;
    if (!mesh_api_add_size(ops, 1, &ops))
        return MESH_RANGE;
    MeshApiStatus s;
    if (!strcmp(route->operation_id, "linear.apply"))
        s = mesh_vector_metadata(d, n, bits, out);
    else if (!strcmp(route->operation_id, "linear.trace")) {
        *out = mesh_native_scalar_metadata(d, bits);
        s = MESH_OK;
    } else
        s = metadata(d, nout, mout, rout, bits, out);
    if (s != MESH_OK)
        return s;
    size_t sw, ss, heap, tmp;
    if (!mesh_num_bound(d, bits, &sw, &ss) || !mesh_api_mul_size(ops, sw, &bound->work) ||
        !mesh_api_mul_size(bound->work, 8, &bound->work) ||
        !mesh_api_add_size(bound->work, 4096, &bound->work) || !mesh_num_heap_bound(d, bits, 4, &heap) ||
        !mesh_api_add_size(ss, heap, &tmp) ||
        !mesh_api_add_size(tmp, out->retained_bytes, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    if (!strcmp(route->operation_id, "linear.compose")) {
        size_t count, bytes, h;
        if (!mesh_api_mul_size(r, rout, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
            !mesh_num_heap_bound(d, bits, count, &h) || !mesh_api_add_size(bytes, h, &bytes) ||
            !mesh_api_add_size(bound->live_bytes, bytes, &bound->live_bytes))
            return MESH_RANGE;
    }
    return MESH_OK;
}

MeshApiStatus mesh_matrix_run_low_rank(MeshContext *ctx, const MeshBuiltinRoute *route,
                                       const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_matrix_probe_low_rank(route, im, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    size_t n = im[0]->layout[MESH_MATRIX_ROWS], m = im[0]->layout[MESH_MATRIX_COLUMNS],
           r = im[0]->layout[MESH_LOW_RANK_RANK];
    MeshDomain d = im[0]->info.domain;
    size_t vn = 0;
    const uint64_t *ids = NULL;
    const MeshNum *vec = NULL;
    if (!strcmp(route->operation_id, "linear.apply")) {
        s = mesh_vector_view(in[1], &vn, &ids, &vec);
        if (s != MESH_OK)
            return s;
        for (size_t i = 0; i < vn; i++)
            if (ids[i] != i)
                return MESH_INVALID;
    }
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    /* Keep temporary scalar ownership in one cleanup path. Only matrix composition needs the
     * additional rank-by-rank cross product. */
    MeshNum total = {0}, inner = {0}, *cross = NULL;
    size_t cross_count = 0, cross_bytes = 0;
    MeshNum *dst = NULL;
    uint64_t *outids = NULL;
    if (!strcmp(route->operation_id, "linear.apply")) {
        s = mesh_vector_new(ctx, &meta, &v, &outids, &dst);
        if (s != MESH_OK)
            goto done;
        for (size_t i = 0; i < n; i++) {
            outids[i] = i;
            s = mesh_num_i64(ctx, d, 0, &dst[i]);
            if (s != MESH_OK)
                goto done;
        }
        for (size_t k = 0; k < r; k++) {
            s = mesh_num_i64(ctx, d, 0, &inner);
            if (s != MESH_OK)
                goto done;
            for (size_t j = 0; j < m; j++) {
                s = mesh_matrix_add_product(ctx, d, &inner, &mesh_matrix_cells(in[0])[n * r + j * r + k],
                                            &vec[j]);
                if (s != MESH_OK)
                    goto done;
            }
            for (size_t i = 0; i < n; i++) {
                s = mesh_matrix_add_product(ctx, d, &dst[i], &mesh_matrix_cells(in[0])[i * r + k], &inner);
                if (s != MESH_OK)
                    goto done;
            }
            mesh_num_clear(ctx, &inner);
        }
    } else if (!strcmp(route->operation_id, "linear.trace")) {
        s = mesh_num_i64(ctx, d, 0, &total);
        if (s != MESH_OK)
            goto done;
        for (size_t i = 0; i < n; i++)
            for (size_t k = 0; k < r; k++) {
                s = mesh_matrix_add_product(ctx, d, &total, &mesh_matrix_cells(in[0])[i * r + k],
                                            &mesh_matrix_cells(in[0])[n * r + i * r + k]);
                if (s != MESH_OK)
                    goto done;
            }
        s = mesh_native_number(ctx, d, &total, &v);
        if (s != MESH_OK)
            goto done;
    } else {
        s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
        if (s != MESH_OK)
            goto done;
        dst = mesh_matrix_cells(v);
        if (!strcmp(route->operation_id, "linear.transpose")) {
            for (size_t i = 0; i < meta.layout[MESH_MATRIX_CELLS]; i++) {
                size_t src = i < m * r ? n * r + i : i - m * r;
                s = mesh_num_copy(ctx, &mesh_matrix_cells(in[0])[src], &dst[i]);
                if (s != MESH_OK)
                    goto done;
            }
        } else if (!strcmp(route->operation_id, "linear.add")) {
            size_t q = im[1]->layout[MESH_LOW_RANK_RANK], t = r + q;
            for (size_t i = 0; i < n + m; i++)
                for (size_t k = 0; k < t; k++) {
                    const MeshNum *src = k < r ? &mesh_matrix_cells(in[0])[i * r + k]
                                               : &mesh_matrix_cells(in[1])[i * q + k - r];
                    s = mesh_num_copy(ctx, src, &dst[i * t + k]);
                    if (s != MESH_OK)
                        goto done;
                }
        } else {
            size_t q = im[1]->layout[MESH_LOW_RANK_RANK], p = im[1]->layout[MESH_MATRIX_COLUMNS];
            /* Compute V^T P once, then associate with U. */
            if (!mesh_api_mul_size(r, q, &cross_count) ||
                !mesh_api_mul_size(cross_count, sizeof(MeshNum), &cross_bytes)) {
                s = MESH_RANGE;
                goto done;
            }
            if (cross_bytes) {
                s = mesh_api_alloc(ctx, cross_bytes, (void **)&cross);
                if (s != MESH_OK)
                    goto done;
                memset(cross, 0, cross_bytes);
            }
            for (size_t h = 0; h < r; h++)
                for (size_t k = 0; k < q; k++) {
                    s = mesh_num_i64(ctx, d, 0, &cross[h * q + k]);
                    if (s != MESH_OK)
                        goto done;
                    for (size_t j = 0; j < m; j++) {
                        s = mesh_matrix_add_product(ctx, d, &cross[h * q + k],
                                                    &mesh_matrix_cells(in[0])[n * r + j * r + h],
                                                    &mesh_matrix_cells(in[1])[j * q + k]);
                        if (s != MESH_OK)
                            goto done;
                    }
                }
            for (size_t i = 0; i < n; i++)
                for (size_t k = 0; k < q; k++) {
                    s = mesh_num_i64(ctx, d, 0, &dst[i * q + k]);
                    if (s != MESH_OK)
                        goto done;
                    for (size_t h = 0; h < r; h++) {
                        s = mesh_matrix_add_product(ctx, d, &dst[i * q + k],
                                                    &mesh_matrix_cells(in[0])[i * r + h], &cross[h * q + k]);
                        if (s != MESH_OK)
                            goto done;
                    }
                }
            for (size_t i = 0; i < p * q; i++) {
                s = mesh_num_copy(ctx, &mesh_matrix_cells(in[1])[m * q + i], &dst[n * q + i]);
                if (s != MESH_OK)
                    goto done;
            }
        }
    }
    *out = v;
    v = NULL;
done:
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &inner);
    if (cross) {
        for (size_t i = 0; i < cross_count; i++)
            mesh_num_clear(ctx, &cross[i]);
        mesh_api_free(ctx, cross, cross_bytes);
    }
    if (v)
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}
