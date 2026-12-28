#ifndef MESH_INTERNAL_ALGEBRA_JET_H
#define MESH_INTERNAL_ALGEBRA_JET_H
#include "specialists/algebra/dense_poly.h"
#include "specialists/process/moments.h"

static inline MeshApiStatus jet_count(MeshContext *ctx, size_t d, size_t order, size_t *out)
{
    if (!mesh_api_v2(ctx)) {
        *out = mesh_multi_index_count(d, order);
        return MESH_OK;
    }
    POLY_TRY(poly_visit(ctx, 3));
    const size_t n = moment_add(d, order), m = d < order ? d : order;
    size_t result = 1;
    if (n == SIZE_MAX) {
        *out = SIZE_MAX;
        return MESH_OK;
    }
    for (size_t j = 1; j <= m; ++j) {
        POLY_TRY(poly_visit(ctx, 3));
        const size_t factor = n - m + j;
        size_t a = factor, b = j;
        while (b) {
            POLY_TRY(poly_visit(ctx, 2)); /* visit and one-word remainder */
            const size_t remainder = a % b;
            a = b;
            b = remainder;
        }
        POLY_TRY(poly_visit(ctx, 5)); /* three divisions, checked product and limit test */
        result = moment_mul(result / (j / a), factor / a);
        if (result == SIZE_MAX)
            break;
    }
    *out = result;
    return MESH_OK;
}

static inline MeshApiStatus jet_rank(MeshContext *ctx, const uint64_t *alpha, size_t d, size_t *out)
{
    if (!mesh_api_v2(ctx)) {
        *out = mesh_multi_index_rank(alpha, d);
        return MESH_OK;
    }
    size_t suffix = 0, index = 0;
    for (size_t i = d; i;) {
        POLY_TRY(poly_visit(ctx, 3));
        suffix += alpha[--i];
        if (suffix) {
            size_t before;
            POLY_TRY(poly_visit(ctx, 2));
            POLY_TRY(jet_count(ctx, d - i, suffix - 1, &before));
            POLY_TRY(poly_visit(ctx, 1));
            index += before;
        }
    }
    *out = index;
    return MESH_OK;
}

static inline MeshApiStatus jet_next(MeshContext *ctx, uint64_t *alpha, size_t d)
{
    if (!mesh_api_v2(ctx)) {
        mesh_multi_index_next(alpha, d);
        return MESH_OK;
    }
    size_t i = d - 1;
    while (i) {
        POLY_TRY(poly_visit(ctx, 2));
        if (alpha[i - 1])
            break;
        --i;
    }
    POLY_TRY(poly_visit(ctx, 2));
    const uint64_t tail = alpha[d - 1];
    alpha[d - 1] = 0;
    if (i)
        --alpha[i - 1];
    alpha[i] = tail + 1;
    return MESH_OK;
}

/* Sum a[beta] b[alpha-beta]. In reciprocal mode b aliases dst. Omitting
 * beta = 0 makes this triangular, so b is read only at smaller degrees. */
static inline MeshApiStatus jet_convolution(MeshContext *ctx, size_t d, size_t n, uint64_t *basis,
                                 const MeshNum *a, const MeshNum *b, MeshNum *dst, bool inverse, bool metered)
{
    MeshContext *meter = metered ? ctx : NULL;
    MeshApiStatus s = MESH_OK;
    uint64_t *delta = basis + d * n;
    for (size_t i = 0; i < n && s == MESH_OK; ++i) {
        s = poly_visit(meter, 1);
        if (s != MESH_OK)
            break;
        const uint64_t *alpha = basis + d * i;
        MeshNum sum = {0};
        for (size_t j = inverse ? 1 : 0; j <= i && s == MESH_OK; ++j) {
            s = poly_visit(meter, 2);
            if (s != MESH_OK)
                break;
            if (!a[j].numerator.sign)
                continue;
            const uint64_t *beta = basis + d * j;
            size_t k = 0;
            for (; k < d; ++k) {
                s = poly_visit(meter, 2);
                if (s != MESH_OK || beta[k] > alpha[k])
                    break;
                s = poly_visit(meter, 1);
                if (s != MESH_OK)
                    break;
                delta[k] = alpha[k] - beta[k];
            }
            if (s == MESH_OK && k == d) {
                size_t rank;
                s = jet_rank(meter, delta, d, &rank);
                if (s == MESH_OK)
                    s = poly_visit(meter, 2); /* accumulation's zero tests */
                if (s == MESH_OK)
                    s = moment_accumulate(ctx, &sum, a + j, b + rank);
            }
        }
        if (s == MESH_OK && inverse)
            s = poly_visit(meter, 1);
        if (s != MESH_OK) {
            mesh_num_clear(ctx, &sum);
        } else if (inverse) {
            sum.numerator.sign = -sum.numerator.sign;
            if (i == 0)
                s = mesh_num_u64(ctx, MESH_DOMAIN_Q, 1, &sum);
            if (s == MESH_OK)
                s = mesh_num_div(ctx, MESH_DOMAIN_Q, &sum, a, dst + i);
            mesh_num_clear(ctx, &sum);
        } else
            dst[i] = sum;
    }
    return s;
}

static inline MeshApiStatus convolution(MeshContext *ctx, size_t d, size_t n, uint64_t *basis,
                                         const MeshNum *a, const MeshNum *b, MeshNum *dst, bool inverse)
{
    return jet_convolution(ctx, d, n, basis, a, b, dst, inverse, false);
}

#endif
