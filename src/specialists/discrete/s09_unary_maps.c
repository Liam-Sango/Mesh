/* S09 — coordinate boolean functions. */
/* Each output coordinate uses its own Boolean truth table (f_i(0), f_i(1)). Match ordered axis
 * IDs and supply one bit per axis for point or target queries. */
/* One byte per table plus axis labels. Local composition and count queries use O(n) work.
 * Conversion to packed affine rows needs n ceil(n/64) matrix words. */

#include "specialists/discrete/discrete_module.h"

MeshApiStatus mesh_discrete_probe_unary(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                        const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    bool query = !strcmp(r->operation_id, "map.evaluate") || !strcmp(r->operation_id, "map.preimage_count");
    if (query) {
        const char *key = !strcmp(r->operation_id, "map.evaluate") ? "input" : "target";
        const MeshAttr *a = mesh_native_attr(req, key, MESH_ATTR_U64_LIST);
        if (req->attr_count != 1 || !a || a->as.u64_list.length != in[0]->layout[MESH_AFFINE_INPUTS] ||
            (a->as.u64_list.length && !a->as.u64_list.data))
            return MESH_INVALID;
    } else if (req->attr_count)
        return MESH_INVALID;
    size_t n = in[0]->layout[MESH_AFFINE_INPUTS], bytes = 0, stride = 0, work;
    if (r->input_count == 2 && in[1]->layout[MESH_AFFINE_INPUTS] != n)
        return MESH_INVALID;
    if (r->output == MESH_KIND_U64_VECTOR) {
        if (!mesh_api_mul_size(n, 8, &bytes))
            return MESH_RANGE;
    }
    if (r->output == MESH_KIND_UNARY) {
        if (!mesh_api_mul_size(n, 9, &bytes) || !mesh_api_add_size(bytes, 8, &bytes))
            return MESH_RANGE;
    }
    if (r->output == MESH_KIND_AFFINE_GF2 && !mesh_discrete_affine_bytes(n, n, &bytes, &stride))
        return MESH_RANGE;
    if (r->output == MESH_KIND_COUNT_SPARSE) {
        MeshApiStatus z = mesh_native_count_metadata(1, 1, n, out);
        if (z != MESH_OK)
            return z;
    } else if (r->output == MESH_KIND_U64_VECTOR) {
        *out = mesh_api_metadata(r->output, bytes, 0, 0);
        out->layout[MESH_VECTOR_LENGTH] = n;
    } else {
        *out = mesh_api_metadata(r->output, bytes, n, 0);
        out->layout[MESH_AFFINE_OUTPUTS] = n;
        out->layout[MESH_AFFINE_INPUTS] = n;
        out->layout[MESH_AFFINE_WORDS] = stride;
    }
    if (!mesh_api_add_size(bytes, n, &work) || !mesh_api_add_size(work, 512, &work))
        return MESH_RANGE;
    b->work = work;
    if (!mesh_api_mul_size(bytes, 2, &b->live_bytes) ||
        !mesh_api_add_size(b->live_bytes, 2048, &b->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_discrete_run_unary(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                      const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *mi[2] = {&in[0]->meta, NULL};
    if (r->input_count == 2)
        mi[1] = &in[1]->meta;
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_discrete_probe_unary(r, mi, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    if ((s = mesh_api_admit(ctx, bound.work, bound.live_bytes)) != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, bound.work)) != MESH_OK)
        return s;
    size_t n = in[0]->meta.layout[MESH_AFFINE_INPUTS];
    const uint64_t *ids = in[0]->data.native.payload;
    const uint8_t *tab = (const uint8_t *)(ids + n);
    if (r->input_count == 2) {
        const uint64_t *other = in[1]->data.native.payload;
        if (n && memcmp(ids, other, n * 8)) {
            s = MESH_INVALID;
            goto done;
        }
    }
    if (!strcmp(r->operation_id, "map.evaluate") || !strcmp(r->operation_id, "map.preimage_count")) {
        bool eval = !strcmp(r->operation_id, "map.evaluate");
        const MeshAttr *a = mesh_native_attr(req, eval ? "input" : "target", MESH_ATTR_U64_LIST);
        for (size_t i = 0; i < n; i++)
            if (a->as.u64_list.data[i] > 1) {
                s = MESH_INVALID;
                goto done;
            }
        if (eval) {
            size_t bytes;
            if (!mesh_api_mul_size(n, sizeof(uint64_t), &bytes)) {
                s = MESH_RANGE;
                goto done;
            }
            uint64_t *tmp = NULL;
            if (bytes) {
                tmp = mesh_api_alloc_storage(ctx, bytes, &s);
                if (s != MESH_OK)
                    goto done;
            }
            for (size_t i = 0; i < n; i++)
                tmp[i] = (tab[i] >> a->as.u64_list.data[i]) & 1;
            s = mesh_native_u64_vector(ctx, tmp, n, out);
            if (bytes)
                mesh_api_free(ctx, tmp, bytes);
            goto done;
        }
        /* A constant coordinate contributes two preimages if its target matches and none otherwise.
         * Every other unary Boolean map is a permutation. */
        uint64_t constants = 0, valid = 1;
        for (size_t i = 0; i < n; i++)
            if ((tab[i] & 1) == ((tab[i] >> 1) & 1)) {
                constants++;
                if ((tab[i] & 1) != a->as.u64_list.data[i])
                    valid = 0;
            }
        s = mesh_native_count_pow2(ctx, constants, valid, out);
        goto done;
    }
    if (r->output == MESH_KIND_COUNT_SPARSE) {
        uint64_t rank = 0;
        for (size_t i = 0; i < n; i++)
            rank += ((tab[i] & 1) != ((tab[i] >> 1) & 1));
        s = mesh_native_count_pow2(ctx, rank, 1, out);
        goto done;
    }
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s != MESH_OK)
        goto done;
    uint64_t *p = v->data.native.payload;
    if (r->output == MESH_KIND_UNARY) {
        if (n)
            memcpy(p, ids, n * 8);
        uint8_t *dst = (uint8_t *)(p + n);
        const uint64_t *p2 = in[1]->data.native.payload;
        const uint8_t *t2 = (const uint8_t *)(p2 + n);
        for (size_t i = 0; i < n; i++)
            dst[i] = (uint8_t)(((tab[i] >> (t2[i] & 1)) & 1) | (((tab[i] >> ((t2[i] >> 1) & 1)) & 1) << 1));
    } else {
        if (n)
            memcpy(p, ids, n * 8);
        p += n;
        if (n)
            memcpy(p, ids, n * 8);
        p += n;
        size_t stride = meta.layout[MESH_AFFINE_WORDS];
        uint64_t *bias = p + n * stride;
        for (size_t i = 0; i < n; i++) {
            if (tab[i] & 1)
                bias[i / 64] |= UINT64_C(1) << (i % 64);
            if ((tab[i] & 1) != ((tab[i] >> 1) & 1))
                p[i * stride + i / 64] |= UINT64_C(1) << (i % 64);
        }
    }
    *out = v;
    s = MESH_OK;
done:
    mesh_api_end_kernel(ctx);
    return s;
}
