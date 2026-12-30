/* S10 — binary affine maps. */
/* Evaluate or compose affine maps x ↦ Ax XOR b and count images or preimages by rank. Matrix rows
 * and bias need zero padding. Inner axis labels must match in order. */
/* An m×n matrix needs m ceil(n/64) words. Elimination uses at most m min(m,n) packed row
 * additions. */

#include "specialists/discrete/discrete_module.h"

/* Affine payload: input IDs, output IDs, packed rows, packed bias. */
MeshApiStatus mesh_discrete_affine_view(const MeshValue *v, size_t *rows, size_t *cols,
                                        const uint64_t **input_ids, const uint64_t **output_ids,
                                        const uint64_t **matrix, const uint64_t **bias)
{
    if (!v || v->meta.kind != MESH_KIND_AFFINE_GF2 || !rows || !cols || !input_ids || !output_ids ||
        !matrix || !bias)
        return MESH_INVALID;
    *rows = v->meta.layout[MESH_AFFINE_OUTPUTS];
    *cols = v->meta.layout[MESH_AFFINE_INPUTS];
    size_t stride = v->meta.layout[MESH_AFFINE_WORDS];
    const uint64_t *p = v->data.native.payload;
    *input_ids = p;
    p += *cols;
    *output_ids = p;
    p += *rows;
    *matrix = p;
    p += *rows * stride;
    *bias = p;
    return MESH_OK;
}

bool mesh_discrete_affine_bytes(size_t m, size_t n, size_t *bytes, size_t *stride)
{
    size_t mw, count, matrix;
    if (!mesh_discrete_words_for(n, stride) || !mesh_discrete_words_for(m, &mw) ||
        !mesh_api_mul_size(m, *stride, &matrix) || !mesh_api_add_size(n, m, &count) ||
        !mesh_api_add_size(count, matrix, &count) || !mesh_api_add_size(count, mw, &count) ||
        !mesh_api_add_size(count, 1, &count) || !mesh_api_mul_size(count, sizeof(uint64_t), bytes))
        return false;
    return true;
}

LinearView mesh_discrete_linear_view(const MeshValue *v)
{
    LinearView x = {v->meta.layout[MESH_AFFINE_OUTPUTS],
                    v->meta.layout[MESH_AFFINE_INPUTS],
                    v->meta.layout[MESH_AFFINE_WORDS],
                    NULL,
                    NULL,
                    NULL,
                    NULL};
    x.ids = v->data.native.payload;
    x.rows = x.ids + x.n;
    x.a = x.rows + x.m;
    x.b = x.a + x.m * x.w;
    return x;
}

bool mesh_discrete_bit_at(const uint64_t *p, size_t i)
{
    return (p[i / 64] >> (i % 64)) & 1u;
}

void mesh_discrete_set_bit(uint64_t *p, size_t i)
{
    p[i / 64] |= UINT64_C(1) << (i % 64);
}

bool mesh_discrete_augmented_bytes(size_t rows, size_t words, size_t *stride, size_t *bytes)
{
    return mesh_api_add_size(words, 1, stride) && mesh_api_mul_size(rows, *stride, bytes) &&
           mesh_api_mul_size(*bytes, sizeof(uint64_t), bytes);
}

static bool packed_elimination_work(size_t rows, size_t columns, size_t stride, size_t *work)
{
    const size_t rank = rows < columns ? rows : columns;
    size_t row_steps, scans;
    return mesh_api_mul_size(rank, rows, &row_steps) && mesh_api_add_size(row_steps, rank, &row_steps) &&
           mesh_api_add_size(row_steps, rows, &row_steps) && mesh_api_mul_size(row_steps, stride, work) &&
           mesh_api_add_size(columns, 1, &scans) && mesh_api_mul_size(scans, rows, &scans) &&
           mesh_api_add_size(*work, scans, work);
}

MeshApiStatus mesh_discrete_probe_linear(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                         const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    const char *op = r->operation_id;
    size_t m = in[0]->layout[MESH_AFFINE_OUTPUTS], n = in[0]->layout[MESH_AFFINE_INPUTS], om = m, on = n,
           bytes = 0, w = 0, work, t, scratch;
    const bool project = !strcmp(op, "constraints.project"), eval = !strcmp(op, "map.evaluate"),
               pre = !strcmp(op, "map.preimage_count"), compose = !strcmp(op, "map.compose"),
               intersect = !strcmp(op, "constraints.intersect");
    if (eval || pre || project) {
        const char *key = project ? "retain" : eval ? "input" : "target";
        const MeshAttr *a = mesh_native_attr(req, key, MESH_ATTR_U64_LIST);
        if (req->attr_count != 1 || !a || (a->as.u64_list.length && !a->as.u64_list.data))
            return MESH_INVALID;
        if (!project && a->as.u64_list.length != (eval ? n : m))
            return MESH_INVALID;
        if (project) {
            on = a->as.u64_list.length;
            if (on > n)
                return MESH_INVALID;
        }
    } else if (req->attr_count)
        return MESH_INVALID;
    if (compose) {
        if (n != in[1]->layout[MESH_AFFINE_OUTPUTS])
            return MESH_INVALID;
        on = in[1]->layout[MESH_AFFINE_INPUTS];
    }
    if (intersect) {
        if (n != in[1]->layout[MESH_AFFINE_INPUTS] ||
            !mesh_api_add_size(m, in[1]->layout[MESH_AFFINE_OUTPUTS], &om))
            return MESH_INVALID;
    }
    if (r->output == MESH_KIND_AFFINE_GF2 || r->output == MESH_KIND_CONSTRAINTS) {
        if (!mesh_discrete_affine_bytes(om, on, &bytes, &w))
            return MESH_RANGE;
    }
    if (r->output == MESH_KIND_U64_VECTOR) {
        size_t len = eval ? m : n;
        if (!mesh_api_mul_size(len, 8, &bytes))
            return MESH_RANGE;
    }
    if (r->output == MESH_KIND_COUNT_SPARSE) {
        MeshApiStatus z = mesh_native_count_metadata(1, 1, n, out);
        if (z != MESH_OK)
            return z;
    } else if (r->output == MESH_KIND_U64_VECTOR) {
        *out = mesh_api_metadata(r->output, bytes, 0, 0);
        out->layout[MESH_VECTOR_LENGTH] = eval ? m : n;
    } else {
        *out = mesh_api_metadata(r->output, bytes, on, 0);
        out->layout[MESH_AFFINE_OUTPUTS] = om;
        out->layout[MESH_AFFINE_INPUTS] = on;
        out->layout[MESH_AFFINE_WORDS] = w;
    }
    if (r->output == MESH_KIND_COUNT_SPARSE) {
        size_t stride;
        /* Bounds per-row copies, swaps and XORs, plus pivot scans over
         * individual bits. The augmentation is one RHS word per row. */
        if (!mesh_discrete_augmented_bytes(m, in[0]->layout[MESH_AFFINE_WORDS], &stride, &scratch) ||
            !packed_elimination_work(m, n, stride, &work) || !mesh_api_mul_size(work, 32, &work) ||
            !mesh_api_add_size(work, 4096, &b->work) ||
            !mesh_api_add_size(scratch, out->retained_bytes, &b->live_bytes) ||
            !mesh_api_add_size(b->live_bytes, 4096, &b->live_bytes))
            return MESH_RANGE;
        return MESH_OK;
    }
    if (eval) {
        /* Evaluation scans the input bits and the matrix entries. The only
         * temporary allocation is the unpacked output used to build the value. */
        if (!mesh_api_mul_size(m, n, &work) || !mesh_api_add_size(work, n, &work) ||
            !mesh_api_add_size(work, m, &work) || !mesh_api_mul_size(work, 4, &work) ||
            !mesh_api_mul_size(bytes, 2, &t) || !mesh_api_add_size(work, t, &work) ||
            !mesh_api_add_size(work, 4096, &b->work) ||
            !mesh_api_add_size(bytes, out->retained_bytes, &b->live_bytes))
            return MESH_RANGE;
        return MESH_OK;
    }
    if (compose || intersect) {
        /* Both kernels write directly to the admitted packed value. */
        work = 0;
        if ((compose && (!mesh_api_add_size(w, 3, &t) || !mesh_api_mul_size(t, n, &work) ||
                         !mesh_api_mul_size(work, m, &work))) ||
            !mesh_api_add_size(work, n, &work) || !mesh_api_add_size(work, om, &work) ||
            !mesh_api_add_size(work, on, &work) || !mesh_api_mul_size(work, 16, &work) ||
            !mesh_api_add_size(work, bytes, &work) || !mesh_api_add_size(work, 4096, &b->work))
            return MESH_RANGE;
        b->live_bytes = out->retained_bytes;
        return MESH_OK;
    }
    size_t stride, scans;
    if (!mesh_discrete_augmented_bytes(m, in[0]->layout[MESH_AFFINE_WORDS], &stride, &scratch) ||
        !packed_elimination_work(m, project ? n - on : n, stride, &work))
        return MESH_RANGE;
    if (project) {
        /* Resolve the ordered retained labels, then copy residual equations. */
        if (!mesh_api_mul_size(n, on, &scans) || !mesh_api_mul_size(scans, 3, &scans) ||
            !mesh_api_add_size(scans, n, &scans) || !mesh_api_mul_size(m, on, &t) ||
            !mesh_api_add_size(scans, t, &scans) || !mesh_api_add_size(scans, m, &scans) ||
            !mesh_api_mul_size(n, sizeof(size_t), &t))
            return MESH_RANGE;
    } else {
        /* Find each pivot's label and return one unpacked witness. */
        if (!mesh_api_mul_size(m, n, &scans) || !mesh_api_add_size(scans, n, &scans))
            return MESH_RANGE;
        t = bytes;
    }
    if (!mesh_api_add_size(work, scans, &work) || !mesh_api_mul_size(work, 32, &work) ||
        !mesh_api_add_size(work, bytes, &work) || !mesh_api_add_size(work, 4096, &b->work) ||
        !mesh_api_add_size(scratch, t, &scratch) ||
        !mesh_api_add_size(scratch, out->retained_bytes, &b->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_discrete_run_linear(MeshContext *ctx, const MeshBuiltinRoute *r,
                                       const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *mi[2] = {&in[0]->meta, NULL};
    if (r->input_count == 2)
        mi[1] = &in[1]->meta;
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_discrete_probe_linear(r, mi, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    if ((s = mesh_api_admit(ctx, bound.work, bound.live_bytes)) != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, bound.work)) != MESH_OK)
        return s;
    LinearView x = mesh_discrete_linear_view(in[0]), y = {0};
    const char *op = r->operation_id;
    if (r->input_count == 2)
        y = mesh_discrete_linear_view(in[1]);
    bool compose = !strcmp(op, "map.compose"), intersect = !strcmp(op, "constraints.intersect"),
         eval = !strcmp(op, "map.evaluate");
    bool project = !strcmp(op, "constraints.project"), pre = !strcmp(op, "map.preimage_count");
    if (r->output == MESH_KIND_COUNT_SPARSE) {
        s = mesh_discrete_run_packed_count(ctx, x, !strcmp(op, "map.image_count"),
                                           pre ? mesh_native_attr(req, "target", MESH_ATTR_U64_LIST) : NULL,
                                           out);
        goto done;
    }
    if (compose && x.n && memcmp(x.ids, y.rows, x.n * 8)) {
        s = MESH_INVALID;
        goto done;
    }
    if (intersect && x.n && memcmp(x.ids, y.ids, x.n * 8)) {
        s = MESH_INVALID;
        goto done;
    }
    if (eval) {
        const MeshAttr *q = mesh_native_attr(req, "input", MESH_ATTR_U64_LIST);
        size_t len = x.m * 8;
        uint64_t *v = NULL;
        for (size_t j = 0; j < x.n; j++)
            if (q->as.u64_list.data[j] > 1) {
                s = MESH_INVALID;
                goto done;
            }
        if (len) {
            v = mesh_api_alloc_storage(ctx, len, &s);
            if (s != MESH_OK)
                goto done;
        }
        for (size_t i = 0; i < x.m; i++) {
            uint64_t z = mesh_discrete_bit_at(x.b, i);
            for (size_t j = 0; j < x.n; j++)
                z ^= (uint64_t)(mesh_discrete_bit_at(x.a + i * x.w, j) && q->as.u64_list.data[j]);
            v[i] = z;
        }
        s = mesh_native_u64_vector(ctx, v, x.m, out);
        if (len)
            mesh_api_free(ctx, v, len);
        goto done;
    }
    if (compose || intersect) {
        MeshValue *v = NULL;
        s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
        if (s != MESH_OK)
            goto done;
        uint64_t *p = v->data.native.payload, *oids = p;
        size_t n = meta.layout[MESH_AFFINE_INPUTS], m = meta.layout[MESH_AFFINE_OUTPUTS],
               w = meta.layout[MESH_AFFINE_WORDS];
        p += n;
        uint64_t *rids = p;
        p += m;
        uint64_t *a = p, *bias = a + m * w;
        if (compose) {
            if (n)
                memcpy(oids, y.ids, n * 8);
            if (m)
                memcpy(rids, x.rows, m * 8);
            for (size_t i = 0; i < m; i++) {
                bool z = mesh_discrete_bit_at(x.b, i);
                for (size_t k = 0; k < x.n; k++)
                    if (mesh_discrete_bit_at(x.a + i * x.w, k)) {
                        z ^= mesh_discrete_bit_at(y.b, k);
                        for (size_t j = 0; j < w; j++)
                            a[i * w + j] ^= y.a[k * y.w + j];
                    }
                if (z)
                    mesh_discrete_set_bit(bias, i);
            }
        } else {
            if (n)
                memcpy(oids, x.ids, n * 8);
            for (size_t i = 0; i < m; i++) {
                rids[i] = i;
                LinearView z = i < x.m ? x : y;
                size_t row = i < x.m ? i : i - x.m;
                if (w)
                    memcpy(a + i * w, z.a + row * z.w, w * 8);
                if (mesh_discrete_bit_at(z.b, row))
                    mesh_discrete_set_bit(bias, i);
            }
        }
        *out = v;
        s = MESH_OK;
        goto done;
    }
    size_t scratch, stride;
    uint64_t *a = NULL;
    s = mesh_discrete_copy_packed_rows(ctx, x, false, NULL, &a, &stride, &scratch);
    if (s != MESH_OK)
        goto done;
    if (project) {
        const MeshAttr *q = mesh_native_attr(req, "retain", MESH_ATTR_U64_LIST);
        /* Order retained coordinates as requested, then eliminate the discarded columns. Rows free of
         * discarded pivots describe the projected constraints. */
        size_t keep = q->as.u64_list.length, order_bytes = x.n * sizeof(size_t);
        size_t *order = NULL;
        if (order_bytes) {
            order = mesh_api_alloc_storage(ctx, order_bytes, &s);
            if (s != MESH_OK)
                goto cleanup;
        }
        for (size_t i = 0; i < keep; i++) {
            size_t j = 0;
            while (j < x.n && x.ids[j] != q->as.u64_list.data[i])
                j++;
            if (j == x.n) {
                s = MESH_INVALID;
                goto project_done;
            }
            for (size_t k = 0; k < i; k++)
                if (order[k] == j) {
                    s = MESH_INVALID;
                    goto project_done;
                }
            order[i] = j;
        }
        size_t k = keep;
        for (size_t j = 0; j < x.n; j++) {
            bool found = false;
            for (size_t i = 0; i < keep; i++)
                found |= order[i] == j;
            if (!found)
                order[k++] = j;
        }
        const size_t rank =
            mesh_discrete_eliminate_packed(a, x.m, stride, order ? order + keep : NULL, x.n - keep, false);
        MeshValue *v = NULL;
        s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
        if (s != MESH_OK)
            goto project_done;
        uint64_t *ids = v->data.native.payload, *rows = ids + keep, *mat = rows + x.m,
                 *bias = mat + x.m * meta.layout[MESH_AFFINE_WORDS];
        for (size_t i = 0; i < keep; i++)
            ids[i] = q->as.u64_list.data[i];
        for (size_t i = 0; i < x.m; i++)
            rows[i] = i;
        for (size_t i = rank; i < x.m; i++) {
            size_t o = i - rank;
            for (size_t j = 0; j < keep; j++)
                if (mesh_discrete_bit_at(a + i * stride, order[j]))
                    mesh_discrete_set_bit(mat + o * meta.layout[MESH_AFFINE_WORDS], j);
            if (a[i * stride + x.w])
                mesh_discrete_set_bit(bias, o);
        }
        *out = v;
        s = MESH_OK;
    project_done:
        if (order_bytes)
            mesh_api_free(ctx, order, order_bytes);
        goto cleanup;
    }
    const size_t rank = mesh_discrete_eliminate_packed(a, x.m, stride, NULL, x.n, true);
    /* A nonzero right hand side on an all-zero row makes this system inconsistent. */
    for (size_t i = rank; i < x.m; ++i)
        if (a[i * stride + x.w]) {
            s = MESH_RANGE;
            goto cleanup;
        }
    size_t bytes = x.n * 8;
    uint64_t *v = NULL;
    if (bytes) {
        v = mesh_api_alloc_storage(ctx, bytes, &s);
        if (s != MESH_OK)
            goto cleanup;
    }
    if (bytes)
        memset(v, 0, bytes);
    for (size_t i = 0; i < rank; i++)
        for (size_t j = 0; j < x.n; j++)
            if (mesh_discrete_bit_at(a + i * stride, j)) {
                v[j] = a[i * stride + x.w];
                break;
            }
    s = mesh_native_u64_vector(ctx, v, x.n, out);
    if (bytes)
        mesh_api_free(ctx, v, bytes);
cleanup:
    if (scratch)
        mesh_api_free(ctx, a, scratch);
done:
    mesh_api_end_kernel(ctx);
    return s;
}
