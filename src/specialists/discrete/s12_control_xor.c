/* S12 — shared control xor maps. */
/* Compute x XOR H(Lx) with k control rows and 2^k masks of n bits each. L must have full row
 * rank. Direct composition needs matching controls and ordered axes. The mask table must fit
 * the limits. */
/* Composition visits 2^k contexts and computes a control image per mask. Constraint counting
 * solves one system per context. */

#include "specialists/discrete/discrete_module.h"

static MeshApiStatus probe_control_constraints(const MeshMetadata *const *in, const MeshRequest *req,
                                               MeshMetadata *out, MeshApiBound *bound);
static MeshApiStatus run_control_constraints(MeshContext *ctx, const MeshValue *const *in,
                                             const MeshRequest *req, MeshValue **out);
static MeshApiStatus probe_control_fused(const MeshMetadata *const *in, const MeshRequest *req,
                                         MeshMetadata *out, MeshApiBound *bound);
static MeshApiStatus run_control_fused(MeshContext *ctx, const MeshValue *const *in, const MeshRequest *req,
                                       MeshValue **out);

static ControlView control_view(const MeshValue *v)
{
    ControlView c = {0};
    c.n = v->meta.layout[MESH_CONTROL_AXES];
    c.k = v->meta.layout[MESH_CONTROL_BITS];
    c.w = v->meta.layout[MESH_CONTROL_WORDS];
    c.contexts = v->meta.layout[MESH_CONTROL_CONTEXTS];
    c.ids = v->data.native.payload;
    c.control = c.ids + c.n;
    c.masks = c.control + c.k * c.w;
    return c;
}

static bool control_size(size_t n, size_t k, size_t *w, size_t *contexts, size_t *bytes)
{
    size_t count, t;
    if (k >= sizeof(size_t) * 8 || k > n || !mesh_discrete_words_for(n, w))
        return false;
    *contexts = (size_t)1 << k;
    if (!mesh_api_add_size(k, *contexts, &count) || !mesh_api_mul_size(count, *w, &count) ||
        !mesh_api_add_size(count, n, &count) || !mesh_api_add_size(count, 1, &count) ||
        !mesh_api_mul_size(count, 8, &t))
        return false;
    *bytes = t;
    return true;
}

static bool control_bound(size_t n, size_t k, size_t contexts, size_t bytes, size_t *work, size_t *live)
{
    size_t t, u;
    if (!mesh_api_add_size(n, k, &t) || !mesh_api_add_size(t, 2, &t) || !mesh_api_mul_size(t, t, &u) ||
        !mesh_api_mul_size(u, t, &u) || !mesh_api_mul_size(contexts, t, &t) ||
        !mesh_api_mul_size(t, k + 1, &t) || !mesh_api_mul_size(t, 8, &t) || !mesh_api_add_size(u, t, work) ||
        !mesh_api_add_size(*work, bytes, work) || !mesh_api_add_size(*work, 4096, work) ||
        !mesh_api_mul_size(k, n + 1, &t) || !mesh_api_mul_size(bytes, 2, &u) ||
        !mesh_api_add_size(t, u, live) || !mesh_api_add_size(*live, 4096, live))
        return false;
    return true;
}

MeshApiStatus mesh_discrete_import_control(MeshContext *ctx, const void *arg, size_t size, MeshValue **out)
{
    if (size != sizeof(MeshControlXorInput))
        return MESH_INVALID;
    const MeshControlXorInput *x = arg;
    size_t w, contexts, bytes, work, live;
    if (!control_size(x->n, x->k, &w, &contexts, &bytes))
        return MESH_RANGE;
    if ((x->n && !x->axis_ids) || (x->k && w && !x->control) || (w && !x->masks))
        return MESH_INVALID;
    if (x->k > ctx->config.budget.max_context_bits)
        return MESH_BUDGET;
    if (!control_bound(x->n, x->k, contexts, bytes, &work, &live))
        return MESH_RANGE;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_CONTROL_XOR, bytes, x->n, x->n);
    meta.layout[MESH_CONTROL_AXES] = x->n;
    meta.layout[MESH_CONTROL_BITS] = x->k;
    meta.layout[MESH_CONTROL_WORDS] = w;
    meta.layout[MESH_CONTROL_CONTEXTS] = contexts;
    meta.info.context_bits_upper = x->k;
    MeshApiStatus s = mesh_api_check_metadata(ctx, &meta);
    if (s != MESH_OK)
        return s;
    if ((s = mesh_api_admit(ctx, work, live)) != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, work)) != MESH_OK)
        return s;
    if (!mesh_discrete_unique_ids(x->axis_ids, x->n)) {
        s = MESH_INVALID;
        goto done;
    }
    if (x->n % 64) {
        for (size_t i = 0; i < x->k; i++)
            if (x->control[i * w + w - 1] >> (x->n % 64)) {
                s = MESH_INVALID;
                goto done;
            }
        for (size_t i = 0; i < contexts; i++)
            if (x->masks[i * w + w - 1] >> (x->n % 64)) {
                s = MESH_INVALID;
                goto done;
            }
    }
    size_t scratch = x->k * (x->n + 1);
    uint8_t *a = NULL;
    if (scratch) {
        a = mesh_api_alloc_storage(ctx, scratch, &s);
        if (s != MESH_OK)
            goto done;
    }
    for (size_t i = 0; i < x->k; i++) {
        for (size_t j = 0; j < x->n; j++)
            a[i * (x->n + 1) + j] = (uint8_t)mesh_discrete_bit_at(x->control + i * w, j);
        a[i * (x->n + 1) + x->n] = 0;
    }
    size_t rank = mesh_discrete_eliminate(a, x->k, x->n, NULL, x->n);
    if (scratch)
        mesh_api_free(ctx, a, scratch);
    if (rank != x->k) {
        s = MESH_INVALID;
        goto done;
    }
    MeshValue *v = NULL;
    if ((s = mesh_native_new(ctx, &meta, bytes, &v)) != MESH_OK)
        goto done;
    ControlView c = control_view(v);
    if (x->n)
        memcpy(c.ids, x->axis_ids, x->n * 8);
    if (x->k && w)
        memcpy(c.control, x->control, x->k * w * 8);
    if (w)
        memcpy(c.masks, x->masks, contexts * w * 8);
    *out = v;
done:
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_discrete_probe_control(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                          const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (r->input_count == 3)
        return r->output == MESH_KIND_TUPLE ? probe_control_fused(in, req, out, bound)
                                            : probe_control_constraints(in, req, out, bound);
    size_t n = in[0]->layout[MESH_CONTROL_AXES], k = in[0]->layout[MESH_CONTROL_BITS],
           w = in[0]->layout[MESH_CONTROL_WORDS], contexts = in[0]->layout[MESH_CONTROL_CONTEXTS],
           bytes = in[0]->info.stored_bytes;
    bool eval = !strcmp(r->operation_id, "map.evaluate");
    if (eval) {
        const MeshAttr *a = mesh_native_attr(req, "input", MESH_ATTR_U64_LIST);
        if (req->attr_count != 1 || !a || a->as.u64_list.length != n || (n && !a->as.u64_list.data))
            return MESH_INVALID;
        size_t vb;
        if (!mesh_api_mul_size(n, 8, &vb))
            return MESH_RANGE;
        *out = mesh_api_metadata(MESH_KIND_U64_VECTOR, vb, 0, 0);
        out->layout[MESH_VECTOR_LENGTH] = n;
    } else {
        if (req->attr_count || in[1]->layout[MESH_CONTROL_AXES] != n ||
            in[1]->layout[MESH_CONTROL_BITS] != k || in[1]->layout[MESH_CONTROL_WORDS] != w)
            return MESH_INVALID;
        if (r->output == MESH_KIND_TUPLE)
            *out = mesh_api_metadata(MESH_KIND_TUPLE, 0, 0, 0);
        else
            *out = *in[0];
    }
    if (!control_bound(n, k, contexts, bytes, &bound->work, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_discrete_run_control(MeshContext *ctx, const MeshBuiltinRoute *r,
                                        const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    if (r->input_count == 3)
        return r->output == MESH_KIND_TUPLE ? run_control_fused(ctx, in, req, out)
                                            : run_control_constraints(ctx, in, req, out);
    const MeshMetadata *mi[2] = {&in[0]->meta, NULL};
    if (r->input_count == 2)
        mi[1] = &in[1]->meta;
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_discrete_probe_control(r, mi, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    if ((s = mesh_api_admit(ctx, b.work, b.live_bytes)) != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, b.work)) != MESH_OK)
        return s;
    ControlView outer = control_view(in[0]);
    if (r->input_count == 1) {
        const MeshAttr *a = mesh_native_attr(req, "input", MESH_ATTR_U64_LIST);
        size_t context = 0;
        for (size_t j = 0; j < outer.n; j++)
            if (a->as.u64_list.data[j] > 1) {
                s = MESH_INVALID;
                goto done;
            }
        for (size_t i = 0; i < outer.k; i++) {
            bool bit = false;
            for (size_t j = 0; j < outer.n; j++)
                bit ^= mesh_discrete_bit_at(outer.control + i * outer.w, j) && a->as.u64_list.data[j];
            if (bit)
                context |= (size_t)1 << i;
        }
        size_t bytes = outer.n * 8;
        uint64_t *v = NULL;
        if (bytes) {
            v = mesh_api_alloc_storage(ctx, bytes, &s);
            if (s != MESH_OK)
                goto done;
        }
        for (size_t j = 0; j < outer.n; j++)
            v[j] = a->as.u64_list.data[j] ^ mesh_discrete_bit_at(outer.masks + context * outer.w, j);
        s = mesh_native_u64_vector(ctx, v, outer.n, out);
        if (bytes)
            mesh_api_free(ctx, v, bytes);
        goto done;
    }
    ControlView inner = control_view(in[1]);
    if ((outer.n && memcmp(outer.ids, inner.ids, outer.n * 8)) ||
        (outer.k && outer.w && memcmp(outer.control, inner.control, outer.k * outer.w * 8))) {
        s = MESH_INVALID;
        goto done;
    }
    if (r->output == MESH_KIND_TUPLE) {
        size_t equal = 0, first = outer.contexts;
        for (size_t row = 0; row < outer.contexts; row++) {
            bool same =
                !outer.w || !memcmp(outer.masks + row * outer.w, inner.masks + row * outer.w, outer.w * 8);
            if (same)
                equal++;
            else if (first == outer.contexts)
                first = row;
        }
        MeshValue *items[3] = {NULL, NULL, NULL};
        size_t count = 2;
        s = mesh_native_count_pow2(ctx, outer.n - outer.k, equal, &items[0]);
        if (s == MESH_OK)
            s = mesh_native_count_pow2(ctx, outer.n - outer.k, outer.contexts - equal, &items[1]);
        if (s == MESH_OK && first != outer.contexts) {
            size_t size = outer.k * (outer.n + 1), vbytes = outer.n * 8;
            uint8_t *a = NULL;
            uint64_t *witness = NULL;
            if (size)
                a = mesh_api_alloc_storage(ctx, size, &s);
            if (s == MESH_OK && vbytes)
                witness = mesh_api_alloc_storage(ctx, vbytes, &s);
            if (s == MESH_OK) {
                for (size_t i = 0; i < outer.k; i++) {
                    for (size_t j = 0; j < outer.n; j++)
                        a[i * (outer.n + 1) + j] =
                            (uint8_t)mesh_discrete_bit_at(outer.control + i * outer.w, j);
                    a[i * (outer.n + 1) + outer.n] = (uint8_t)((first >> i) & 1);
                }
                size_t rank = mesh_discrete_eliminate(a, outer.k, outer.n, NULL, outer.n);
                if (vbytes)
                    memset(witness, 0, vbytes);
                for (size_t i = 0; i < rank; i++)
                    for (size_t j = 0; j < outer.n; j++)
                        if (a[i * (outer.n + 1) + j]) {
                            witness[j] = a[i * (outer.n + 1) + outer.n];
                            break;
                        }
                s = mesh_native_u64_vector(ctx, witness, outer.n, &items[2]);
                if (s == MESH_OK)
                    count = 3;
            }
            if (vbytes && witness)
                mesh_api_free(ctx, witness, vbytes);
            if (size && a)
                mesh_api_free(ctx, a, size);
        }
        if (s == MESH_OK)
            s = mesh_native_tuple(ctx, items, count, out);
        for (size_t i = 0; i < 3; i++)
            if (items[i])
                mesh_value_release(items[i]);
        goto done;
    }
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s != MESH_OK)
        goto done;
    ControlView z = control_view(v);
    if (z.n)
        memcpy(z.ids, outer.ids, z.n * 8);
    if (z.k && z.w)
        memcpy(z.control, outer.control, z.k * z.w * 8);
    for (size_t row = 0; row < z.contexts; row++) {
        size_t destination = row;
        for (size_t i = 0; i < z.k; i++) {
            bool parity = false;
            for (size_t j = 0; j < z.n; j++)
                parity ^= mesh_discrete_bit_at(z.control + i * z.w, j) &&
                          mesh_discrete_bit_at(inner.masks + row * z.w, j);
            if (parity)
                destination ^= (size_t)1 << i;
        }
        for (size_t j = 0; j < z.w; j++)
            z.masks[row * z.w + j] = inner.masks[row * z.w + j] ^ outer.masks[destination * z.w + j];
    }
    *out = v;
    s = MESH_OK;
done:
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_discrete_control_view(const MeshValue *v, size_t *n, size_t *k, size_t *stride,
                                         size_t *contexts, const uint64_t **ids, const uint64_t **control,
                                         const uint64_t **masks)
{
    if (!v || v->meta.kind != MESH_KIND_CONTROL_XOR || !n || !k || !stride || !contexts || !ids || !control ||
        !masks)
        return MESH_INVALID;
    ControlView c = control_view(v);
    *n = c.n;
    *k = c.k;
    *stride = c.w;
    *contexts = c.contexts;
    *ids = c.ids;
    *control = c.control;
    *masks = c.masks;
    return MESH_OK;
}

static MeshApiStatus probe_control_constraints(const MeshMetadata *const *in, const MeshRequest *req,
                                               MeshMetadata *out, MeshApiBound *bound)
{
    size_t n = in[0]->layout[MESH_CONTROL_AXES], k = in[0]->layout[MESH_CONTROL_BITS],
           contexts = in[0]->layout[MESH_CONTROL_CONTEXTS], rows, side, scratch, work, sw, ss, bits, words,
           payload;
    if (req->attr_count || in[1]->layout[MESH_AFFINE_INPUTS] != n || in[2]->layout[MESH_AFFINE_INPUTS] != n)
        return MESH_INVALID;
    if (!mesh_api_add_size(k, in[1]->layout[MESH_AFFINE_OUTPUTS], &rows) ||
        !mesh_api_add_size(rows, in[2]->layout[MESH_AFFINE_OUTPUTS], &rows) ||
        !mesh_api_add_size(n, 1, &bits) || !mesh_api_add_size(n, rows, &side) ||
        !mesh_api_add_size(side, 2, &side) || !mesh_api_mul_size(side, side, &work) ||
        !mesh_api_mul_size(work, side, &work) || !mesh_api_mul_size(work, contexts, &work) ||
        !mesh_num_bound(MESH_DOMAIN_NAT, bits, &sw, &ss) || !mesh_api_mul_size(sw, contexts, &sw) ||
        !mesh_api_mul_size(sw, 4, &sw) || !mesh_api_add_size(work, sw, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_api_mul_size(rows, bits, &scratch) ||
        !mesh_api_add_size(scratch, ss, &scratch) || !mesh_api_add_size(scratch, 4096, &scratch))
        return MESH_RANGE;
    words = bits / 32 + (bits % 32 != 0);
    if (!mesh_api_mul_size(words, 8, &payload) || !mesh_api_add_size(payload, sizeof(MeshNum), &payload))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_NUM_NAT, payload, 0, 0);
    out->info.coefficient_bits_upper = bits;
    bound->work = work;
    bound->live_bytes = scratch;
    return MESH_OK;
}

static MeshApiStatus run_control_constraints(MeshContext *ctx, const MeshValue *const *in,
                                             const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *mi[] = {&in[0]->meta, &in[1]->meta, &in[2]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = probe_control_constraints(mi, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    if ((s = mesh_api_admit(ctx, bound.work, bound.live_bytes)) != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, bound.work)) != MESH_OK)
        return s;
    ControlView c = control_view(in[0]);
    LinearView x = mesh_discrete_linear_view(in[1]), y = mesh_discrete_linear_view(in[2]);
    if (c.n && (memcmp(c.ids, x.ids, c.n * 8) || memcmp(c.ids, y.ids, c.n * 8))) {
        s = MESH_INVALID;
        goto done;
    }
    size_t rows = c.k + x.m + y.m, stride = c.n + 1, bytes = rows * stride;
    uint8_t *a = NULL;
    if (bytes) {
        a = mesh_api_alloc_storage(ctx, bytes, &s);
        if (s != MESH_OK)
            goto done;
    }
    MeshNum total = {0};
    s = mesh_num_u64(ctx, MESH_DOMAIN_NAT, 0, &total);
    for (size_t context = 0; s == MESH_OK && context < c.contexts; context++) {
        for (size_t i = 0; i < rows; i++) {
            if (i < c.k) {
                for (size_t j = 0; j < c.n; j++)
                    a[i * stride + j] = (uint8_t)mesh_discrete_bit_at(c.control + i * c.w, j);
                a[i * stride + c.n] = (uint8_t)((context >> i) & 1);
            } else {
                bool output = i >= c.k + x.m;
                LinearView z = output ? y : x;
                size_t row = output ? i - c.k - x.m : i - c.k;
                bool rhs = mesh_discrete_bit_at(z.b, row);
                for (size_t j = 0; j < c.n; j++) {
                    bool v = mesh_discrete_bit_at(z.a + row * z.w, j);
                    a[i * stride + j] = (uint8_t)v;
                    if (output && v && mesh_discrete_bit_at(c.masks + context * c.w, j))
                        rhs = !rhs;
                }
                a[i * stride + c.n] = (uint8_t)rhs;
            }
        }
        size_t rank = mesh_discrete_eliminate(a, rows, c.n, NULL, c.n);
        if (!mesh_discrete_inconsistent(a, rows, c.n)) {
            MeshNum one = {0}, term = {0}, sum = {0};
            s = mesh_num_u64(ctx, MESH_DOMAIN_NAT, 1, &one);
            if (s == MESH_OK)
                s = mesh_num_shift(ctx, &one, c.n - rank, &term);
            if (s == MESH_OK)
                s = mesh_num_add(ctx, MESH_DOMAIN_NAT, &total, &term, &sum);
            mesh_num_clear(ctx, &one);
            mesh_num_clear(ctx, &term);
            mesh_num_clear(ctx, &total);
            total = sum;
        }
    }
    if (s == MESH_OK)
        s = mesh_native_number(ctx, MESH_DOMAIN_NAT, &total, out);
    mesh_num_clear(ctx, &total);
    if (bytes)
        mesh_api_free(ctx, a, bytes);
done:
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus probe_control_fused(const MeshMetadata *const *in, const MeshRequest *req,
                                         MeshMetadata *out, MeshApiBound *bound)
{
    size_t n = in[0]->layout[MESH_CONTROL_AXES], k = in[0]->layout[MESH_CONTROL_BITS],
           w = in[0]->layout[MESH_CONTROL_WORDS], contexts = in[0]->layout[MESH_CONTROL_CONTEXTS];
    if (req->attr_count)
        return MESH_INVALID;
    for (size_t i = 1; i < 3; i++)
        if (in[i]->layout[MESH_CONTROL_AXES] != n || in[i]->layout[MESH_CONTROL_BITS] != k ||
            in[i]->layout[MESH_CONTROL_WORDS] != w)
            return MESH_INVALID;
    *out = mesh_api_metadata(MESH_KIND_TUPLE, 0, 0, 0);
    if (!control_bound(n, k, contexts, in[0]->info.stored_bytes, &bound->work, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static MeshApiStatus run_control_fused(MeshContext *ctx, const MeshValue *const *in, const MeshRequest *req,
                                       MeshValue **out)
{
    const MeshMetadata *mi[] = {&in[0]->meta, &in[1]->meta, &in[2]->meta};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = probe_control_fused(mi, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    if ((s = mesh_api_admit(ctx, b.work, b.live_bytes)) != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, b.work)) != MESH_OK)
        return s;
    ControlView outer = control_view(in[0]), inner = control_view(in[1]), ref = control_view(in[2]);
    if ((outer.n && (memcmp(outer.ids, inner.ids, outer.n * 8) || memcmp(outer.ids, ref.ids, outer.n * 8))) ||
        (outer.k && outer.w &&
         (memcmp(outer.control, inner.control, outer.k * outer.w * 8) ||
          memcmp(outer.control, ref.control, outer.k * outer.w * 8)))) {
        s = MESH_INVALID;
        goto done;
    }
    /* The inner XOR changes each control by the parity of the mask on that control. Compute the
     * destination row directly so a composed table never has to be allocated. */
    size_t equal = 0, first = outer.contexts;
    for (size_t row = 0; row < outer.contexts; row++) {
        size_t destination = row;
        for (size_t i = 0; i < outer.k; i++) {
            bool parity = false;
            for (size_t j = 0; j < outer.n; j++)
                parity ^= mesh_discrete_bit_at(outer.control + i * outer.w, j) &&
                          mesh_discrete_bit_at(inner.masks + row * outer.w, j);
            if (parity)
                destination ^= (size_t)1 << i;
        }
        bool same = true;
        for (size_t j = 0; j < outer.w; j++)
            if ((inner.masks[row * outer.w + j] ^ outer.masks[destination * outer.w + j]) !=
                ref.masks[row * outer.w + j]) {
                same = false;
                break;
            }
        if (same)
            equal++;
        else if (first == outer.contexts)
            first = row;
    }
    MeshValue *items[3] = {NULL, NULL, NULL};
    size_t count = 2;
    s = mesh_native_count_pow2(ctx, outer.n - outer.k, equal, &items[0]);
    if (s == MESH_OK)
        s = mesh_native_count_pow2(ctx, outer.n - outer.k, outer.contexts - equal, &items[1]);
    if (s == MESH_OK && first != outer.contexts) {
        size_t size = outer.k * (outer.n + 1), vbytes = outer.n * 8;
        uint8_t *a = NULL;
        uint64_t *witness = NULL;
        if (size)
            a = mesh_api_alloc_storage(ctx, size, &s);
        if (s == MESH_OK && vbytes)
            witness = mesh_api_alloc_storage(ctx, vbytes, &s);
        if (s == MESH_OK) {
            for (size_t i = 0; i < outer.k; i++) {
                for (size_t j = 0; j < outer.n; j++)
                    a[i * (outer.n + 1) + j] = (uint8_t)mesh_discrete_bit_at(outer.control + i * outer.w, j);
                a[i * (outer.n + 1) + outer.n] = (uint8_t)((first >> i) & 1);
            }
            size_t rank = mesh_discrete_eliminate(a, outer.k, outer.n, NULL, outer.n);
            if (vbytes)
                memset(witness, 0, vbytes);
            for (size_t i = 0; i < rank; i++)
                for (size_t j = 0; j < outer.n; j++)
                    if (a[i * (outer.n + 1) + j]) {
                        witness[j] = a[i * (outer.n + 1) + outer.n];
                        break;
                    }
            s = mesh_native_u64_vector(ctx, witness, outer.n, &items[2]);
            if (s == MESH_OK)
                count = 3;
        }
        if (vbytes && witness)
            mesh_api_free(ctx, witness, vbytes);
        if (size && a)
            mesh_api_free(ctx, a, size);
    }
    if (s == MESH_OK)
        s = mesh_native_tuple(ctx, items, count, out);
    for (size_t i = 0; i < 3; i++)
        if (items[i])
            mesh_value_release(items[i]);
done:
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_discrete_probe_legacy_control(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                                 const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    (void)r;
    (void)in;
    const MeshAttr *a = mesh_native_attr(req, "bits", MESH_ATTR_U64);
    if (req->attr_count != 1 || !a || a->as.u64 < 4 || a->as.u64 > SIZE_MAX)
        return MESH_INVALID;
    size_t n = (size_t)a->as.u64, w, contexts, bytes;
    if (!control_size(n, 4, &w, &contexts, &bytes) ||
        !control_bound(n, 4, contexts, bytes, &b->work, &b->live_bytes))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_CONTROL_XOR, bytes, n, n);
    out->layout[MESH_CONTROL_AXES] = n;
    out->layout[MESH_CONTROL_BITS] = 4;
    out->layout[MESH_CONTROL_WORDS] = w;
    out->layout[MESH_CONTROL_CONTEXTS] = contexts;
    out->info.context_bits_upper = 4;
    return MESH_OK;
}

MeshApiStatus mesh_discrete_run_legacy_control(MeshContext *ctx, const MeshBuiltinRoute *r,
                                               const MeshValue *const *in, const MeshRequest *req,
                                               MeshValue **out)
{
    const MeshMetadata *mi[] = {&in[0]->meta};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_discrete_probe_legacy_control(r, mi, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    if ((s = mesh_api_check_metadata(ctx, &meta)) != MESH_OK)
        return s;
    if ((s = mesh_api_admit(ctx, b.work, b.live_bytes)) != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, b.work)) != MESH_OK)
        return s;
    if (mesh_code_size(in[0]->data.code) != 16) {
        s = MESH_INVALID;
        goto done;
    }
    const uint8_t *mask = mesh_code_data(in[0]->data.code);
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s != MESH_OK)
        goto done;
    ControlView c = control_view(v);
    for (size_t i = 0; i < c.n; i++) {
        c.ids[i] = i;
        mesh_discrete_set_bit(c.control + (i % 4) * c.w, i);
    }
    for (size_t i = 0; i < 16; i++)
        c.masks[i * c.w] = mask[i];
    *out = v;
    s = MESH_OK;
done:
    mesh_api_end_kernel(ctx);
    return s;
}
