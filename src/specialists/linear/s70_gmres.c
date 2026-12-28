/* S70. Restarted rational GMRES by orthogonalizing the image of each
 * Krylov direction, carrying the same column operations on its preimage.
 * This avoids square roots and normal equations. S74 verifies the result. */
#include "specialists/linear/krylov.h"
#include "specialists/linear/inverse.h"

MeshApiStatus mesh_gmres_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                               const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    const size_t n = in[0]->layout[INVERSE_N], nnz = in[0]->layout[INVERSE_A_NNZ];
    const MeshAttr *restart = mesh_native_attr(req, "restart", MESH_ATTR_U64);
    const MeshAttr *cycles = mesh_native_attr(req, "cycles", MESH_ATTR_U64);
    const MeshAttr *again = mesh_native_attr(req, "reorthogonalize", MESH_ATTR_U64);
    const MeshAttr *cap = mesh_native_attr(req, "bits", MESH_ATTR_U64);
    if (!restart || !restart->as.u64 || restart->as.u64 > n || !cycles || !cycles->as.u64 ||
        cycles->as.u64 > SIZE_MAX || !again || again->as.u64 > 1 || req->attr_count != (cap ? 4u : 3u) ||
        (cap && (!cap->as.u64 || cap->as.u64 > SIZE_MAX)))
        return MESH_INVALID;
    const size_t bits = cap ? (size_t)cap->as.u64 : 64, m = (size_t)restart->as.u64;
    KRYLOV_TRY(mesh_inverse_bound(in[0], in[1], bits, out, bound));
    /* x, r, two bases, squared norms and one projection coefficient.
     * Each orthogonalization uses a dot, division and two vector updates.
     * Each step also needs a sparse product, a direction copy, two dots
     * and the solution/residual updates. Refresh b-Ax on every restart. */
    size_t vectors = 2, cells = 1, proj = 1, pairs, step = 1, cycle = 0, ops;
    if (!mesh_matrix_matrix_add_work(m, 2, &vectors) ||
        !mesh_matrix_matrix_add_work(n, vectors, &cells) || !mesh_api_add_size(cells, m, &cells) ||
        !mesh_matrix_matrix_add_work(n, 6, &proj) || !mesh_api_mul_size(m, m - 1, &pairs) ||
        !mesh_matrix_matrix_add_work(nnz, 2, &step) || !mesh_matrix_matrix_add_work(n, 9, &step) ||
        !mesh_matrix_matrix_add_work(nnz, 2, &cycle) || !mesh_api_add_size(cycle, n, &cycle) ||
        !mesh_matrix_matrix_add_work(m, step, &cycle) ||
        !mesh_matrix_matrix_add_work(again->as.u64 ? pairs : pairs / 2, proj, &cycle) ||
        !mesh_api_mul_size(cycle, (size_t)cycles->as.u64, &ops))
        return MESH_RANGE;
    return mesh_krylov_bound(bits, cells, ops, 0, bound);
}

static MeshApiStatus gmres(MeshKrylov *k, size_t m, size_t cycles, size_t passes)
{
    const size_t n = k->n;
    MeshNum *x = k->cells, *r = x + n, *p = r + n, *w = p + m * n;
    MeshNum *norm = w + m * n, *alpha = norm + m;
    for (size_t cycle = 0; cycle < cycles; ++cycle) {
        KRYLOV_TRY(mesh_krylov_apply(k, r, x, true));
        for (size_t j = 0; j < m; ++j) {
            if (mesh_krylov_zero(k, r))
                return MESH_OK;
            /* A p[j-1] has a nonzero leading A^j r0 coefficient even
             * after a stagnant step. Using the updated residual instead
             * could collapse the Krylov space prematurely. */
            MeshNum *dir = p + j * n, *image = w + j * n;
            const MeshNum *seed = j ? image - n : r;
            for (size_t i = 0; i < n; ++i)
                KRYLOV_TRY(mesh_krylov_set(k, dir + i, seed + i));
            KRYLOV_TRY(mesh_krylov_apply(k, image, dir, false));
            for (size_t pass = 0; pass < passes; ++pass) {
                for (size_t i = 0; i < j; ++i) {
                    KRYLOV_TRY(mesh_krylov_dot(k, alpha, image, w + i * n));
                    KRYLOV_TRY(mesh_krylov_op(k, alpha, mesh_num_div, alpha, norm + i));
                    KRYLOV_TRY(mesh_krylov_update(k, image, image, alpha, w + i * n, true));
                    KRYLOV_TRY(mesh_krylov_update(k, dir, dir, alpha, p + i * n, true));
                }
            }
            KRYLOV_TRY(mesh_krylov_dot(k, norm + j, image, image));
            if (mesh_num_is_zero(MESH_DOMAIN_Q, norm + j))
                return MESH_GUARANTEE;
            /* Orthogonality makes this projection minimize ||b-Ax||_2
             * over the entire current affine Krylov space. */
            KRYLOV_TRY(mesh_krylov_dot(k, alpha, r, image));
            KRYLOV_TRY(mesh_krylov_op(k, alpha, mesh_num_div, alpha, norm + j));
            KRYLOV_TRY(mesh_krylov_update(k, x, x, alpha, dir, false));
            KRYLOV_TRY(mesh_krylov_update(k, r, r, alpha, image, true));
        }
    }
    return MESH_OK;
}

MeshApiStatus mesh_gmres_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                             const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, &in[1]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    KRYLOV_TRY(mesh_gmres_probe(route, im, req, &meta, &bound));
    KRYLOV_TRY(mesh_api_admit(ctx, bound.work, bound.live_bytes));
    KRYLOV_TRY(mesh_api_begin_kernel(ctx, bound.work));
    const MeshInverse *pair = in[0]->data.native.payload;
    const size_t n = im[0]->layout[INVERSE_N];
    const size_t m = (size_t)mesh_native_attr(req, "restart", MESH_ATTR_U64)->as.u64;
    const size_t cycles = (size_t)mesh_native_attr(req, "cycles", MESH_ATTR_U64)->as.u64;
    const size_t passes = 1 + (size_t)mesh_native_attr(req, "reorthogonalize", MESH_ATTR_U64)->as.u64;
    MeshKrylov k;
    MeshApiStatus s = mesh_krylov_open(&k, ctx, pair->a, in[1], req, (2 * m + 2) * n + m + 1);
    if (s == MESH_OK)
        s = gmres(&k, m, cycles, passes);
    if (s == MESH_OK)
        s = mesh_inverse_verify(ctx, in[0], in[1], k.cells, &meta, out);
    mesh_krylov_close(&k);
    mesh_api_end_kernel(ctx);
    return s;
}
