/* S13 — independent finite sets. */
/* Represent a Cartesian product by sorted lists of allowed values per axis. Values must be unique
 * and in range. An empty local list makes the product empty. Intersection needs matching axes
 * and arities. */
/* Intersection merges sorted lists. Counting multiplies their lengths exactly. Coordinatewise
 * mapping may take quadratic work in local list length. */

#include "specialists/discrete/discrete_module.h"

static bool product_bytes(size_t n, size_t cap, size_t *out)
{
    size_t x, y;
    if (!mesh_api_mul_size(n, 16, &x) || !mesh_api_add_size(n, 1, &y) ||
        !mesh_api_mul_size(y, sizeof(uint64_t), &y) || !mesh_api_add_size(x, y, &x) ||
        !mesh_api_mul_size(cap, 8, &y) || !mesh_api_add_size(x, y, out))
        return false;
    return true;
}

static ProductView product_view(const MeshValue *v)
{
    ProductView p = {0};
    p.n = v->meta.layout[MESH_SET_AXES];
    p.cap = v->meta.layout[MESH_SET_CAPACITY];
    p.ids = v->data.native.payload;
    p.arities = p.ids + p.n;
    p.offsets = p.arities + p.n;
    p.values = (uint64_t *)(p.offsets + p.n + 1);
    return p;
}

MeshApiStatus mesh_discrete_import_product(MeshContext *ctx, const void *arg, size_t size, MeshValue **out)
{
    if (size != sizeof(MeshProductSetInput))
        return MESH_INVALID;
    const MeshProductSetInput *x = arg;
    if (!x->offsets || (x->n && (!x->axis_ids || !x->arities)))
        return MESH_INVALID;
    const size_t n = x->n;
    size_t work, bytes, live;
    if (!product_bytes(n, 0, &bytes) || !mesh_api_mul_size(n, n, &work) ||
        !mesh_api_add_size(bytes, sizeof(MeshValue), &live))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    const size_t cap = x->offsets[n];
    if (cap && !x->values)
        return MESH_INVALID;
    if (!product_bytes(n, cap, &bytes) || !mesh_api_add_size(work, bytes, &work) ||
        !mesh_api_add_size(work, 512, &work))
        return MESH_RANGE;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_PRODUCT_SET, bytes, n, n);
    meta.info.coefficient_bits_upper = 1;
    meta.layout[MESH_SET_AXES] = n;
    meta.layout[MESH_SET_CAPACITY] = cap;
    s = mesh_api_check_metadata(ctx, &meta);
    if (s != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, work)) != MESH_OK)
        return s;
    if (x->offsets[0] || !mesh_discrete_unique_ids(x->axis_ids, n)) {
        s = MESH_INVALID;
        goto done;
    }
    size_t arity_sum = 0, count_bits = 1;
    bool arities_fit = true;
    for (size_t i = 0; i < n; i++) {
        if (arities_fit &&
            (x->arities[i] > SIZE_MAX || !mesh_api_add_size(arity_sum, (size_t)x->arities[i], &arity_sum)))
            arities_fit = false;
        if (!x->arities[i] || x->offsets[i] > x->offsets[i + 1] || x->offsets[i + 1] > cap) {
            s = MESH_INVALID;
            goto done;
        }
        /* Bound every partial product. Singleton and empty factors need
         * no additional bits, even for large ambient arities. */
        if (!mesh_api_add_size(count_bits, mesh_api_ceil_log2(x->offsets[i + 1] - x->offsets[i]),
                               &count_bits)) {
            s = MESH_RANGE;
            goto done;
        }
        for (size_t j = x->offsets[i]; j < x->offsets[i + 1]; j++)
            if (x->values[j] >= x->arities[i] || (j > x->offsets[i] && x->values[j - 1] >= x->values[j])) {
                s = MESH_INVALID;
                goto done;
            }
    }
    meta.layout[MESH_SET_ARITY_SUM] = arities_fit ? arity_sum : 0;
    meta.layout[MESH_SET_ARITY_OVERFLOW] = !arities_fit;
    meta.exponent_upper = count_bits;
    MeshValue *v = NULL;
    if ((s = mesh_native_new(ctx, &meta, bytes, &v)) != MESH_OK)
        goto done;
    ProductView p = product_view(v);
    if (n) {
        memcpy(p.ids, x->axis_ids, n * 8);
        memcpy(p.arities, x->arities, n * 8);
    }
    for (size_t i = 0; i <= n; i++)
        p.offsets[i] = x->offsets[i];
    if (cap)
        memcpy(p.values, x->values, cap * 8);
    *out = v;
done:
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_discrete_probe_product(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                          const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    size_t n = in[0]->layout[MESH_SET_AXES], cap = in[0]->layout[MESH_SET_CAPACITY], bytes = 0, work = 0,
           scratch = 0, bits = 1;
    bool contains = !strcmp(r->operation_id, "set.contains"),
         map = !strcmp(r->operation_id, "set.map_coordinatewise");
    if (contains || map) {
        const MeshAttr *a = mesh_native_attr(req, contains ? "point" : "images", MESH_ATTR_U64_LIST);
        size_t len = contains ? n : cap;
        if (req->attr_count != 1 || !a || a->as.u64_list.length != len || (len && !a->as.u64_list.data))
            return MESH_INVALID;
    } else if (req->attr_count)
        return MESH_INVALID;
    if (r->input_count == 2 && in[1]->layout[MESH_SET_AXES] != n)
        return MESH_INVALID;
    if (r->output == MESH_KIND_PRODUCT_SET) {
        if (!product_bytes(n, cap, &bytes))
            return MESH_RANGE;
        *out = mesh_api_metadata(r->output, bytes, n, n);
        out->info.coefficient_bits_upper = 1;
        out->layout[MESH_SET_AXES] = n;
        out->layout[MESH_SET_CAPACITY] = cap;
        out->layout[MESH_SET_ARITY_SUM] = in[0]->layout[MESH_SET_ARITY_SUM];
        out->layout[MESH_SET_ARITY_OVERFLOW] = in[0]->layout[MESH_SET_ARITY_OVERFLOW];
        out->exponent_upper = in[0]->exponent_upper;
    } else if (r->output == MESH_KIND_CP) {
        if (in[0]->layout[MESH_SET_ARITY_OVERFLOW])
            return MESH_RANGE;
        size_t sum = in[0]->layout[MESH_SET_ARITY_SUM];
        if (!n)
            sum = 1;
        MeshApiStatus s = mesh_separated_cp_metadata(MESH_DOMAIN_BOOL, n, 1, sum, 1, out, &bytes);
        if (s != MESH_OK)
            return s;
    } else {
        bits = contains ? 1 : (size_t)in[0]->exponent_upper;
        size_t words = bits / 32 + (bits % 32 != 0);
        if (!mesh_api_mul_size(words, 8, &bytes) || !mesh_api_add_size(bytes, sizeof(MeshNum), &bytes))
            return MESH_RANGE;
        *out = mesh_api_metadata(r->output, bytes, 0, 0);
        out->info.coefficient_bits_upper = bits;
    }
    if (r->output == MESH_KIND_CP)
        bits = 1;
    /* An intersection can exhaust either sorted stream. Output storage
     * stays bounded by the left capacity even when the right is larger. */
    const size_t scan = r->input_count == 2 ? in[1]->layout[MESH_SET_CAPACITY] : cap;
    if (!mesh_num_bound(MESH_DOMAIN_NAT, bits, &work, &scratch) || !mesh_api_mul_size(work, n + 1, &work) ||
        !mesh_api_add_size(work, bytes, &work) || !mesh_api_add_size(work, cap, &work) ||
        !mesh_api_mul_size(scan, map ? cap : 1, &bits) || !mesh_api_add_size(work, bits, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_api_mul_size(bytes, 2, &bytes) ||
        !mesh_api_add_size(scratch, bytes, &scratch) || !mesh_api_add_size(scratch, 4096, &scratch))
        return MESH_RANGE;
    bound->work = work;
    bound->live_bytes = scratch;
    return MESH_OK;
}

/* The caller has checked the product structure and bounded its bit width.
 * S63 supplies one implicit axis per cycle, with identical local sets. */
MeshApiStatus mesh_discrete_product_count(MeshContext *ctx, size_t n, const uint64_t *offsets,
                                           uint64_t repeated, MeshNum *out)
{
    MeshNum num = {0};
    MeshApiStatus s = mesh_num_u64(ctx, MESH_DOMAIN_NAT, 1, &num);
    for (size_t i = 0; s == MESH_OK && i < n; i++) {
        MeshNum factor = {0}, next = {0};
        uint64_t width = offsets ? offsets[i + 1] - offsets[i] : repeated;
        s = mesh_num_u64(ctx, MESH_DOMAIN_NAT, width, &factor);
        if (s == MESH_OK)
            s = mesh_num_mul(ctx, MESH_DOMAIN_NAT, &num, &factor, &next);
        mesh_num_clear(ctx, &factor);
        mesh_num_clear(ctx, &num);
        num = next;
    }
    if (s == MESH_OK)
        *out = num;
    else
        mesh_num_clear(ctx, &num);
    return s;
}

MeshApiStatus mesh_discrete_run_product(MeshContext *ctx, const MeshBuiltinRoute *r,
                                        const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *mi[2] = {&in[0]->meta, NULL};
    if (r->input_count == 2)
        mi[1] = &in[1]->meta;
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_discrete_probe_product(r, mi, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    if ((s = mesh_api_admit(ctx, bound.work, bound.live_bytes)) != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, bound.work)) != MESH_OK)
        return s;
    ProductView p = product_view(in[0]), q = {0};
    if (r->input_count == 2) {
        q = product_view(in[1]);
        if (p.n && (memcmp(p.ids, q.ids, p.n * 8) || memcmp(p.arities, q.arities, p.n * 8))) {
            s = MESH_INVALID;
            goto done;
        }
    }
    if (r->output == MESH_KIND_CP) {
        size_t sum = p.n ? in[0]->meta.layout[MESH_SET_ARITY_SUM] : 1, bytes;
        if (!mesh_api_mul_size(sum, sizeof(MeshNum), &bytes)) {
            s = MESH_RANGE;
            goto done;
        }
        MeshNum *f = NULL;
        if (bytes) {
            f = mesh_api_alloc_storage(ctx, bytes, &s);
            if (s != MESH_OK)
                goto done;
        }
        memset(f, 0, bytes);
        if (!p.n)
            s = mesh_num_u64(ctx, MESH_DOMAIN_BOOL, 1, &f[0]);
        else {
            size_t base = 0;
            for (size_t i = 0; s == MESH_OK && i < p.n; i++) {
                for (size_t j = p.offsets[i]; j < p.offsets[i + 1]; j++)
                    s = mesh_num_u64(ctx, MESH_DOMAIN_BOOL, 1, &f[base + p.values[j]]);
                base += (size_t)p.arities[i];
            }
        }
        if (s == MESH_OK)
            s = mesh_separated_cp_new(ctx, &meta, p.ids, p.arities, f, out);
        for (size_t i = 0; i < sum; i++)
            mesh_num_clear(ctx, &f[i]);
        if (bytes)
            mesh_api_free(ctx, f, bytes);
        goto done;
    }
    bool contains = !strcmp(r->operation_id, "set.contains"),
         map = !strcmp(r->operation_id, "set.map_coordinatewise"),
         count = !strcmp(r->operation_id, "set.count");
    const MeshAttr *attr = contains ? mesh_native_attr(req, "point", MESH_ATTR_U64_LIST)
                           : map    ? mesh_native_attr(req, "images", MESH_ATTR_U64_LIST)
                                    : NULL;
    if (contains) {
        bool yes = true;
        for (size_t i = 0; i < p.n; i++) {
            uint64_t v = attr->as.u64_list.data[i];
            if (v >= p.arities[i]) {
                s = MESH_INVALID;
                goto done;
            }
            bool found = false;
            for (size_t j = p.offsets[i]; j < p.offsets[i + 1]; j++)
                found |= p.values[j] == v;
            yes &= found;
        }
        MeshNum num = {0};
        s = mesh_num_u64(ctx, MESH_DOMAIN_BOOL, yes, &num);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, MESH_DOMAIN_BOOL, &num, out);
        mesh_num_clear(ctx, &num);
        goto done;
    }
    if (count) {
        MeshNum num = {0};
        s = mesh_discrete_product_count(ctx, p.n, p.offsets, 0, &num);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, MESH_DOMAIN_NAT, &num, out);
        mesh_num_clear(ctx, &num);
        goto done;
    }
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s != MESH_OK)
        goto done;
    ProductView z = product_view(v);
    if (p.n) {
        memcpy(z.ids, p.ids, p.n * 8);
        memcpy(z.arities, p.arities, p.n * 8);
    }
    size_t used = 0, count_bits = 1;
    /* Build one coordinate set at a time. Each offset records the actual end after duplicate
     * elimination, which may be smaller than the reserved capacity. */
    z.offsets[0] = 0;
    for (size_t i = 0; i < p.n; i++) {
        if (map) {
            for (size_t j = p.offsets[i]; j < p.offsets[i + 1]; j++) {
                uint64_t value = attr->as.u64_list.data[j];
                if (value >= p.arities[i]) {
                    s = MESH_INVALID;
                    mesh_value_release(v);
                    goto done;
                }
                size_t k = z.offsets[i];
                while (k < used && z.values[k] < value)
                    k++;
                if (k < used && z.values[k] == value)
                    continue;
                memmove(z.values + k + 1, z.values + k, (used - k) * 8);
                z.values[k] = value;
                used++;
            }
        } else {
            size_t j = p.offsets[i], k = q.offsets[i];
            while (j < p.offsets[i + 1] && k < q.offsets[i + 1]) {
                if (p.values[j] < q.values[k])
                    j++;
                else if (q.values[k] < p.values[j])
                    k++;
                else {
                    z.values[used++] = p.values[j];
                    j++;
                    k++;
                }
            }
        }
        z.offsets[i + 1] = used;
        if (!mesh_api_add_size(count_bits, mesh_api_ceil_log2(used - z.offsets[i]), &count_bits)) {
            s = MESH_RANGE;
            mesh_value_release(v);
            goto done;
        }
    }
    v->meta.exponent_upper = count_bits;
    *out = v;
    s = MESH_OK;
done:
    mesh_api_end_kernel(ctx);
    return s;
}
