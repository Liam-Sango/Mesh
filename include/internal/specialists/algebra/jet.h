#ifndef MESH_INTERNAL_ALGEBRA_JET_H
#define MESH_INTERNAL_ALGEBRA_JET_H
#include "specialists/process/moments.h"

/* Sum a[beta] b[alpha-beta]. In reciprocal mode b aliases dst. Omitting
 * beta = 0 makes this triangular, so b is read only at smaller degrees. */
static MeshApiStatus convolution(MeshContext *ctx, size_t d, size_t n, uint64_t *basis,
                                 const MeshNum *a, const MeshNum *b, MeshNum *dst, bool inverse)
{
    MeshApiStatus s = MESH_OK;
    uint64_t *delta = basis + d * n;
    for (size_t i = 0; i < n && s == MESH_OK; ++i) {
        const uint64_t *alpha = basis + d * i;
        MeshNum sum = {0};
        for (size_t j = inverse ? 1 : 0; j <= i && s == MESH_OK; ++j) {
            if (!a[j].numerator.sign)
                continue;
            const uint64_t *beta = basis + d * j;
            size_t k = 0;
            for (; k < d && beta[k] <= alpha[k]; ++k)
                delta[k] = alpha[k] - beta[k];
            if (k == d)
                s = moment_accumulate(ctx, &sum, a + j, b + mesh_multi_index_rank(delta, d));
        }
        if (inverse) {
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

#endif
