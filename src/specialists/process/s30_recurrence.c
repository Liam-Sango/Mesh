/* S30 — linear recurrence summary. */
/* Use an augmented companion matrix to compute a recurrence term, an exclusive prefix or d
 * consecutive terms. Supply a positive order d, d coefficients and d initial terms. Modular
 * inputs need canonical residues and modulus at least two. */
/* Powering uses O(d²) cells and O(d³ log(n+1)) scalar work for positive n. Exact coefficient
 * sizes can grow with n. */

#include "specialists/process/process_module.h"

MeshApiStatus mesh_process_probe_recurrence(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                            const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    if (in[0]->layout[MESH_RECURRENCE_ENCODING] == MESH_RECURRENCE_MODULAR) {
        const MeshAttr *a = mesh_native_attr(req, "n", MESH_ATTR_U64);
        if (!a || req->attr_count != 1)
            return MESH_INVALID;
        size_t d = in[0]->layout[MESH_RECURRENCE_ORDER], t, cells, work, live, rounds = 1;
        if (!mesh_api_add_size(d, 1, &t) || !mesh_api_mul_size(t, t, &cells))
            return MESH_RANGE;
        for (uint64_t z = a->as.u64; z; z >>= 1)
            rounds++;
        if (!mesh_api_mul_size(cells, t, &work) || !mesh_api_mul_size(work, rounds, &work) ||
            !mesh_api_mul_size(work, 512, &work) || !mesh_api_add_size(work, 8192, &work) ||
            !mesh_api_mul_size(cells, 4 * sizeof(uint64_t), &live) || !mesh_api_add_size(live, 8192, &live))
            return MESH_RANGE;
        b->work = work;
        b->live_bytes = live;
        if (!strcmp(r->operation_id, "sequence.advance")) {
            size_t bytes;
            if (!mesh_api_mul_size(d, sizeof(uint64_t), &bytes))
                return MESH_RANGE;
            *out = mesh_api_metadata(MESH_KIND_U64_VECTOR, bytes, 0, 0);
            out->layout[MESH_VECTOR_LENGTH] = d;
        } else
            *out = mesh_native_scalar_metadata(MESH_DOMAIN_NAT, in[0]->info.coefficient_bits_upper);
        return MESH_OK;
    }
    if (in[0]->layout[MESH_RECURRENCE_ENCODING] == MESH_RECURRENCE_NUMERIC) {
        const MeshAttr *a = mesh_native_attr(req, "n", MESH_ATTR_U64);
        if (!a || req->attr_count != 1)
            return MESH_INVALID;
        size_t d = in[0]->layout[MESH_RECURRENCE_ORDER], t, cells, all, bits, w, scratch, ops, work, live,
               heap, rounds = 1;
        MeshDomain domain = in[0]->info.domain;
        if (!mesh_api_add_size(d, 1, &t) || !mesh_api_mul_size(t, t, &cells) ||
            !mesh_api_add_size(cells, t, &all))
            return MESH_BUDGET;
        for (uint64_t z = a->as.u64; z; z >>= 1)
            rounds++;
        if (domain == MESH_DOMAIN_INTERVAL || domain == MESH_DOMAIN_GF2)
            bits = domain == MESH_DOMAIN_GF2 ? 1 : 64;
        else if (a->as.u64 >= SIZE_MAX || !mesh_api_add_size(in[0]->info.coefficient_bits_upper, 4, &bits) ||
                 !mesh_api_mul_size(bits, t, &bits) ||
                 !mesh_api_mul_size(bits, (size_t)a->as.u64 + 1, &bits) || !mesh_api_mul_size(bits, 4, &bits))
            return MESH_BUDGET;
        if (!mesh_num_bound(domain, bits, &w, &scratch) || !mesh_api_mul_size(cells, t, &ops) ||
            !mesh_api_mul_size(ops, rounds, &ops) || !mesh_api_mul_size(ops, 4, &ops) ||
            !mesh_api_add_size(ops, all, &ops) || !mesh_api_mul_size(ops, w, &work) ||
            !mesh_api_add_size(work, 8192, &work) || !mesh_api_mul_size(cells, 4 * sizeof(MeshNum), &live) ||
            !mesh_api_mul_size(all, 8, &ops) || !mesh_num_heap_bound(domain, bits, ops, &heap) ||
            !mesh_api_add_size(live, heap, &live) || !mesh_api_add_size(live, scratch, &live) ||
            !mesh_api_add_size(live, 8192, &live))
            return MESH_RANGE;
        b->work = work;
        b->live_bytes = live;
        if (!strcmp(r->operation_id, "sequence.advance"))
            return mesh_vector_metadata(domain, d, bits, out);
        *out = mesh_native_scalar_metadata(domain, bits);
        return MESH_OK;
    }
    const MeshAttr *a = mesh_native_attr(req, "n", MESH_ATTR_U64);
    if (!a || req->attr_count != 1)
        return MESH_INVALID;
    size_t d = in[0]->layout[MESH_RECURRENCE_ORDER], w = in[0]->info.coefficient_bits_upper, lg = 0,
           t = d + 1, bits, steps, cells, ops, bytes;
    if (!d || d == SIZE_MAX)
        return MESH_RANGE;
    for (size_t z = t; z; z >>= 1)
        lg++;
    if (a->as.u64 >= SIZE_MAX)
        return MESH_BUDGET;
    steps = (size_t)a->as.u64;
    /* Matrix powers for prefix include an extra sum coordinate. */
    if (!mesh_api_add_size(w, lg + 2, &bits) || !mesh_api_mul_size(bits, steps + 1, &bits) ||
        !mesh_api_add_size(bits, w + 2, &bits))
        return MESH_BUDGET;
    if (bits > 62)
        return MESH_BUDGET;
    if (!mesh_api_mul_size(t, t, &cells) || !mesh_api_mul_size(cells, t, &ops) ||
        !mesh_api_mul_size(ops, 256, &ops) || !mesh_api_mul_size(cells, 4 * sizeof(int64_t), &bytes) ||
        !mesh_api_add_size(bytes, 4096, &bytes))
        return MESH_RANGE;
    b->work = ops;
    b->live_bytes = bytes;
    if (!strcmp(r->operation_id, "sequence.advance")) {
        MeshApiStatus s = mesh_vector_metadata(MESH_DOMAIN_Z, d, bits, out);
        if (s != MESH_OK)
            return s;
        if (!mesh_api_add_size(b->live_bytes, out->retained_bytes, &b->live_bytes))
            return MESH_RANGE;
    } else
        *out = mesh_native_scalar_metadata(MESH_DOMAIN_Z, bits);
    return MESH_OK;
}

MeshApiStatus mesh_process_import_recurrence(MeshContext *ctx, const char *id, const void *input, size_t size,
                                             MeshValue **out)
{
    if (strcmp(id, "sequence.linear_recurrence@1"))
        return MESH_UNSUPPORTED;
    if (!input || size != sizeof(MeshRecurrenceI64Input))
        return MESH_INVALID;
    const MeshRecurrenceI64Input *x = input;
    size_t count, bytes, bits = 1;
    if (!x->order || !x->coefficients || !x->initial)
        return MESH_INVALID;
    if (!mesh_api_mul_size(x->order, 2, &count) || !mesh_api_mul_size(count, sizeof(int64_t), &bytes) ||
        !mesh_api_add_size(sizeof(Recurrence), bytes, &bytes))
        return MESH_RANGE;
    if (x->order > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    size_t work, live;
    if (!mesh_api_mul_size(bytes, 3, &work) || !mesh_api_add_size(work, 4096, &work) ||
        !mesh_api_add_size(bytes, sizeof(MeshValue), &live))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < x->order; i++) {
        size_t a = mesh_process_width(x->coefficients[i]), b = mesh_process_width(x->initial[i]);
        if (a > bits)
            bits = a;
        if (b > bits)
            bits = b;
    }
    if (bits > ctx->config.budget.max_coefficient_bits) {
        mesh_api_end_kernel(ctx);
        return MESH_BUDGET;
    }
    s = mesh_api_charge(ctx, bytes);
    if (s != MESH_OK) {
        mesh_api_end_kernel(ctx);
        return s;
    }
    MeshMetadata m = mesh_api_metadata(MESH_KIND_RECURRENCE, bytes, 0, x->order);
    m.layout[MESH_RECURRENCE_ORDER] = x->order;
    m.info.coefficient_bits_upper = bits;
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s == MESH_OK) {
        Recurrence *p = (*out)->data.native.payload;
        p->d = x->order;
        p->generic = false;
        p->domain = MESH_DOMAIN_Z;
        memcpy(p->data, x->coefficients, x->order * sizeof(int64_t));
        memcpy(p->data + x->order, x->initial, x->order * sizeof(int64_t));
    }
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_process_import_num_recurrence(MeshContext *ctx, const void *input, size_t size,
                                                 MeshValue **out)
{
    if (!input || size != sizeof(MeshRecurrenceInput))
        return MESH_INVALID;
    const MeshRecurrenceInput *x = input;
    size_t count, bytes, bits = x->domain == MESH_DOMAIN_INTERVAL ? 64 : 1, work, live, w, scratch, heap;
    if (!x->order || !x->coefficients || !x->initial)
        return MESH_INVALID;
    if (x->domain != MESH_DOMAIN_Z && x->domain != MESH_DOMAIN_Q && x->domain != MESH_DOMAIN_GF2 &&
        x->domain != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if (!mesh_api_mul_size(x->order, 2, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(NumRecurrence), &bytes))
        return MESH_RANGE;
    if (count > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    for (size_t i = 0; x->domain != MESH_DOMAIN_INTERVAL && i < count; i++) {
        const MeshNumberInput *v = i < x->order ? &x->coefficients[i] : &x->initial[i - x->order];
        const MeshIntegerInput *parts[] = {&v->numerator, &v->denominator};
        for (size_t j = 0; j < (x->domain == MESH_DOMAIN_Q ? 2u : 1u); j++) {
            size_t limbs = parts[j]->limb_count;
            if (limbs && !parts[j]->limbs)
                return MESH_INVALID;
            if (limbs > SIZE_MAX / 32)
                return MESH_RANGE;
            if (limbs) {
                size_t b = (limbs - 1) * 32 + mesh_process_uw(parts[j]->limbs[limbs - 1]);
                if (b > bits)
                    bits = b;
            }
        }
    }
    if (!mesh_num_bound(x->domain, bits, &w, &scratch) || !mesh_api_mul_size(count, w, &work) ||
        !mesh_api_add_size(work, bytes, &work) || !mesh_api_add_size(work, 4096, &work) ||
        !mesh_num_heap_bound(x->domain, bits, count, &heap) || !mesh_api_add_size(bytes, heap, &live) ||
        !mesh_api_add_size(live, scratch, &live) || !mesh_api_add_size(live, sizeof(MeshValue), &live))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_RECURRENCE, bytes, 0, x->order);
    m.layout[MESH_RECURRENCE_ORDER] = x->order;
    m.layout[MESH_RECURRENCE_ENCODING] = MESH_RECURRENCE_NUMERIC;
    m.info.domain = x->domain;
    m.info.guarantee = x->domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    m.info.coefficient_bits_upper = bits;
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s != MESH_OK)
        goto numrec_done;
    NumRecurrence *p = (*out)->data.native.payload;
    p->d = x->order;
    p->generic = true;
    p->domain = x->domain;
    for (size_t i = 0; i < count; i++) {
        const MeshNumberInput *v = i < x->order ? &x->coefficients[i] : &x->initial[i - x->order];
        s = mesh_num_import(ctx, x->domain, v, &p->data[i]);
        if (s != MESH_OK) {
            mesh_value_release(*out);
            *out = NULL;
            break;
        }
        (*out)->meta.info.stored_bytes += mesh_num_heap_bytes(&p->data[i]);
        (*out)->meta.retained_bytes += mesh_num_heap_bytes(&p->data[i]);
    }
numrec_done:
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_process_import_mod_recurrence(MeshContext *ctx, const void *input, size_t size,
                                                 MeshValue **out)
{
    if (!input || size != sizeof(MeshModularRecurrenceInput))
        return MESH_INVALID;
    const MeshModularRecurrenceInput *x = input;
    size_t count, bytes, work, live;
    if (!x->order || x->modulus < 2 || !x->coefficients || !x->initial)
        return MESH_INVALID;
    if (!mesh_api_mul_size(x->order, 2, &count) || !mesh_api_mul_size(count, sizeof(uint64_t), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(ModRecurrence), &bytes) || !mesh_api_mul_size(bytes, 3, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_api_add_size(bytes, sizeof(MeshValue), &live))
        return MESH_RANGE;
    if (count > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < x->order; i++)
        if (x->coefficients[i] >= x->modulus || x->initial[i] >= x->modulus) {
            s = MESH_INVALID;
            goto mod_import_end;
        }
    MeshMetadata m = mesh_api_metadata(MESH_KIND_RECURRENCE, bytes, 0, x->order);
    m.layout[MESH_RECURRENCE_ORDER] = x->order;
    m.layout[MESH_RECURRENCE_ENCODING] = MESH_RECURRENCE_MODULAR;
    m.info.domain = MESH_DOMAIN_MODULAR;
    m.info.coefficient_bits_upper = mesh_process_uw(x->modulus - 1);
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s == MESH_OK) {
        ModRecurrence *p = (*out)->data.native.payload;
        p->d = x->order;
        p->generic = false;
        p->domain = MESH_DOMAIN_MODULAR;
        p->modulus = x->modulus;
        memcpy(p->data, x->coefficients, x->order * sizeof(uint64_t));
        memcpy(p->data + x->order, x->initial, x->order * sizeof(uint64_t));
    }
mod_import_end:
    mesh_api_end_kernel(ctx);
    return s;
}

bool mesh_process_product(const int64_t *a, const int64_t *b, int64_t *c, size_t d)
{
    for (size_t i = 0; i < d; i++)
        for (size_t j = 0; j < d; j++) {
            int64_t x = 0;
            for (size_t k = 0; k < d; k++) {
                int64_t y;
                if (!mesh_process_times(a[i * d + k], b[k * d + j], &y) || !mesh_process_plus(x, y, &x))
                    return false;
            }
            c[i * d + j] = x;
        }
    return true;
}

/* Both residues are below m. Test the distance to m before adding, since even the unreduced sum may
 * overflow uint64_t. */
static uint64_t modadd(uint64_t a, uint64_t b, uint64_t m)
{
    return a >= m - b ? a - (m - b) : a + b;
}

static uint64_t modmul(uint64_t a, uint64_t b, uint64_t m)
{
    uint64_t z = 0;
    while (b) {
        if (b & 1)
            z = modadd(z, a, m);
        b >>= 1;
        if (b)
            a = modadd(a, a, m);
    }
    return z;
}

static void modmatmul(const uint64_t *a, const uint64_t *b, uint64_t *out, size_t n, uint64_t m)
{
    for (size_t i = 0; i < n; i++)
        for (size_t j = 0; j < n; j++) {
            uint64_t z = 0;
            for (size_t k = 0; k < n; k++)
                z = modadd(z, modmul(a[i * n + k], b[k * n + j], m), m);
            out[i * n + j] = z;
        }
}

MeshApiStatus mesh_process_run_mod_recurrence(MeshContext *ctx, const MeshBuiltinRoute *r,
                                              const MeshValue *const *in, const MeshRequest *req,
                                              MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_process_probe_recurrence(r, im, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    ModRecurrence *p = in[0]->data.native.payload;
    size_t d = p->d, t = d + 1, cells = t * t, bytes = (3 * cells + d) * sizeof(uint64_t);
    uint64_t *mem = NULL;
    s = mesh_api_alloc(ctx, bytes, (void **)&mem);
    if (s != MESH_OK)
        goto mod_end;
    memset(mem, 0, bytes);
    uint64_t *base = mem, *acc = base + cells, *tmp = acc + cells, *result = tmp + cells;
    for (size_t i = 0; i < t; i++)
        acc[i * t + i] = 1;
    for (size_t i = 0; i + 1 < d; i++)
        base[i * t + i + 1] = 1;
    for (size_t j = 0; j < d; j++)
        base[(d - 1) * t + j] = p->data[j];
    base[d * t] = 1;
    base[d * t + d] = 1;
    uint64_t n = mesh_native_attr(req, "n", MESH_ATTR_U64)->as.u64;
    while (n) {
        if (n & 1) {
            modmatmul(acc, base, tmp, t, p->modulus);
            memcpy(acc, tmp, cells * sizeof(uint64_t));
        }
        n >>= 1;
        if (n) {
            modmatmul(base, base, tmp, t, p->modulus);
            memcpy(base, tmp, cells * sizeof(uint64_t));
        }
    }
    if (!strcmp(r->operation_id, "sequence.advance")) {
        for (size_t i = 0; i < d; i++)
            for (size_t j = 0; j < d; j++)
                result[i] = modadd(result[i], modmul(acc[i * t + j], p->data[d + j], p->modulus), p->modulus);
        s = mesh_native_u64_vector(ctx, result, d, out);
    } else {
        size_t row = !strcmp(r->operation_id, "sequence.term") ? 0 : d;
        uint64_t v = 0;
        for (size_t j = 0; j < d; j++)
            v = modadd(v, modmul(acc[row * t + j], p->data[d + j], p->modulus), p->modulus);
        MeshNum x = {0};
        s = mesh_num_u64(ctx, MESH_DOMAIN_NAT, v, &x);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, MESH_DOMAIN_NAT, &x, out);
        mesh_num_clear(ctx, &x);
    }
mod_end:
    if (mem)
        mesh_api_free(ctx, mem, bytes);
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_process_run_num_recurrence(MeshContext *ctx, const MeshBuiltinRoute *r,
                                              const MeshValue *const *in, const MeshRequest *req,
                                              MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_process_probe_recurrence(r, im, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    NumRecurrence *p = in[0]->data.native.payload;
    size_t d = p->d, t = d + 1, cells = t * t, count = 3 * cells + t, bytes = count * sizeof(MeshNum);
    MeshDomain domain = p->domain;
    MeshNum *mem = NULL;
    s = mesh_api_alloc(ctx, bytes, (void **)&mem);
    if (s != MESH_OK)
        goto nr_end;
    memset(mem, 0, bytes);
    MeshNum *base = mem, *acc = base + cells, *tmp = acc + cells, *result = tmp + cells;
    for (size_t i = 0; i < t; i++) {
        s = mesh_num_i64(ctx, domain, 1, &acc[i * t + i]);
        if (s != MESH_OK)
            goto nr_end;
    }
    for (size_t i = 0; i + 1 < d; i++) {
        s = mesh_num_i64(ctx, domain, 1, &base[i * t + i + 1]);
        if (s != MESH_OK)
            goto nr_end;
    }
    for (size_t i = 0; i < d; i++) {
        s = mesh_num_copy(ctx, &p->data[i], &base[(d - 1) * t + i]);
        if (s != MESH_OK)
            goto nr_end;
    }
    s = mesh_num_i64(ctx, domain, 1, &base[d * t]);
    if (s == MESH_OK)
        s = mesh_num_i64(ctx, domain, 1, &base[d * t + d]);
    if (s != MESH_OK)
        goto nr_end;
    uint64_t n = mesh_native_attr(req, "n", MESH_ATTR_U64)->as.u64;
    while (n) {
        if (n & 1) {
            s = mesh_process_nmatmul(ctx, domain, acc, base, tmp, t);
            if (s != MESH_OK)
                goto nr_end;
            mesh_process_clear_nums(ctx, acc, cells);
            for (size_t i = 0; i < cells; i++) {
                acc[i] = tmp[i];
                memset(&tmp[i], 0, sizeof tmp[i]);
            }
        }
        n >>= 1;
        if (n) {
            s = mesh_process_nmatmul(ctx, domain, base, base, tmp, t);
            if (s != MESH_OK)
                goto nr_end;
            mesh_process_clear_nums(ctx, base, cells);
            for (size_t i = 0; i < cells; i++) {
                base[i] = tmp[i];
                memset(&tmp[i], 0, sizeof tmp[i]);
            }
        }
    }
    for (size_t i = 0; i < t; i++)
        for (size_t j = 0; j < d; j++) {
            MeshNum term = {0}, z = {0};
            s = mesh_num_mul(ctx, domain, &acc[i * t + j], &p->data[d + j], &term);
            if (s == MESH_OK)
                s = mesh_num_add(ctx, domain, &result[i], &term, &z);
            mesh_num_clear(ctx, &term);
            if (s != MESH_OK) {
                mesh_num_clear(ctx, &z);
                goto nr_end;
            }
            mesh_num_clear(ctx, &result[i]);
            result[i] = z;
        }
    if (!strcmp(r->operation_id, "sequence.advance")) {
        uint64_t *ids;
        MeshNum *entries;
        s = mesh_vector_new(ctx, &meta, out, &ids, &entries);
        if (s == MESH_OK)
            for (size_t i = 0; i < d; i++) {
                ids[i] = i;
                entries[i] = result[i];
                memset(&result[i], 0, sizeof result[i]);
            }
    } else {
        s = mesh_native_number(ctx, domain, &result[!strcmp(r->operation_id, "sequence.term") ? 0 : d], out);
    }
nr_end:
    if (mem) {
        mesh_process_clear_nums(ctx, mem, count);
        mesh_api_free(ctx, mem, bytes);
    }
    mesh_api_end_kernel(ctx);
    return s;
}

/* The integer path uses the same augmented matrix as the domain-generic path. */
MeshApiStatus mesh_process_run_recurrence(MeshContext *ctx, const MeshBuiltinRoute *r,
                                          const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    if (r->inputs[0] == MESH_KIND_RECURRENCE &&
        in[0]->meta.layout[MESH_RECURRENCE_ENCODING] == MESH_RECURRENCE_MODULAR)
        return mesh_process_run_mod_recurrence(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_RECURRENCE &&
        in[0]->meta.layout[MESH_RECURRENCE_ENCODING] == MESH_RECURRENCE_NUMERIC)
        return mesh_process_run_num_recurrence(ctx, r, in, req, out);
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_process_probe_recurrence(r, im, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    Recurrence *p = in[0]->data.native.payload;
    size_t d = p->d, t = d + 1, cells = t * t, bytes = cells * sizeof(int64_t), total = bytes * 3;
    int64_t *buf = NULL;
    s = mesh_api_alloc(ctx, total, (void **)&buf);
    if (s != MESH_OK)
        goto done;
    memset(buf, 0, total);
    int64_t *base = buf, *acc = buf + cells, *tmp = buf + 2 * cells;
    for (size_t i = 0; i < t; i++)
        acc[i * t + i] = 1;
    for (size_t i = 0; i + 1 < d; i++)
        base[i * t + i + 1] = 1;
    for (size_t j = 0; j < d; j++)
        base[(d - 1) * t + j] = p->data[j];
    base[d * t] = 1;
    base[d * t + d] = 1;
    uint64_t n = mesh_native_attr(req, "n", MESH_ATTR_U64)->as.u64;
    while (n) {
        if (n & 1) {
            if (!mesh_process_product(acc, base, tmp, t)) {
                s = MESH_RANGE;
                goto done;
            }
            memcpy(acc, tmp, bytes);
        }
        n >>= 1;
        if (n) {
            if (!mesh_process_product(base, base, tmp, t)) {
                s = MESH_RANGE;
                goto done;
            }
            memcpy(base, tmp, bytes);
        }
    }
    if (!strcmp(r->operation_id, "sequence.advance")) {
        uint64_t *ids;
        MeshNum *entries;
        s = mesh_vector_new(ctx, &meta, out, &ids, &entries);
        if (s != MESH_OK)
            goto done;
        for (size_t i = 0; i < d; i++) {
            int64_t x = 0;
            ids[i] = i;
            for (size_t j = 0; j < d; j++) {
                int64_t z;
                if (!mesh_process_times(acc[i * t + j], p->data[d + j], &z) || !mesh_process_plus(x, z, &x)) {
                    s = MESH_RANGE;
                    goto fail;
                }
            }
            s = mesh_num_i64(ctx, MESH_DOMAIN_Z, x, &entries[i]);
            if (s != MESH_OK)
                goto fail;
        }
        goto done;
    }
    {
        size_t row = !strcmp(r->operation_id, "sequence.term") ? 0 : d;
        int64_t x = 0;
        for (size_t j = 0; j < d; j++) {
            int64_t z;
            if (!mesh_process_times(acc[row * t + j], p->data[d + j], &z) || !mesh_process_plus(x, z, &x)) {
                s = MESH_RANGE;
                goto done;
            }
        }
        MeshNum result = {0};
        s = mesh_num_i64(ctx, MESH_DOMAIN_Z, x, &result);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, MESH_DOMAIN_Z, &result, out);
        mesh_num_clear(ctx, &result);
        goto done;
    }
fail:
    mesh_value_release(*out);
    *out = NULL;
done:
    if (buf)
        mesh_api_free(ctx, buf, total);
    mesh_api_end_kernel(ctx);
    return s;
}
