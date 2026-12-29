/* S28 — low rank inverse updates. */
/* Solve (A₀ + UCVᵀ)x = f using the supplied solutions W = A₀⁻¹U and x₀ = A₀⁻¹f. Import checks
 * base nonsingularity and both residuals exactly, even for interval execution. The correction
 * system needs certified nonzero pivots. */
/* Base validation includes O(N³) work. A rank-r correction uses O(Nr²+r³) operations and O(Nr+r²)
 * additional coefficients. */

#include "specialists/linear/structured_numeric_module.h"

enum { MESH_WOODBURY_DIMENSION = 0, MESH_WOODBURY_RANK = 1, MESH_WOODBURY_CELLS = 3 };

static bool wood_count(size_t n, size_t r, size_t *count)
{
    size_t nn, nr, rr, t;
    return mesh_api_mul_size(n, n, &nn) && mesh_api_mul_size(n, r, &nr) && mesh_api_mul_size(r, r, &rr) &&
           mesh_api_mul_size(nr, 3, &nr) && mesh_api_mul_size(n, 2, &t) && mesh_api_add_size(nn, nr, &nn) &&
           mesh_api_add_size(nn, rr, &nn) && mesh_api_add_size(nn, t, count);
}

static MeshApiStatus wood_meta(size_t n, size_t r, size_t bits, MeshMetadata *meta)
{
    size_t count, bytes, heap;
    if (!wood_count(n, r, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
        !mesh_num_heap_bound(MESH_DOMAIN_Q, bits, count, &heap))
        return MESH_BUDGET;
    *meta = mesh_api_metadata(MESH_KIND_WOODBURY, bytes, 1, 1);
    meta->layout[MESH_WOODBURY_DIMENSION] = n;
    meta->layout[MESH_WOODBURY_RANK] = r;
    meta->layout[MESH_WOODBURY_CELLS] = count;
    meta->info.domain = MESH_DOMAIN_Q;
    meta->info.guarantee = MESH_PRECISION_EXACT;
    meta->info.coefficient_bits_upper = bits;
    meta->info.rank_upper = r;
    return mesh_api_add_size(meta->retained_bytes, heap, &meta->retained_bytes) ? MESH_OK : MESH_BUDGET;
}

MeshApiStatus mesh_structured_numeric_wood_import(MeshContext *ctx, const void *raw, size_t size,
                                                  MeshValue **out)
{
    if (size != sizeof(MeshWoodburyInput))
        return MESH_INVALID;
    const MeshWoodburyInput *p = raw;
    size_t n = p->dimension, r = p->rank;
    if (p->domain != MESH_DOMAIN_Q)
        return MESH_UNSUPPORTED;
    if (!n || !r || !p->a0 || !p->u || !p->v || !p->c || !p->f || !p->w || !p->x0)
        return MESH_INVALID;
    MeshMetadata meta;
    MeshApiStatus s = wood_meta(n, r, 0, &meta);
    if (s != MESH_OK)
        return s;
    MeshValue *value = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &value);
    if (s != MESH_OK)
        return s;
    MeshNum *a = value->data.native.payload;
    size_t counts[] = {n * n, n * r, n * r, r * r, n, n * r, n}, pos = 0, bits = 0, heap = 0;
    const MeshNumberInput *parts[] = {p->a0, p->u, p->v, p->c, p->f, p->w, p->x0};
    for (size_t i = 0; s == MESH_OK && i < 7; i++)
        for (size_t j = 0; s == MESH_OK && j < counts[i]; j++)
            s = mesh_num_import(ctx, MESH_DOMAIN_Q, &parts[i][j], &a[pos++]);
    MeshNum *u = a + n * n, *v = u + n * r, *c = v + n * r, *f = c + r * r, *w = f + n, *x = w + n * r;
    /* Residuals alone do not prove the base operator invertible. */
    size_t factor_count = 0, factor_bytes = 0;
    MeshNum *factor = NULL;
    if (s == MESH_OK && (!mesh_api_add_size(n * n, n, &factor_count) ||
                         !mesh_api_mul_size(factor_count, sizeof(MeshNum), &factor_bytes)))
        s = MESH_BUDGET;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, factor_bytes, (void **)&factor);
    if (s == MESH_OK) {
        memset(factor, 0, factor_bytes);
        for (size_t i = 0; s == MESH_OK && i < n * n; i++)
            s = mesh_num_copy(ctx, &a[i], &factor[i]);
        if (s == MESH_OK)
            s = mesh_structured_numeric_small_solve(ctx, MESH_DOMAIN_Q, factor, factor + n * n, n);
        for (size_t i = 0; i < factor_count; i++)
            mesh_num_clear(ctx, &factor[i]);
        mesh_api_free(ctx, factor, factor_bytes);
    }
    for (size_t i = 0; s == MESH_OK && i < n; i++)
        for (size_t j = 0; s == MESH_OK && j <= r; j++) {
            MeshNum sum = {0};
            for (size_t k = 0; s == MESH_OK && k < n; k++)
                s = mesh_structured_numeric_nacc(ctx, MESH_DOMAIN_Q, &sum, &a[i * n + k],
                                                 j == r ? &x[k] : &w[k * r + j], false);
            int cmp = 0;
            if (s == MESH_OK)
                s = mesh_num_compare(ctx, MESH_DOMAIN_Q, &sum, j == r ? &f[i] : &u[i * r + j], &cmp);
            if (s == MESH_OK && cmp)
                s = MESH_GUARANTEE;
            mesh_num_clear(ctx, &sum);
        }
    bool integral = true;
    for (size_t i = 0; s == MESH_OK && i < meta.layout[MESH_WOODBURY_CELLS]; i++) {
        size_t b = mesh_num_bits(MESH_DOMAIN_Q, &a[i]);
        if (b > bits)
            bits = b;
        integral &= !a[i].denominator.sign;
        if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&a[i]), &heap))
            s = MESH_BUDGET;
    }
    if (s == MESH_OK &&
        (!mesh_api_add_size(sizeof *value, value->data.native.bytes, &value->meta.retained_bytes) ||
         !mesh_api_add_size(value->meta.retained_bytes, heap, &value->meta.retained_bytes)))
        s = MESH_BUDGET;
    value->meta.info.coefficient_bits_upper = bits;
    value->meta.integer_entries = integral;
    if (s == MESH_OK)
        s = mesh_api_check_metadata(ctx, &value->meta);
    if (s == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return s;
}

static bool wood_bits(const MeshMetadata *base, const MeshMetadata *observer, size_t *result_bits,
                      size_t *kernel_bits)
{
    const size_t n = base->layout[MESH_WOODBURY_DIMENSION], r = base->layout[MESH_WOODBURY_RANK],
                 bits = base->info.coefficient_bits_upper;
    size_t nr, matrix_terms, matrix_bits, rhs_bits, x0_bits = bits, correction_bits = bits;
    if (!mesh_api_mul_size(n, r, &nr) || !mesh_api_add_size(nr, 1, &matrix_terms))
        return false;
    if (base->integer_entries) {
        /* Each entry of C(V^T W) or C(V^T x0) sums n*r triple
         * products. The diagonal of the correction adds one. */
        if (!mesh_api_mul_size(bits, 3, &matrix_bits))
            return false;
        rhs_bits = matrix_bits;
    } else {
        /* Lift I + C V^T W by D_C D_V D_W and C V^T x0 by
         * D_C D_V D_x using the products of all input denominators. */
        size_t rr, matrix_slots, rhs_slots;
        if (!mesh_api_mul_size(r, r, &rr) || !mesh_api_add_size(nr, nr, &matrix_slots) ||
            !mesh_api_add_size(matrix_slots, rr, &matrix_slots) || !mesh_api_add_size(nr, n, &rhs_slots) ||
            !mesh_api_add_size(rhs_slots, rr, &rhs_slots) ||
            !mesh_api_mul_size(matrix_slots, bits, &matrix_bits) ||
            !mesh_api_mul_size(rhs_slots, bits, &rhs_bits) || !mesh_api_mul_size(n, bits, &x0_bits) ||
            !mesh_api_mul_size(nr, bits, &correction_bits))
            return false;
    }
    size_t minor, rhs_minor, update_bits;
    /* The denominator D_x det(H) is common to the correction and to x0.
     * The factor D_W in the correction numerator also covers W itself. */
    if (!mesh_api_add_size(matrix_bits, mesh_api_ceil_log2(matrix_terms), &matrix_bits) ||
        !mesh_api_add_size(rhs_bits, mesh_api_ceil_log2(nr), &rhs_bits) ||
        !mesh_structured_numeric_small_system_bounds(r, matrix_bits, rhs_bits, &minor, &rhs_minor,
                                                     &update_bits) ||
        !mesh_api_add_size(x0_bits, minor, &x0_bits) ||
        !mesh_api_add_size(correction_bits, rhs_minor, &correction_bits) ||
        !mesh_api_add_size(x0_bits > correction_bits ? x0_bits : correction_bits, mesh_api_ceil_log2(r + 1),
                           result_bits))
        return false;
    if (observer) {
        size_t observation_bits;
        if (!mesh_api_mul_size(n, observer->info.coefficient_bits_upper, &observation_bits) ||
            !mesh_api_add_size(observation_bits, mesh_api_ceil_log2(n), &observation_bits) ||
            !mesh_api_add_size(*result_bits, observation_bits, result_bits))
            return false;
    }
    *kernel_bits = update_bits > *result_bits ? update_bits : *result_bits;
    return true;
}

MeshApiStatus mesh_structured_numeric_wood_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                                 const MeshRequest *req, MeshMetadata *out,
                                                 MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    size_t n = in[0]->layout[MESH_WOODBURY_DIMENSION], r = in[0]->layout[MESH_WOODBURY_RANK], bits = 64,
           result_bits = 64, dim, steps, units, mem, heap;
    bool observe = route->input_count == 2;
    MeshDomain d = in[0]->info.domain;
    if (observe && (in[1]->info.domain != d || in[1]->layout[MESH_VECTOR_LENGTH] != n))
        return MESH_INVALID;
    if (observe && route->output != (d == MESH_DOMAIN_INTERVAL ? MESH_KIND_INTERVAL : MESH_KIND_NUM_Q))
        return MESH_UNSUPPORTED;
    if (d == MESH_DOMAIN_Q && !wood_bits(in[0], observe ? in[1] : NULL, &result_bits, &bits))
        return MESH_BUDGET;
    MeshApiStatus s = observe ? MESH_OK : mesh_vector_metadata(d, n, result_bits, out);
    if (observe)
        *out = mesh_native_scalar_metadata(d, result_bits);
    if (s != MESH_OK)
        return s;
    if (!mesh_api_add_size(n, r, &dim) || !mesh_api_mul_size(dim, r, &steps) ||
        !mesh_api_mul_size(steps, r, &steps) || !mesh_api_mul_size(steps, 64, &steps) ||
        !mesh_api_add_size(steps, 256, &steps) || !mesh_num_bound(d, bits, &units, &mem) ||
        !mesh_api_mul_size(steps, units, &bound->work) || !mesh_api_mul_size(r, r, &dim) ||
        !mesh_api_mul_size(dim, 3, &dim) || !mesh_api_mul_size(r, 5, &heap) ||
        !mesh_api_add_size(dim, heap, &dim) || !mesh_api_add_size(n, 32, &heap) ||
        !mesh_api_add_size(dim, heap, &dim) || !mesh_num_heap_bound(d, bits, dim, &heap) ||
        !mesh_api_mul_size(dim, sizeof(MeshNum), &dim) || !mesh_api_add_size(dim, heap, &dim) ||
        !mesh_api_mul_size(mem, 32, &mem) || !mesh_api_add_size(dim, mem, &dim) ||
        !mesh_api_add_size(dim, out->retained_bytes, &bound->live_bytes))
        return MESH_BUDGET;
    return MESH_OK;
}

MeshApiStatus mesh_structured_numeric_wood_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                               const MeshValue *const *in, const MeshRequest *req,
                                               MeshValue **out)
{
    const MeshMetadata *inputs[] = {&in[0]->meta, route->input_count > 1 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_structured_numeric_wood_probe(route, inputs, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    size_t n = in[0]->meta.layout[MESH_WOODBURY_DIMENSION], r = in[0]->meta.layout[MESH_WOODBURY_RANK];
    MeshDomain d = in[0]->meta.info.domain;
    const MeshNum *a = in[0]->data.native.payload, *u = a + n * n, *v = u + n * r, *c = v + n * r,
                  *f = c + r * r, *w = f + n, *x0 = w + n * r;
    size_t count = 2 * r * r + 2 * r + n, bytes = count * sizeof(MeshNum);
    MeshNum *tmp = NULL;
    s = mesh_api_alloc(ctx, bytes, (void **)&tmp);
    if (s == MESH_OK) {
        memset(tmp, 0, bytes);
        MeshNum *vw = tmp, *mat = vw + r * r, *g = mat + r * r, *rhs = g + r, *x = rhs + r;
        for (size_t i = 0; s == MESH_OK && i < r; i++) {
            for (size_t j = 0; s == MESH_OK && j < r; j++)
                for (size_t k = 0; s == MESH_OK && k < n; k++)
                    s = mesh_structured_numeric_nacc(ctx, d, &vw[i * r + j], &v[k * r + i], &w[k * r + j],
                                                     false);
            for (size_t k = 0; s == MESH_OK && k < n; k++)
                s = mesh_structured_numeric_nacc(ctx, d, &g[i], &v[k * r + i], &x0[k], false);
        }
        for (size_t i = 0; s == MESH_OK && i < r; i++) {
            for (size_t j = 0; s == MESH_OK && j < r; j++) {
                for (size_t k = 0; s == MESH_OK && k < r; k++)
                    s = mesh_structured_numeric_nacc(ctx, d, &mat[i * r + j], &c[i * r + k], &vw[k * r + j],
                                                     false);
                if (s == MESH_OK && i == j) {
                    MeshNum one = {0}, next = {0};
                    s = mesh_num_i64(ctx, d, 1, &one);
                    if (s == MESH_OK)
                        s = mesh_num_add(ctx, d, &mat[i * r + j], &one, &next);
                    mesh_num_clear(ctx, &one);
                    if (s == MESH_OK) {
                        mesh_num_clear(ctx, &mat[i * r + j]);
                        mat[i * r + j] = next;
                    } else
                        mesh_num_clear(ctx, &next);
                }
            }
            for (size_t k = 0; s == MESH_OK && k < r; k++)
                s = mesh_structured_numeric_nacc(ctx, d, &rhs[i], &c[i * r + k], &g[k], false);
        }
        if (s == MESH_OK)
            s = mesh_structured_numeric_small_solve(ctx, d, mat, rhs, r);
        for (size_t i = 0; s == MESH_OK && i < n; i++) {
            s = mesh_num_copy(ctx, &x0[i], &x[i]);
            for (size_t j = 0; s == MESH_OK && j < r; j++)
                s = mesh_structured_numeric_nacc(ctx, d, &x[i], &w[i * r + j], &rhs[j], true);
        }
        if (s == MESH_OK && route->input_count == 2) {
            size_t len;
            const uint64_t *ids;
            const MeshNum *obs;
            MeshNum total = {0};
            s = mesh_vector_view(in[1], &len, &ids, &obs);
            for (size_t i = 0; s == MESH_OK && i < n; i++) {
                if (ids[i] != i)
                    s = MESH_INVALID;
                else
                    s = mesh_structured_numeric_nacc(ctx, d, &total, &obs[i], &x[i], false);
            }
            if (s == MESH_OK)
                s = mesh_native_number(ctx, d, &total, out);
            mesh_num_clear(ctx, &total);
        } else if (s == MESH_OK) {
            MeshValue *result = NULL;
            uint64_t *ids = NULL;
            MeshNum *entries = NULL;
            s = mesh_vector_new(ctx, &meta, &result, &ids, &entries);
            size_t actualbits = 0, heap = 0;
            for (size_t i = 0; s == MESH_OK && i < n; i++) {
                ids[i] = i;
                s = mesh_num_copy(ctx, &x[i], &entries[i]);
                size_t b = mesh_num_bits(d, &entries[i]);
                if (b > actualbits)
                    actualbits = b;
                if (s == MESH_OK && !mesh_api_add_size(heap, mesh_num_heap_bytes(&entries[i]), &heap))
                    s = MESH_BUDGET;
            }
            if (s == MESH_OK &&
                (!mesh_api_add_size(sizeof *result, result->data.native.bytes,
                                    &result->meta.retained_bytes) ||
                 !mesh_api_add_size(result->meta.retained_bytes, heap, &result->meta.retained_bytes)))
                s = MESH_BUDGET;
            if (s == MESH_OK) {
                result->meta.info.coefficient_bits_upper = actualbits;
                *out = result;
            } else if (result)
                mesh_value_release(result);
        }
        for (size_t i = 0; i < count; i++)
            mesh_num_clear(ctx, &tmp[i]);
        mesh_api_free(ctx, tmp, bytes);
    }
    mesh_api_end_kernel(ctx);
    return s;
}
