/* S23 — sparse boolean polynomials. */
/* Represent a Boolean function by square-free monomials. Differentiation uses its multilinear
 * extension. Use increasing axis IDs and strictly sorted packed supports with zero padding and
 * nonzero coefficients. Expectation and integration use integer or rational inputs. */
/* For s terms on n axes, masks use s ceil(n/64) words. A product with t terms produces up to st
 * candidates before sorting and merging. */

#include "specialists/algebra/symbolic_module.h"

MeshApiStatus mesh_symbolic_run_poly(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                     const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[2] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_symbolic_probe(r, im, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    Symbolic *a = in[0]->data.native.payload,
             *other = r->input_count == 2 ? in[1]->data.native.payload : NULL;
    if (other && a->n && memcmp(mesh_symbolic_axes(a), mesh_symbolic_axes(other), a->n * sizeof(uint64_t)))
        return MESH_INVALID;
    bool partial = !strcmp(r->operation_id, "calculus.partial"),
         mult = !strcmp(r->operation_id, "function.multiply");
    size_t axis_index = 0;
    if (partial) {
        uint64_t id = mesh_native_attr(req, "axis", MESH_ATTR_U64)->as.u64;
        while (axis_index < a->n && mesh_symbolic_axes(a)[axis_index] != id)
            axis_index++;
        if (axis_index == a->n)
            return MESH_INVALID;
    }
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    uint64_t *mask = NULL;
    const size_t mask_bytes = a->words * sizeof(uint64_t);
    s = mesh_symbolic_new(ctx, &meta, &v);
    if (s != MESH_OK)
        goto done;
    Symbolic *p = v->data.native.payload;
    p->n = a->n;
    p->words = a->words;
    p->capacity = meta.layout[MESH_SYMBOLIC_TERMS];
    p->domain = a->domain;
    if (a->n)
        memcpy(mesh_symbolic_axes(p), mesh_symbolic_axes(a), a->n * sizeof(uint64_t));
    if (mult) {
        if (!other || (a->terms && other->terms > p->capacity / a->terms)) {
            s = MESH_INTERNAL;
            goto done;
        }
        const bool walsh = in[0]->meta.kind == MESH_KIND_WALSH;
        for (size_t i = 0; i < a->terms; ++i) {
            for (size_t j = 0; j < other->terms; ++j) {
                for (size_t k = 0; k < p->words; ++k) {
                    const uint64_t left = mesh_symbolic_masks(a)[i * p->words + k],
                                   right = mesh_symbolic_masks(other)[j * p->words + k];
                    mesh_symbolic_masks(p)[p->terms * p->words + k] = walsh ? left ^ right : left | right;
                }
                s = mesh_num_mul(ctx, p->domain, &mesh_symbolic_coeff(a)[i], &mesh_symbolic_coeff(other)[j],
                                 &mesh_symbolic_coeff(p)[p->terms]);
                if (s != MESH_OK)
                    goto done;
                ++p->terms;
            }
        }
        s = mesh_symbolic_canonicalize_candidates(ctx, p);
        if (s != MESH_OK)
            goto done;
    } else {
        if (mask_bytes) {
            s = mesh_api_alloc(ctx, mask_bytes, (void **)&mask);
            if (s != MESH_OK)
                goto done;
        }
        for (size_t i = 0; i < a->terms; ++i) {
            const uint64_t *support = mesh_symbolic_masks(a) + i * a->words;
            if (partial && !(support[axis_index / 64] & (UINT64_C(1) << (axis_index % 64))))
                continue;
            if (mask_bytes)
                memcpy(mask, support, mask_bytes);
            if (partial)
                mask[axis_index / 64] &= ~(UINT64_C(1) << (axis_index % 64));
            s = mesh_symbolic_insert(ctx, p, mask, &mesh_symbolic_coeff(a)[i]);
            if (s != MESH_OK)
                goto done;
        }
        if (other)
            for (size_t i = 0; i < other->terms; ++i) {
                s = mesh_symbolic_insert(ctx, p, mesh_symbolic_masks(other) + i * other->words,
                                         &mesh_symbolic_coeff(other)[i]);
                if (s != MESH_OK)
                    goto done;
            }
    }
    mesh_symbolic_finalize(v);
    *out = v;
    v = NULL;
done:
    if (mask)
        mesh_api_free(ctx, mask, mask_bytes);
    if (v)
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_symbolic_bernoulli_term(MeshContext *ctx, size_t axes, const uint64_t *support,
                                           const MeshNum *coefficient, const uint64_t *numerators,
                                           const uint64_t *denominators, MeshNum *out)
{
    MeshNum product = {0};
    MeshApiStatus status = mesh_num_copy(ctx, coefficient, &product);
    for (size_t i = 0; status == MESH_OK && i < axes; ++i) {
        if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 5)) != MESH_OK)
            break;
        if (!((support[i / 64] >> (i % 64)) & 1u))
            continue;
        MeshNum num = {0}, den = {0}, probability = {0}, next = {0};
        status = mesh_num_u64(ctx, MESH_DOMAIN_Q, numerators[i], &num);
        if (status == MESH_OK)
            status = mesh_num_u64(ctx, MESH_DOMAIN_Q, denominators[i], &den);
        if (status == MESH_OK)
            status = mesh_num_div(ctx, MESH_DOMAIN_Q, &num, &den, &probability);
        if (status == MESH_OK)
            status = mesh_num_mul(ctx, MESH_DOMAIN_Q, &product, &probability, &next);
        mesh_num_clear(ctx, &num);
        mesh_num_clear(ctx, &den);
        mesh_num_clear(ctx, &probability);
        mesh_num_clear(ctx, &product);
        product = next;
    }
    if (status == MESH_OK)
        *out = product;
    else
        mesh_num_clear(ctx, &product);
    return status;
}

MeshApiStatus mesh_symbolic_run_expectation(MeshContext *ctx, const MeshBuiltinRoute *r,
                                            const MeshValue *const *in, const MeshRequest *req,
                                            MeshValue **out)
{
    const MeshMetadata *im[2] = {&in[0]->meta, NULL};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_symbolic_probe(r, im, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    Symbolic *p = in[0]->data.native.payload;
    const uint64_t *ns = mesh_native_attr(req, "numerators", MESH_ATTR_U64_LIST)->as.u64_list.data,
                   *ds = mesh_native_attr(req, "denominators", MESH_ATTR_U64_LIST)->as.u64_list.data;
    for (size_t i = 0; i < p->n; i++)
        if (!ds[i] || ns[i] > ds[i])
            return MESH_INVALID;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshNum total = {0};
    for (size_t i = 0; s == MESH_OK && i < p->terms; ++i) {
        MeshNum term = {0}, sum = {0};
        const uint64_t *support = p->words ? mesh_symbolic_masks(p) + i * p->words : NULL;
        s = mesh_symbolic_bernoulli_term(ctx, p->n, support, &mesh_symbolic_coeff(p)[i], ns, ds, &term);
        if (s == MESH_OK)
            s = mesh_num_add(ctx, MESH_DOMAIN_Q, &total, &term, &sum);
        mesh_num_clear(ctx, &term);
        mesh_num_clear(ctx, &total);
        total = sum;
    }
    if (s == MESH_OK)
        s = mesh_native_number(ctx, MESH_DOMAIN_Q, &total, out);
    mesh_num_clear(ctx, &total);
    mesh_api_end_kernel(ctx);
    return s;
}

/* Signed numerators use zigzag encoding: 0,1,2,3 map to 0,-1,1,-2. */
static MeshApiStatus rational_endpoint(MeshContext *ctx, uint64_t raw, uint64_t d, MeshNum *out)
{
    MeshNum n = {0}, neg = {0}, den = {0};
    MeshApiStatus s = mesh_num_u64(ctx, MESH_DOMAIN_Q, (raw >> 1) + (raw & 1), &n);
    if (s != MESH_OK)
        goto done;
    if (raw & 1) {
        s = mesh_num_neg(ctx, MESH_DOMAIN_Q, &n, &neg);
        if (s != MESH_OK)
            goto done;
        mesh_num_clear(ctx, &n);
        n = neg;
        memset(&neg, 0, sizeof neg);
    }
    s = mesh_num_u64(ctx, MESH_DOMAIN_Q, d, &den);
    if (s == MESH_OK)
        s = mesh_num_div(ctx, MESH_DOMAIN_Q, &n, &den, out);
done:
    mesh_num_clear(ctx, &n);
    mesh_num_clear(ctx, &neg);
    mesh_num_clear(ctx, &den);
    return s;
}

MeshApiStatus mesh_symbolic_run_integral(MeshContext *ctx, const MeshBuiltinRoute *r,
                                         const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[2] = {&in[0]->meta, NULL};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_api_v2(ctx)
                          ? mesh_symbolic_integral_bound(ctx, false, im, req, &meta, &b)
                          : mesh_symbolic_probe(r, im, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    Symbolic *p = in[0]->data.native.payload;
    const char *keys[] = {"lower_numerators", "lower_denominators", "upper_numerators", "upper_denominators"};
    const uint64_t *v[4];
    for (size_t k = 0; k < 4; k++)
        v[k] = mesh_native_attr(req, keys[k], MESH_ATTR_U64_LIST)->as.u64_list.data;
    if (!mesh_api_v2(ctx))
        for (size_t j = 0; j < p->n; j++)
            if (!v[1][j] || !v[3][j])
                return MESH_INVALID;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshNum total = {0}, term = {0}, lo = {0}, hi = {0}, a = {0}, bnum = {0}, factor = {0}, two = {0},
            tmp = {0};
    int order;
    s = mesh_num_i64(ctx, MESH_DOMAIN_Q, 0, &total);
    if (s != MESH_OK)
        goto done;
    s = mesh_num_i64(ctx, MESH_DOMAIN_Q, 2, &two);
    if (s != MESH_OK)
        goto done;
    for (size_t j = 0; j < p->n; j++) {
        s = rational_endpoint(ctx, v[0][j], v[1][j], &lo);
        if (s != MESH_OK)
            goto done;
        s = rational_endpoint(ctx, v[2][j], v[3][j], &hi);
        if (s != MESH_OK)
            goto done;
        s = mesh_num_compare(ctx, MESH_DOMAIN_Q, &lo, &hi, &order);
        mesh_num_clear(ctx, &lo);
        mesh_num_clear(ctx, &hi);
        if (s != MESH_OK)
            goto done;
        if (order > 0) {
            s = MESH_INVALID;
            goto done;
        }
    }
    for (size_t i = 0; i < p->terms; i++) {
        s = mesh_num_copy(ctx, &mesh_symbolic_coeff(p)[i], &term);
        if (s != MESH_OK)
            goto done;
        for (size_t j = 0; j < p->n; j++) {
            s = rational_endpoint(ctx, v[0][j], v[1][j], &lo);
            if (s != MESH_OK)
                goto done;
            s = rational_endpoint(ctx, v[2][j], v[3][j], &hi);
            if (s != MESH_OK)
                goto done;
            s = mesh_num_compare(ctx, MESH_DOMAIN_Q, &lo, &hi, &order);
            if (s != MESH_OK)
                goto done;
            if (order > 0) {
                s = MESH_INVALID;
                goto done;
            }
            bool member = (mesh_symbolic_masks(p)[i * p->words + j / 64] >> (j % 64)) & 1u;
            if (member) {
                s = mesh_num_mul(ctx, MESH_DOMAIN_Q, &lo, &lo, &a);
                if (s != MESH_OK)
                    goto done;
                s = mesh_num_mul(ctx, MESH_DOMAIN_Q, &hi, &hi, &bnum);
                if (s != MESH_OK)
                    goto done;
                s = mesh_num_sub(ctx, MESH_DOMAIN_Q, &bnum, &a, &tmp);
                if (s != MESH_OK)
                    goto done;
                s = mesh_num_div(ctx, MESH_DOMAIN_Q, &tmp, &two, &factor);
                mesh_num_clear(ctx, &tmp);
                if (s != MESH_OK)
                    goto done;
            } else {
                s = mesh_num_sub(ctx, MESH_DOMAIN_Q, &hi, &lo, &factor);
                if (s != MESH_OK)
                    goto done;
            }
            s = mesh_num_mul(ctx, MESH_DOMAIN_Q, &term, &factor, &tmp);
            if (s != MESH_OK)
                goto done;
            mesh_num_clear(ctx, &term);
            term = tmp;
            memset(&tmp, 0, sizeof tmp);
            mesh_num_clear(ctx, &lo);
            mesh_num_clear(ctx, &hi);
            mesh_num_clear(ctx, &a);
            mesh_num_clear(ctx, &bnum);
            mesh_num_clear(ctx, &factor);
        }
        s = mesh_num_add(ctx, MESH_DOMAIN_Q, &total, &term, &tmp);
        if (s != MESH_OK)
            goto done;
        mesh_num_clear(ctx, &total);
        total = tmp;
        memset(&tmp, 0, sizeof tmp);
        mesh_num_clear(ctx, &term);
    }
    s = mesh_native_number(ctx, MESH_DOMAIN_Q, &total, out);
done:
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &term);
    mesh_num_clear(ctx, &lo);
    mesh_num_clear(ctx, &hi);
    mesh_num_clear(ctx, &a);
    mesh_num_clear(ctx, &bnum);
    mesh_num_clear(ctx, &factor);
    mesh_num_clear(ctx, &two);
    mesh_num_clear(ctx, &tmp);
    mesh_api_end_kernel(ctx);
    return s;
}
