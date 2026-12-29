/* S50 — structured least squares. */
/* For X = UVᵀ, minimize ‖Xw−y‖² + λ‖w‖² using a reduced system in the r factor columns. The
 * penalty must be strictly positive. Interval elimination requires certified nonzero pivots. */
/* With N rows and M columns, solving takes O((N+M)r²+r³) arithmetic and O((N+M)r+r²)
 * coefficients. */

#include "specialists/linear/structured_numeric_module.h"

enum { MESH_DESIGN_ROWS = 0, MESH_DESIGN_COLUMNS = 1, MESH_DESIGN_RANK = 2, MESH_DESIGN_CELLS = 3 };

static bool ridge_count(size_t n, size_t m, size_t r, size_t *count)
{
    size_t a, b;
    return mesh_api_mul_size(n, r, &a) && mesh_api_mul_size(m, r, &b) && mesh_api_add_size(a, b, &a) &&
           mesh_api_add_size(a, n, &a) && mesh_api_add_size(a, 1, count);
}

static MeshApiStatus ridge_meta(MeshDomain d, size_t n, size_t m, size_t r, size_t bits, MeshMetadata *meta)
{
    size_t count, bytes, heap;
    if (!ridge_count(n, m, r, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
        !mesh_num_heap_bound(d, bits, count, &heap))
        return MESH_BUDGET;
    *meta = mesh_api_metadata(MESH_KIND_DESIGN_LOW_RANK, bytes, 1, 1);
    meta->layout[MESH_DESIGN_ROWS] = n;
    meta->layout[MESH_DESIGN_COLUMNS] = m;
    meta->layout[MESH_DESIGN_RANK] = r;
    meta->layout[MESH_DESIGN_CELLS] = count;
    meta->info.domain = d;
    meta->info.guarantee = d == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    meta->info.rank_upper = r;
    meta->info.coefficient_bits_upper = bits;
    return mesh_api_add_size(meta->retained_bytes, heap, &meta->retained_bytes) ? MESH_OK : MESH_BUDGET;
}

MeshApiStatus mesh_structured_numeric_ridge_import(MeshContext *ctx, const void *raw, size_t size,
                                                   MeshValue **out)
{
    if (size != sizeof(MeshRidgeDesignInput))
        return MESH_INVALID;
    const MeshRidgeDesignInput *p = raw;
    size_t n = p->rows, m = p->columns, r = p->rank;
    if (p->domain != MESH_DOMAIN_Q && p->domain != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if (!n || !m || !r || !p->u || !p->v || !p->y)
        return MESH_INVALID;
    MeshMetadata meta;
    MeshApiStatus s = ridge_meta(p->domain, n, m, r, 0, &meta);
    if (s != MESH_OK)
        return s;
    MeshValue *value = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &value);
    if (s != MESH_OK)
        return s;
    MeshNum *a = value->data.native.payload;
    size_t counts[] = {n * r, m * r, n, 1}, pos = 0, bits = 0, heap = 0;
    const MeshNumberInput *parts[] = {p->u, p->v, p->y, &p->lambda};
    for (size_t i = 0; s == MESH_OK && i < 4; i++)
        for (size_t j = 0; s == MESH_OK && j < counts[i]; j++)
            s = mesh_num_import(ctx, p->domain, &parts[i][j], &a[pos++]);
    if (s == MESH_OK &&
        !mesh_structured_numeric_num_positive(p->domain, &a[meta.layout[MESH_DESIGN_CELLS] - 1]))
        s = MESH_GUARANTEE;
    bool integral = p->domain == MESH_DOMAIN_Q;
    for (size_t i = 0; s == MESH_OK && i < meta.layout[MESH_DESIGN_CELLS]; i++) {
        size_t b = mesh_num_bits(p->domain, &a[i]);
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

static bool ridge_solve_integer_bits(const MeshMetadata *design, size_t *result_bits, size_t *kernel_bits)
{
    const size_t n = design->layout[MESH_DESIGN_ROWS], m = design->layout[MESH_DESIGN_COLUMNS],
                 r = design->layout[MESH_DESIGN_RANK];
    const size_t bits = design->info.coefficient_bits_upper;
    size_t terms, matrix_bits, rhs_bits, minor, rhs_minor, updates, numerator;
    /* Each reduced normal-equation entry sums at most n*m*r products
     * of four integer inputs plus lambda. The RHS sums n pair products. */
    if (!mesh_api_mul_size(n, m, &terms) || !mesh_api_mul_size(terms, r, &terms) ||
        !mesh_api_add_size(terms, 1, &terms) || !mesh_api_mul_size(bits, 4, &matrix_bits) ||
        !mesh_api_add_size(matrix_bits, mesh_api_ceil_log2(terms), &matrix_bits) ||
        !mesh_api_mul_size(bits, 2, &rhs_bits) ||
        !mesh_api_add_size(rhs_bits, mesh_api_ceil_log2(n), &rhs_bits) ||
        !mesh_structured_numeric_small_system_bounds(r, matrix_bits, rhs_bits, &minor, &rhs_minor,
                                                     &updates) ||
        !mesh_api_add_size(rhs_minor, bits, &numerator) ||
        !mesh_api_add_size(numerator, mesh_api_ceil_log2(r), &numerator))
        return false;
    /* Projection by V retains the common determinant denominator. */
    *result_bits = numerator > minor ? numerator : minor;
    *kernel_bits = updates > *result_bits ? updates : *result_bits;
    return true;
}

static bool ridge_solve_bits(const MeshMetadata *design, size_t *result_bits, size_t *kernel_bits)
{
    if (design->integer_entries)
        return ridge_solve_integer_bits(design, result_bits, kernel_bits);
    const size_t n = design->layout[MESH_DESIGN_ROWS], m = design->layout[MESH_DESIGN_COLUMNS],
                 r = design->layout[MESH_DESIGN_RANK];
    const size_t bits = design->info.coefficient_bits_upper;
    size_t n_u, n_v, matrix_slots, rhs_slots, matrix_terms, matrix_bits, rhs_bits;
    /* With products of input denominators D_U, D_V, D_y and D_lambda,
     * H = (D_U^2 D_V^2 D_lambda) A and c = (D_U D_y) b are integral.
     * A = lambda I + (U^T U)(V^T V), b = U^T y. */
    if (!mesh_api_mul_size(n, r, &n_u) || !mesh_api_mul_size(m, r, &n_v) ||
        !mesh_api_add_size(n_u, n_v, &matrix_slots) || !mesh_api_mul_size(matrix_slots, 2, &matrix_slots) ||
        !mesh_api_add_size(matrix_slots, 1, &matrix_slots) ||
        !mesh_api_mul_size(matrix_slots, bits, &matrix_bits) || !mesh_api_mul_size(n_u, m, &matrix_terms) ||
        !mesh_api_add_size(matrix_terms, 1, &matrix_terms) ||
        !mesh_api_add_size(matrix_bits, mesh_api_ceil_log2(matrix_terms), &matrix_bits) ||
        !mesh_api_add_size(n_u, n, &rhs_slots) || !mesh_api_mul_size(rhs_slots, bits, &rhs_bits) ||
        !mesh_api_add_size(rhs_bits, mesh_api_ceil_log2(n), &rhs_bits))
        return false;

    size_t minor, rhs_minor, update_bits, scaled_rhs, scaled_det, row_bits;
    /* The solution z has common denominator D_y det(H). Multiply by V
     * using the denominators from one row of V. */
    if (!mesh_structured_numeric_small_system_bounds(r, matrix_bits, rhs_bits, &minor, &rhs_minor,
                                                     &update_bits) ||
        !mesh_api_mul_size(matrix_slots - n_u, bits, &scaled_rhs) ||
        !mesh_api_add_size(scaled_rhs, rhs_minor, &scaled_rhs) || !mesh_api_mul_size(n, bits, &scaled_det) ||
        !mesh_api_add_size(scaled_det, minor, &scaled_det) || !mesh_api_mul_size(r, bits, &row_bits) ||
        !mesh_api_add_size(row_bits, mesh_api_ceil_log2(r), &row_bits) ||
        !mesh_api_add_size(scaled_rhs > scaled_det ? scaled_rhs : scaled_det, row_bits, result_bits))
        return false;

    *kernel_bits = update_bits > *result_bits ? update_bits : *result_bits;
    return true;
}

static bool ridge_loss_bits(const MeshMetadata *design, const MeshMetadata *weights, size_t *bits)
{
    const size_t n = design->layout[MESH_DESIGN_ROWS], m = design->layout[MESH_DESIGN_COLUMNS],
                 r = design->layout[MESH_DESIGN_RANK];
    size_t design_slots, weight_slots, residual_terms, terms;
    /* Each loss monomial takes at most two entries from each of U, V, y,
     * and w, and one lambda. Use the corresponding denominator product. */
    return mesh_api_mul_size(design->layout[MESH_DESIGN_CELLS] - 1, 2, &design_slots) &&
           mesh_api_add_size(design_slots, 1, &design_slots) &&
           mesh_api_mul_size(design_slots, design->info.coefficient_bits_upper, &design_slots) &&
           mesh_api_mul_size(m, 2, &weight_slots) &&
           mesh_api_mul_size(weight_slots, weights->info.coefficient_bits_upper, &weight_slots) &&
           mesh_api_mul_size(m, r, &residual_terms) &&
           mesh_api_add_size(residual_terms, 1, &residual_terms) && mesh_api_add_size(n, m, &terms) &&
           mesh_api_add_size(design_slots, weight_slots, bits) &&
           mesh_api_add_size(*bits, mesh_api_ceil_log2(terms) + 2 * mesh_api_ceil_log2(residual_terms), bits);
}

MeshApiStatus mesh_structured_numeric_ridge_probe(const MeshBuiltinRoute *route,
                                                  const MeshMetadata *const *in, const MeshRequest *req,
                                                  MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    const MeshMetadata *a = in[0];
    size_t n = a->layout[MESH_DESIGN_ROWS], m = a->layout[MESH_DESIGN_COLUMNS],
           r = a->layout[MESH_DESIGN_RANK];
    MeshDomain d = a->info.domain;
    bool loss = !strcmp(route->operation_id, "optimization.loss");
    if (loss && (in[1]->info.domain != d || in[1]->layout[MESH_VECTOR_LENGTH] != m))
        return MESH_INVALID;
    if (loss && route->output != (d == MESH_DOMAIN_INTERVAL ? MESH_KIND_INTERVAL : MESH_KIND_NUM_Q))
        return MESH_UNSUPPORTED;
    size_t bits = 64, result_bits = 64, dim, paths, steps, units, mem, heap, rank_square;
    if (d == MESH_DOMAIN_Q) {
        if (loss) {
            if (!ridge_loss_bits(a, in[1], &bits))
                return MESH_BUDGET;
            result_bits = bits;
        } else if (!ridge_solve_bits(a, &result_bits, &bits)) {
            return MESH_BUDGET;
        }
    }
    MeshApiStatus s = loss ? MESH_OK : mesh_vector_metadata(d, m, result_bits, out);
    if (loss)
        *out = mesh_native_scalar_metadata(d, result_bits);
    if (s != MESH_OK)
        return s;
    if (!mesh_api_add_size(n, m, &dim) || !mesh_api_mul_size(r, r, &rank_square) ||
        !mesh_api_mul_size(dim, r, &paths))
        return MESH_BUDGET;
    if (loss) {
        if (!mesh_api_add_size(paths, dim, &paths) || !mesh_api_add_size(paths, 1, &paths) ||
            !mesh_api_mul_size(paths, 2, &steps) || !mesh_api_add_size(steps, n, &steps))
            return MESH_BUDGET;
    } else {
        /* Gram products, output and RHS projections, and scalar updates
         * within elimination and back substitution. */
        if (!mesh_api_add_size(dim, 2, &dim) || !mesh_api_add_size(dim, r, &dim) ||
            !mesh_api_add_size(dim, r, &dim) || !mesh_api_mul_size(dim, rank_square, &dim) ||
            !mesh_api_add_size(paths, dim, &paths) || !mesh_api_mul_size(paths, 2, &steps) ||
            !mesh_api_add_size(steps, rank_square, &steps) || !mesh_api_add_size(steps, 2 * r, &steps))
            return MESH_BUDGET;
    }
    if (!mesh_api_mul_size(steps, 4, &steps) || !mesh_api_add_size(steps, 16, &steps) ||
        !mesh_num_bound(d, bits, &units, &mem) || !mesh_api_mul_size(steps, units, &bound->work) ||
        !mesh_api_mul_size(rank_square, 4, &dim) || !mesh_api_mul_size(r, 3, &heap) ||
        !mesh_api_add_size(dim, heap, &dim) || !mesh_api_add_size(m, 32, &heap) ||
        !mesh_api_add_size(dim, heap, &dim) || !mesh_num_heap_bound(d, bits, dim, &heap) ||
        !mesh_api_mul_size(dim, sizeof(MeshNum), &dim) || !mesh_api_add_size(dim, heap, &dim) ||
        !mesh_api_mul_size(mem, 32, &mem) || !mesh_api_add_size(dim, mem, &dim) ||
        !mesh_api_add_size(dim, out->retained_bytes, &bound->live_bytes) ||
        !mesh_api_add_size(bound->work, bound->live_bytes, &bound->work))
        return MESH_BUDGET;
    return MESH_OK;
}

static MeshApiStatus ridge_solve(MeshContext *ctx, const MeshValue *design, const MeshMetadata *meta,
                                 MeshValue **out)
{
    size_t n = design->meta.layout[MESH_DESIGN_ROWS], m = design->meta.layout[MESH_DESIGN_COLUMNS],
           r = design->meta.layout[MESH_DESIGN_RANK];
    MeshDomain d = design->meta.info.domain;
    const MeshNum *u = design->data.native.payload, *v = u + n * r, *y = v + m * r, *lambda = y + n;
    size_t cells = 3 * r * r + r, bytes = cells * sizeof(MeshNum);
    MeshNum *temp = NULL;
    MeshApiStatus s;
    temp = mesh_api_alloc_storage(ctx, bytes, &s);
    if (s != MESH_OK)
        return s;
    memset(temp, 0, bytes);
    MeshNum *gu = temp, *gv = gu + r * r, *mat = gv + r * r, *rhs = mat + r * r;
    for (size_t i = 0; s == MESH_OK && i < r; i++) {
        for (size_t j = 0; s == MESH_OK && j < r; j++) {
            for (size_t k = 0; s == MESH_OK && k < n; k++)
                s = mesh_structured_numeric_nacc(ctx, d, &gu[i * r + j], &u[k * r + i], &u[k * r + j], false);
            for (size_t k = 0; s == MESH_OK && k < m; k++)
                s = mesh_structured_numeric_nacc(ctx, d, &gv[i * r + j], &v[k * r + i], &v[k * r + j], false);
        }
        for (size_t k = 0; s == MESH_OK && k < n; k++)
            s = mesh_structured_numeric_nacc(ctx, d, &rhs[i], &u[k * r + i], &y[k], false);
    }
    for (size_t i = 0; s == MESH_OK && i < r; i++)
        for (size_t j = 0; s == MESH_OK && j < r; j++) {
            for (size_t k = 0; s == MESH_OK && k < r; k++)
                s = mesh_structured_numeric_nacc(ctx, d, &mat[i * r + j], &gu[i * r + k], &gv[k * r + j],
                                                 false);
            if (s == MESH_OK && i == j) {
                MeshNum sum = {0};
                s = mesh_num_add(ctx, d, &mat[i * r + j], lambda, &sum);
                if (s == MESH_OK) {
                    mesh_num_clear(ctx, &mat[i * r + j]);
                    mat[i * r + j] = sum;
                }
            }
        }
    if (s == MESH_OK)
        s = mesh_structured_numeric_small_solve(ctx, d, mat, rhs, r);
    MeshValue *result = NULL;
    uint64_t *ids = NULL;
    MeshNum *w = NULL;
    if (s == MESH_OK)
        s = mesh_vector_new(ctx, meta, &result, &ids, &w);
    size_t actualbits = 0, heap = 0;
    for (size_t i = 0; s == MESH_OK && i < m; i++) {
        ids[i] = i;
        for (size_t j = 0; s == MESH_OK && j < r; j++)
            s = mesh_structured_numeric_nacc(ctx, d, &w[i], &v[i * r + j], &rhs[j], false);
        size_t b = mesh_num_bits(d, &w[i]);
        if (b > actualbits)
            actualbits = b;
        if (s == MESH_OK && !mesh_api_add_size(heap, mesh_num_heap_bytes(&w[i]), &heap))
            s = MESH_BUDGET;
    }
    if (s == MESH_OK &&
        (!mesh_api_add_size(sizeof *result, result->data.native.bytes, &result->meta.retained_bytes) ||
         !mesh_api_add_size(result->meta.retained_bytes, heap, &result->meta.retained_bytes)))
        s = MESH_BUDGET;
    if (s == MESH_OK) {
        result->meta.info.coefficient_bits_upper = actualbits;
        *out = result;
    } else if (result)
        mesh_value_release(result);
    for (size_t i = 0; i < cells; i++)
        mesh_num_clear(ctx, &temp[i]);
    mesh_api_free(ctx, temp, bytes);
    return s;
}

static MeshApiStatus ridge_loss(MeshContext *ctx, const MeshValue *design, const MeshValue *weights,
                                MeshValue **out)
{
    size_t n = design->meta.layout[MESH_DESIGN_ROWS], m = design->meta.layout[MESH_DESIGN_COLUMNS],
           r = design->meta.layout[MESH_DESIGN_RANK], wn;
    MeshDomain d = design->meta.info.domain;
    const MeshNum *u = design->data.native.payload, *v = u + n * r, *y = v + m * r, *lambda = y + n, *w;
    const uint64_t *ids;
    MeshApiStatus s = mesh_vector_view(weights, &wn, &ids, &w);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < m; i++)
        if (ids[i] != i)
            return MESH_INVALID;
    size_t bytes = r * sizeof(MeshNum);
    MeshNum *q = NULL;
    q = mesh_api_alloc_storage(ctx, bytes, &s);
    if (s != MESH_OK)
        return s;
    memset(q, 0, bytes);
    MeshNum total = {0}, penalty = {0};
    for (size_t j = 0; s == MESH_OK && j < r; j++)
        for (size_t i = 0; s == MESH_OK && i < m; i++)
            s = mesh_structured_numeric_nacc(ctx, d, &q[j], &v[i * r + j], &w[i], false);
    for (size_t i = 0; s == MESH_OK && i < n; i++) {
        MeshNum residual = {0};
        s = mesh_num_neg(ctx, d, &y[i], &residual);
        for (size_t j = 0; s == MESH_OK && j < r; j++)
            s = mesh_structured_numeric_nacc(ctx, d, &residual, &u[i * r + j], &q[j], false);
        if (s == MESH_OK)
            s = mesh_structured_numeric_nacc(ctx, d, &total, &residual, &residual, false);
        mesh_num_clear(ctx, &residual);
    }
    for (size_t i = 0; s == MESH_OK && i < m; i++)
        s = mesh_structured_numeric_nacc(ctx, d, &penalty, &w[i], &w[i], false);
    if (s == MESH_OK)
        s = mesh_structured_numeric_nacc(ctx, d, &total, lambda, &penalty, false);
    if (s == MESH_OK)
        s = mesh_native_number(ctx, d, &total, out);
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &penalty);
    for (size_t j = 0; j < r; j++)
        mesh_num_clear(ctx, &q[j]);
    mesh_api_free(ctx, q, bytes);
    return s;
}

MeshApiStatus mesh_structured_numeric_ridge_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                const MeshValue *const *in, const MeshRequest *req,
                                                MeshValue **out)
{
    const MeshMetadata *inputs[] = {&in[0]->meta, route->input_count > 1 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_structured_numeric_ridge_probe(route, inputs, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    if (route->input_count == 1)
        s = ridge_solve(ctx, in[0], &meta, out);
    else
        s = ridge_loss(ctx, in[0], in[1], out);
    mesh_api_end_kernel(ctx);
    return s;
}
