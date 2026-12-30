/* S24 — sparse walsh spectra. */
/* Expand a function in Walsh characters χ_S(x) = (−1)^(S·x). Coefficients use the uniform mean
 * convention. Hypercube inversion requires rational coefficients and zero constant term. Noise
 * needs a ratio in [−1,1], with denominator one for integer coefficients. */
/* Inner mean scans two sorted mask lists. Multiplication generates at most st candidates. Basis
 * conversion expands a degree-k mask into 2^k candidates. */

#include "specialists/algebra/symbolic_module.h"

size_t mesh_symbolic_weight(const uint64_t *m, size_t words)
{
    size_t n = 0;
    for (size_t j = 0; j < words; j++) {
        uint64_t x = m[j];
        while (x) {
            x &= x - 1;
            n++;
        }
    }
    return n;
}

MeshApiStatus mesh_symbolic_run_walsh(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                      const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[2] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_symbolic_probe(r, im, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    Symbolic *p = in[0]->data.native.payload, *q = r->input_count == 2 ? in[1]->data.native.payload : NULL;
    MeshDomain d = p->domain;
    if (q && (p->n != q->n ||
              (p->n && memcmp(mesh_symbolic_axes(p), mesh_symbolic_axes(q), p->n * sizeof(uint64_t)))))
        return MESH_INVALID;
    bool sum = !strcmp(r->operation_id, "function.sum"),
         inner = !strcmp(r->operation_id, "function.inner_mean"),
         inverse = !strcmp(r->operation_id, "spectral.hypercube_inverse"),
         noise = !strcmp(r->operation_id, "spectral.noise");
    /* The constant character lies in the null space. Sorted supports put its coefficient first
     * whenever it is present. */
    if (inverse && p->terms && mesh_symbolic_weight(mesh_symbolic_masks(p), p->words) == 0)
        return MESH_GUARANTEE;
    if (noise) {
        int64_t x = mesh_native_attr(req, "numerator", MESH_ATTR_I64)->as.i64;
        uint64_t den = mesh_native_attr(req, "denominator", MESH_ATTR_U64)->as.u64;
        uint64_t mag = x < 0 ? (uint64_t)(-(x + 1)) + 1 : (uint64_t)x;
        if (mag > den)
            return MESH_INVALID;
    }
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    MeshNum total = {0}, tmp = {0}, factor = {0}, part = {0}, base = {0}, denom = {0};
    MeshValue *v = NULL;
    if (sum || inner) {
        s = mesh_num_i64(ctx, d, 0, &total);
        if (s != MESH_OK)
            goto done;
        if (sum) {
            if (p->terms && mesh_symbolic_weight(mesh_symbolic_masks(p), p->words) == 0) {
                if (d == MESH_DOMAIN_INTERVAL) {
                    s = mesh_num_i64(ctx, d, 2, &base);
                    if (s == MESH_OK)
                        s = mesh_num_pow(ctx, d, &base, p->n, &factor);
                    if (s == MESH_OK)
                        s = mesh_num_mul(ctx, d, &mesh_symbolic_coeff(p)[0], &factor, &tmp);
                } else {
                    s = mesh_num_shift(ctx, &mesh_symbolic_coeff(p)[0], p->n, &tmp);
                }
                if (s != MESH_OK)
                    goto done;
                mesh_num_clear(ctx, &total);
                total = tmp;
                memset(&tmp, 0, sizeof tmp);
            }
        } else {
            if (!q) {
                s = MESH_INTERNAL;
                goto done;
            }
            size_t i = 0, j = 0;
            while (i < p->terms && j < q->terms) {
                int c = mesh_symbolic_mask_compare(mesh_symbolic_masks(p) + i * p->words,
                                                   mesh_symbolic_masks(q) + j * q->words, p->words);
                if (c < 0) {
                    i++;
                    continue;
                }
                if (c > 0) {
                    j++;
                    continue;
                }
                s = mesh_num_mul(ctx, d, &mesh_symbolic_coeff(p)[i], &mesh_symbolic_coeff(q)[j], &part);
                if (s != MESH_OK)
                    goto done;
                s = mesh_num_add(ctx, d, &total, &part, &tmp);
                mesh_num_clear(ctx, &part);
                if (s != MESH_OK)
                    goto done;
                mesh_num_clear(ctx, &total);
                total = tmp;
                memset(&tmp, 0, sizeof tmp);
                i++;
                j++;
            }
        }
        s = mesh_native_number(ctx, d, &total, out);
        goto done;
    }
    s = mesh_symbolic_new(ctx, &meta, &v);
    if (s != MESH_OK)
        goto done;
    Symbolic *o = v->data.native.payload;
    o->n = p->n;
    o->words = p->words;
    o->capacity = meta.layout[MESH_SYMBOLIC_TERMS];
    o->domain = d;
    if (p->n)
        memcpy(mesh_symbolic_axes(o), mesh_symbolic_axes(p), p->n * sizeof(uint64_t));
    if (noise) {
        int64_t x = mesh_native_attr(req, "numerator", MESH_ATTR_I64)->as.i64;
        uint64_t y = mesh_native_attr(req, "denominator", MESH_ATTR_U64)->as.u64;
        s = mesh_num_i64(ctx, d, x, &base);
        if (s != MESH_OK)
            goto done;
        if (y != 1) {
            s = mesh_num_u64(ctx, d, y, &denom);
            if (s != MESH_OK)
                goto done;
            s = mesh_num_div(ctx, d, &base, &denom, &tmp);
            if (s != MESH_OK)
                goto done;
            mesh_num_clear(ctx, &base);
            base = tmp;
            memset(&tmp, 0, sizeof tmp);
        }
    }
    for (size_t i = 0; i < p->terms; i++) {
        const uint64_t k = mesh_symbolic_weight(mesh_symbolic_masks(p) + i * p->words, p->words);
        if (!noise && !k)
            continue;
        if (noise)
            s = mesh_num_pow(ctx, d, &base, k, &factor);
        else {
            if (k > UINT64_MAX / 2) {
                s = MESH_RANGE;
                goto done;
            }
            s = mesh_num_u64(ctx, d, k * 2, &factor);
        }
        if (s != MESH_OK)
            goto done;
        s = inverse ? mesh_num_div(ctx, d, &mesh_symbolic_coeff(p)[i], &factor, &part)
                    : mesh_num_mul(ctx, d, &mesh_symbolic_coeff(p)[i], &factor, &part);
        mesh_num_clear(ctx, &factor);
        if (s != MESH_OK)
            goto done;
        if (mesh_num_is_zero(d, &part)) {
            mesh_num_clear(ctx, &part);
            continue;
        }
        /* Diagonal spectral operations keep the input support order. */
        if (p->words)
            memcpy(mesh_symbolic_masks(o) + o->terms * o->words,
                   mesh_symbolic_masks(p) + i * p->words, p->words * sizeof(uint64_t));
        mesh_symbolic_coeff(o)[o->terms++] = part;
        part = (MeshNum){0};
    }
    mesh_symbolic_finalize(v);
    *out = v;
    v = NULL;
done:
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &tmp);
    mesh_num_clear(ctx, &factor);
    mesh_num_clear(ctx, &part);
    mesh_num_clear(ctx, &base);
    mesh_num_clear(ctx, &denom);
    if (v)
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_symbolic_run_pullback(MeshContext *ctx, const MeshBuiltinRoute *r,
                                         const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, &in[1]->meta};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_symbolic_probe(r, im, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    size_t rows, cols;
    const uint64_t *input_ids, *output_ids, *matrix, *bias;
    Symbolic *p = in[0]->data.native.payload;
    s = mesh_discrete_affine_view(in[1], &rows, &cols, &input_ids, &output_ids, &matrix, &bias);
    if (s != MESH_OK)
        return s;
    if (rows != p->n || (rows && memcmp(output_ids, mesh_symbolic_axes(p), rows * sizeof(uint64_t))))
        return MESH_INVALID;
    for (size_t i = 1; i < cols; i++)
        if (input_ids[i - 1] >= input_ids[i])
            return MESH_INVALID;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    const size_t stride = cols / 64 + (cols % 64 != 0);
    s = mesh_symbolic_new(ctx, &meta, &v);
    if (s != MESH_OK)
        goto done;
    Symbolic *o = v->data.native.payload;
    o->n = cols;
    o->words = stride;
    o->capacity = meta.layout[MESH_SYMBOLIC_TERMS];
    o->domain = p->domain;
    if (cols)
        memcpy(mesh_symbolic_axes(o), input_ids, cols * sizeof(uint64_t));
    for (size_t i = 0; i < p->terms; i++) {
        uint64_t *mask = mesh_symbolic_masks(o) + i * stride;
        bool sign = false;
        for (size_t j = 0; j < rows; j++)
            if ((mesh_symbolic_masks(p)[i * p->words + j / 64] >> (j % 64)) & 1u) {
                sign ^= (bias[j / 64] >> (j % 64)) & 1u;
                for (size_t k = 0; k < stride; k++)
                    mask[k] ^= matrix[j * stride + k];
            }
        const MeshNum *c = &mesh_symbolic_coeff(p)[i];
        MeshNum *dest = &mesh_symbolic_coeff(o)[i];
        s = sign ? mesh_num_neg(ctx, p->domain, c, dest) : mesh_num_copy(ctx, c, dest);
        if (s != MESH_OK)
            goto done;
        ++o->terms;
    }
    s = mesh_symbolic_canonicalize_candidates(ctx, o);
    if (s != MESH_OK)
        goto done;
    mesh_symbolic_finalize(v);
    *out = v;
    v = NULL;
done:
    if (v)
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}

static void sort_supports(Symbolic *value, size_t *order, uint64_t *saved_mask)
{
    const size_t count = value->terms, words = value->words, row_bytes = words * sizeof(uint64_t);
    size_t *scratch = order + count;
    uint64_t *supports = mesh_symbolic_masks(value);
    MeshNum *numbers = mesh_symbolic_coeff(value);
    for (size_t i = 0; i < count; ++i)
        order[i] = i;
    for (size_t width = 1; width < count; width *= 2) {
        for (size_t first = 0; first < count; first += 2 * width) {
            const size_t middle = first + width < count ? first + width : count;
            const size_t end = first + 2 * width < count ? first + 2 * width : count;
            size_t left = first, right = middle;
            for (size_t dest = first; dest < end; ++dest) {
                if (right == end || (left < middle &&
                                     mesh_symbolic_mask_compare(supports + order[left] * words,
                                                                supports + order[right] * words, words) <= 0))
                    scratch[dest] = order[left++];
                else
                    scratch[dest] = order[right++];
            }
        }
        memcpy(order, scratch, count * sizeof *order);
    }

    /* Apply each permutation cycle once. Moving the owning MeshNum and
     * its mask together keeps temporary storage independent of limb size. */
    for (size_t i = 0; i < count; ++i) {
        if (order[i] == i)
            continue;
        const MeshNum saved = numbers[i];
        if (words)
            memcpy(saved_mask, supports + i * words, row_bytes);
        size_t dest = i;
        while (order[dest] != i) {
            const size_t source = order[dest];
            numbers[dest] = numbers[source];
            if (words)
                memcpy(supports + dest * words, supports + source * words, row_bytes);
            order[dest] = dest;
            dest = source;
        }
        numbers[dest] = saved;
        if (words)
            memcpy(supports + dest * words, saved_mask, row_bytes);
        order[dest] = dest;
    }
}

static MeshApiStatus merge_supports(MeshContext *ctx, Symbolic *value)
{
    MeshNum *numbers = mesh_symbolic_coeff(value);
    uint64_t *supports = mesh_symbolic_masks(value);
    const size_t words = value->words;
    size_t kept = 0, first = 0;
    while (first < value->terms) {
        size_t end = first + 1;
        while (end < value->terms &&
               !mesh_symbolic_mask_compare(supports + first * words, supports + end * words, words))
            ++end;
        if (kept != first) {
            if (words)
                memcpy(supports + kept * words, supports + first * words, words * sizeof(uint64_t));
            numbers[kept] = numbers[first];
            numbers[first] = (MeshNum){0};
        }
        for (size_t i = first + 1; i < end; ++i) {
            MeshNum sum = {0};
            MeshApiStatus status = mesh_num_add(ctx, value->domain, &numbers[kept], &numbers[i], &sum);
            if (status != MESH_OK)
                return status;
            mesh_num_clear(ctx, &numbers[kept]);
            mesh_num_clear(ctx, &numbers[i]);
            numbers[kept] = sum;
        }
        if (mesh_num_is_zero(value->domain, &numbers[kept]))
            mesh_num_clear(ctx, &numbers[kept]);
        else
            ++kept;
        first = end;
    }
    value->terms = kept;
    return MESH_OK;
}

MeshApiStatus mesh_symbolic_canonicalize_candidates(MeshContext *ctx, Symbolic *value)
{
    if (value->terms < 2)
        return merge_supports(ctx, value);
    const size_t index_bytes = value->terms * 2 * sizeof(size_t);
    const size_t mask_bytes = value->words * sizeof(uint64_t);
    size_t *order = NULL;
    uint64_t *mask = NULL;
    MeshApiStatus status;
    order = mesh_api_alloc_storage(ctx, index_bytes, &status);
    if (status == MESH_OK && mask_bytes)
        mask = mesh_api_alloc_storage(ctx, mask_bytes, &status);
    if (status == MESH_OK) {
        sort_supports(value, order, mask);
        status = merge_supports(ctx, value);
    }
    if (mask)
        mesh_api_free(ctx, mask, mask_bytes);
    if (order)
        mesh_api_free(ctx, order, index_bytes);
    return status;
}

MeshApiStatus mesh_symbolic_run_convert(MeshContext *ctx, const MeshBuiltinRoute *r,
                                        const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[2] = {&in[0]->meta, NULL};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_symbolic_probe(r, im, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    Symbolic *p = in[0]->data.native.payload;
    bool to_walsh = r->output == MESH_KIND_WALSH;
    MeshDomain d = meta.info.domain;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    MeshNum two = {0}, power = {0}, base = {0};
    s = mesh_symbolic_new(ctx, &meta, &v);
    if (s != MESH_OK)
        goto done;
    Symbolic *o = v->data.native.payload;
    o->n = p->n;
    o->words = p->words;
    o->capacity = meta.layout[MESH_SYMBOLIC_TERMS];
    o->domain = d;
    if (p->n)
        memcpy(mesh_symbolic_axes(o), mesh_symbolic_axes(p), p->n * sizeof(uint64_t));
    if (to_walsh && in[0]->meta.layout[MESH_SYMBOLIC_DEGREE]) {
        s = mesh_num_i64(ctx, d, 2, &two);
        if (s != MESH_OK)
            goto done;
    }
    for (size_t i = 0; i < p->terms; i++) {
        const uint64_t *support = mesh_symbolic_masks(p) + i * p->words;
        const size_t k = mesh_symbolic_weight(support, p->words);
        if (k >= sizeof(size_t) * CHAR_BIT) {
            s = MESH_BUDGET;
            goto done;
        }
        size_t positions[sizeof(size_t) * CHAR_BIT], position_count = 0;
        for (size_t j = 0; j < p->n; ++j)
            if ((support[j / 64] >> (j % 64)) & 1u)
                positions[position_count++] = j;
        const MeshNum *term = &mesh_symbolic_coeff(p)[i];
        if (to_walsh && k) {
            s = mesh_num_pow(ctx, d, &two, k, &power);
            if (s == MESH_OK)
                s = mesh_num_div(ctx, d, term, &power, &base);
            mesh_num_clear(ctx, &power);
            if (s != MESH_OK)
                goto done;
            term = &base;
        }
        const size_t count = (size_t)1 << k;
        if (count > o->capacity - o->terms) {
            s = MESH_INTERNAL;
            goto done;
        }
        for (size_t sub = 0; sub < count; ++sub) {
            uint64_t *dest = mesh_symbolic_masks(o) + o->terms * o->words;
            size_t selected = 0;
            for (size_t pos = 0; pos < position_count; ++pos)
                if ((sub >> pos) & 1u) {
                    const size_t j = positions[pos];
                    dest[j / 64] |= UINT64_C(1) << (j % 64);
                    ++selected;
                }
            MeshNum *candidate = &mesh_symbolic_coeff(o)[o->terms];
            if (to_walsh)
                s = selected & 1 ? mesh_num_neg(ctx, d, term, candidate)
                                 : mesh_num_copy(ctx, term, candidate);
            else {
                MeshNum signed_term = *term;
                if (selected & 1)
                    signed_term.numerator.sign = -signed_term.numerator.sign;
                s = mesh_num_shift(ctx, &signed_term, selected, candidate);
            }
            if (s != MESH_OK)
                goto done;
            ++o->terms;
        }
        mesh_num_clear(ctx, &base);
    }
    s = mesh_symbolic_canonicalize_candidates(ctx, o);
    if (s != MESH_OK)
        goto done;
    mesh_symbolic_finalize(v);
    *out = v;
    v = NULL;
done:
    mesh_num_clear(ctx, &two);
    mesh_num_clear(ctx, &power);
    mesh_num_clear(ctx, &base);
    if (v)
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_symbolic_run_cp(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                   const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[2] = {&in[0]->meta, NULL};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_symbolic_probe(r, im, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    Symbolic *p = in[0]->data.native.payload;
    size_t rank = meta.layout[MESH_PRODUCT_TERMS], sum = meta.layout[MESH_PRODUCT_STRIDE], count = rank * sum,
           fb = count * sizeof(MeshNum), ab = p->n * sizeof(uint64_t);
    MeshNum *f = NULL;
    uint64_t *arity = NULL;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    if (fb) {
        f = mesh_api_alloc_storage(ctx, fb, &s);
        if (s != MESH_OK)
            goto done;
        memset(f, 0, fb);
    }
    if (ab) {
        arity = mesh_api_alloc_storage(ctx, ab, &s);
        if (s != MESH_OK)
            goto done;
        for (size_t i = 0; i < p->n; i++)
            arity[i] = 2;
    }
    for (size_t i = 0; i < p->terms; i++) {
        if (!p->n) {
            s = mesh_num_copy(ctx, &mesh_symbolic_coeff(p)[i], &f[i]);
            if (s != MESH_OK)
                goto done;
            continue;
        }
        for (size_t j = 0; j < p->n; j++)
            for (size_t v = 0; v < 2; v++) {
                bool selected = (mesh_symbolic_masks(p)[i * p->words + j / 64] >> (j % 64)) & 1u;
                bool zero = selected && !v;
                MeshNum *cell = &f[i * sum + 2 * j + v];
                if (zero)
                    s = mesh_num_i64(ctx, p->domain, 0, cell);
                else if (!j)
                    s = mesh_num_copy(ctx, &mesh_symbolic_coeff(p)[i], cell);
                else
                    s = mesh_num_i64(ctx, p->domain, 1, cell);
                if (s != MESH_OK)
                    goto done;
            }
    }
    s = mesh_separated_cp_new(ctx, &meta, mesh_symbolic_axes(p), arity, f, out);
done:
    if (f) {
        for (size_t i = 0; i < count; i++)
            mesh_num_clear(ctx, &f[i]);
        mesh_api_free(ctx, f, fb);
    }
    if (arity)
        mesh_api_free(ctx, arity, ab);
    mesh_api_end_kernel(ctx);
    return s;
}
