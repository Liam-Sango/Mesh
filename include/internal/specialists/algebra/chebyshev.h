#ifndef MESH_ALGEBRA_CHEBYSHEV_H
#define MESH_ALGEBRA_CHEBYSHEV_H

#include "specialists/linear/dense_q.h"

/* Both routes borrow a header [a,b,A,r] and n pairs [center,error].
 * A=r=0 identifies an exact polynomial. Otherwise A r^k specifies the
 * entire series, independently of the submitted approximation. */
enum { CHEB_LEFT, CHEB_RIGHT, CHEB_SCALE, CHEB_RATIO, CHEB_HEADER };

MeshApiStatus mesh_chebyshev_radius(MeshContext *, const MeshNum *header,
                                     const MeshNum *pairs, size_t n, MeshNum *radius);
MeshApiStatus mesh_chebyshev_bound(const MeshMetadata *const *, size_t factors, size_t n,
                                   MeshMetadata *, MeshApiBound *);

static inline MeshApiStatus cheb_add(MeshContext *ctx, MeshNum *sum, const MeshNum *term)
{
    MeshNum next = {0};
    MeshApiStatus s = mesh_num_add(ctx, MESH_DOMAIN_Q, sum, term, &next);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, sum);
        *sum = next;
    }
    return s;
}

static inline MeshApiStatus cheb_enclose(MeshContext *ctx, const MeshNum *center,
                                         const MeshNum *radius, MeshNum *ends)
{
    MeshApiStatus s = mesh_num_sub(ctx, MESH_DOMAIN_Q, center, radius, ends);
    return s == MESH_OK ? mesh_num_add(ctx, MESH_DOMAIN_Q, center, radius, ends + 1) : s;
}

#endif
