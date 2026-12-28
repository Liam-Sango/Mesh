/* S97. Certify T(x) = x - M F(x) on a closed rational box. A strict
 * infinity-norm bound on I - M J makes M J invertible, so the square
 * preconditioner M must itself be nonsingular. */
#include "specialists/linear/dense_q.h"
#include <string.h>

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S97", "S97.contraction.enclose.v1", "contraction.enclose", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_contraction_module, false},
    {"S97", "S97.contraction.point.v1", "contraction.point", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_contraction_module, false}
};

typedef struct {
    size_t n, degree, rows, cells;
    bool point;
} Plan;

static MeshApiStatus plan_box(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                              const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound, Plan *p, bool v2)
{
    const MeshAttr *attr = mesh_native_attr(req, "degree", MESH_ATTR_U64);
    if (req->attr_count != 1 || !attr || !attr->as.u64 ||
        attr->as.u64 > SIZE_MAX || attr->as.u64 > INT64_MAX)
        return MESH_INVALID;
    if (in[0]->info.domain != Q || in[1]->info.domain != Q)
        return MESH_UNSUPPORTED;
    const size_t len = in[0]->layout[MESH_VECTOR_LENGTH], box = in[1]->layout[MESH_VECTOR_LENGTH];
    /* The box contains n endpoint pairs and a square matrix. Use division
     * in the search so neither a large extent nor a malformed one wraps. */
    size_t lo = 0, hi = box;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (mid < box / (mid + 2) || (mid == box / (mid + 2) && box % (mid + 2)))
            lo = mid + 1;
        else
            hi = mid;
    }
    const size_t n = lo, d = (size_t)attr->as.u64;
    if (!n || box / (n + 2) != n || box % (n + 2) || !len || len % (n + 2))
        return MESH_INVALID;
    const size_t rows = len / (n + 2), log_d = mesh_api_ceil_log2(d) + 1;
    /* A common denominator uses each coefficient once, one matrix row
     * and d powers of each pair's midpoint denominator 2 q_lo q_hi.
     * Also allow for magnitude, derivative factors and all row sums. */
    size_t w = in[0]->info.coefficient_bits_upper, bits, terms, steps, matrix, cells;
    if (w < in[1]->info.coefficient_bits_upper)
        w = in[1]->info.coefficient_bits_upper;
    if (v2) {
        const size_t coefficient_bits = in[0]->info.coefficient_bits_upper;
        const size_t box_bits = in[1]->info.coefficient_bits_upper;
        size_t axis_denominator, box_power, coefficient_denominators, matrix_denominators;
        /* A single denominator for each intermediate divides the product of
         * the input coefficient denominators, a matrix row's denominators,
         * and (2 q_lo q_hi)^d for each axis. The radius multiplication
         * restores at most one power removed by differentiation. */
        if (!mesh_api_mul_size(2, box_bits, &axis_denominator) ||
            !mesh_api_add_size(axis_denominator, 1, &axis_denominator) ||
            !mesh_api_mul_size(d, axis_denominator, &box_power) ||
            !mesh_api_mul_size(n, box_power, &bits) ||
            !mesh_api_mul_size(rows, coefficient_bits, &coefficient_denominators) ||
            !mesh_api_mul_size(n, box_bits, &matrix_denominators) ||
            !mesh_api_add_size(bits, coefficient_denominators, &bits) ||
            !mesh_api_add_size(bits, matrix_denominators, &bits))
            return MESH_RANGE;
        /* Center, radius and outer magnitude each fit the endpoint
         * magnitude. Bound the partial sums by absolute term magnitudes.
         * A row has at most n*rows monomial contributions after a matrix
         * product and a sum over columns, and at most n identity terms. */
        size_t magnitude;
        if (!mesh_api_mul_size(d, box_bits, &magnitude) ||
            !mesh_api_add_size(magnitude, box_bits, &magnitude) ||
            !mesh_api_add_size(magnitude, coefficient_bits, &magnitude) ||
            !mesh_api_add_size(magnitude, log_d + mesh_api_ceil_log2(rows) +
                               2 * mesh_api_ceil_log2(n) + 8, &magnitude) ||
            !mesh_api_add_size(bits, magnitude, &bits))
            return MESH_RANGE;
    } else if (!mesh_api_mul_size(d, n + 1, &terms) ||
               !mesh_api_add_size(terms, rows + 2 * n + 4, &terms) ||
               !mesh_api_mul_size(terms, 2, &terms) ||
               !mesh_api_add_size(w, 2, &w) || !mesh_api_mul_size(terms, w, &bits) ||
               !mesh_api_add_size(bits, log_d + mesh_api_ceil_log2(len) + 4, &bits)) {
        return MESH_RANGE;
    }
    if (!mesh_api_mul_size(n, 6 * log_d + 16, &steps) ||
        !mesh_api_add_size(steps, 24, &steps) ||
        !mesh_api_mul_size(steps, n + 1, &steps) ||
        !mesh_api_mul_size(steps, rows, &steps) ||
        !mesh_api_mul_size(n * n, 6 * n + 24, &matrix) ||
        !mesh_api_add_size(steps, matrix, &steps) ||
        !mesh_api_add_size(steps, 20 * n, &steps) ||
        !mesh_api_add_size(2 * n * n, 4 * n + 20, &cells))
        return MESH_RANGE;
    *p = (Plan){n, d, rows, cells, route == routes + 1};
    MeshApiStatus s = mesh_vector_metadata(Q, p->point ? n : 2 * n, bits, out);
    return s == MESH_OK ? dense_bound(out, bits, steps, cells, bound) : s;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    Plan p;
    return plan_box(route, in, req, out, bound, &p, false);
}

static MeshApiStatus probe_v2(MeshContext *ctx, const MeshBuiltinRoute *route,
                              const MeshMetadata *const *in, const MeshRequest *req,
                              MeshMetadata *out, MeshApiBound *bound)
{
    (void)ctx;
    Plan p;
    return plan_box(route, in, req, out, bound, &p, true);
}

/* Read-only magnitude view. Its limbs still belong to the original. */
static MeshNum magnitude(const MeshNum *x)
{
    MeshNum y = *x;
    if (y.numerator.sign < 0)
        y.numerator.sign = 1;
    return y;
}

static MeshApiStatus add(MeshContext *ctx, MeshNum *sum, const MeshNum *x)
{
    MeshNum next = {0};
    MeshApiStatus s = mesh_num_add(ctx, Q, sum, x, &next);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, sum);
        *sum = next;
    }
    return s;
}

static MeshApiStatus product_add(MeshContext *ctx, MeshNum *sum, const MeshNum *a, const MeshNum *b)
{
    MeshNum term = {0};
    MeshApiStatus s = mesh_num_mul(ctx, Q, a, b, &term);
    if (s == MESH_OK)
        s = add(ctx, sum, &term);
    mesh_num_clear(ctx, &term);
    return s;
}

static MeshApiStatus split_box(MeshContext *ctx, size_t n, const MeshNum *box, MeshNum *center,
                               MeshNum *radius, MeshNum *outer)
{
    MeshNum two = {0};
    MeshApiStatus s = mesh_num_u64(ctx, Q, 2, &two);
    for (size_t j = 0; s == MESH_OK && j < n; ++j) {
        const MeshNum *lo = box + 2 * j, *hi = lo + 1;
        MeshNum sum = {0};
        s = mesh_num_add(ctx, Q, lo, hi, &sum);
        if (s == MESH_OK)
            s = mesh_num_div(ctx, Q, &sum, &two, center + j);
        mesh_num_clear(ctx, &sum);
        if (s == MESH_OK)
            s = mesh_num_sub(ctx, Q, hi, center + j, radius + j);
        if (s == MESH_OK && radius[j].numerator.sign < 0)
            s = MESH_INVALID;
        if (s == MESH_OK) {
            MeshNum a = magnitude(center + j);
            s = mesh_num_add(ctx, Q, &a, radius + j, outer + j);
        }
    }
    mesh_num_clear(ctx, &two);
    return s;
}

/* Evaluate a monomial or one partial. The caller validates all exponents
 * before starting and skips partials with zero multiplier. */
static MeshApiStatus evaluate(MeshContext *ctx, size_t n, const MeshNum *term, const MeshNum *x,
                              size_t partial, int64_t multiplier, MeshNum *out)
{
    MeshNum factor = {0};
    MeshApiStatus s = mesh_num_i64(ctx, Q, multiplier, &factor);
    if (s == MESH_OK)
        s = mesh_num_mul(ctx, Q, term + 1, &factor, out);
    mesh_num_clear(ctx, &factor);
    for (size_t j = 0; s == MESH_OK && j < n; ++j) {
        int64_t e;
        s = mesh_num_get_i64(Q, term + 2 + j, &e);
        if (s != MESH_OK || e == (int64_t)(j == partial))
            continue;
        MeshNum power = {0}, next = {0};
        s = mesh_num_pow(ctx, Q, x + j, (uint64_t)e - (j == partial), &power);
        if (s == MESH_OK)
            s = mesh_num_mul(ctx, Q, out, &power, &next);
        mesh_num_clear(ctx, &power);
        if (s == MESH_OK) {
            mesh_num_clear(ctx, out);
            *out = next;
        }
    }
    return s;
}

static MeshApiStatus linearize(MeshContext *ctx, Plan p, const MeshNum *data, const MeshNum *center,
                               const MeshNum *outer, MeshNum *f, MeshNum *jac, MeshNum *variation)
{
    const size_t n = p.n;
    for (size_t k = 0; k < p.rows; ++k, data += n + 2) {
        int64_t row;
        if (mesh_num_get_i64(Q, data, &row) != MESH_OK || row < 0 || (uint64_t)row >= n)
            return MESH_INVALID;
        size_t remaining = p.degree;
        for (size_t j = 0; j < n; ++j) {
            int64_t e;
            if (mesh_num_get_i64(Q, data + 2 + j, &e) != MESH_OK || e < 0 || (uint64_t)e > remaining)
                return MESH_INVALID;
            remaining -= (size_t)e;
        }
        MeshNum value = {0};
        MeshApiStatus s = evaluate(ctx, n, data, center, n, 1, &value);
        if (s == MESH_OK)
            s = add(ctx, f + row, &value);
        mesh_num_clear(ctx, &value);
        for (size_t j = 0; s == MESH_OK && j < n; ++j) {
            int64_t e;
            s = mesh_num_get_i64(Q, data + 2 + j, &e);
            if (s != MESH_OK || !e)
                continue;
            const size_t pos = (size_t)row * n + j;
            MeshNum at_center = {0}, at_outer = {0}, delta = {0};
            s = evaluate(ctx, n, data, center, j, e, &at_center);
            if (s == MESH_OK)
                s = evaluate(ctx, n, data, outer, j, e, &at_outer);
            if (s == MESH_OK)
                s = add(ctx, jac + pos, &at_center);
            if (s == MESH_OK) {
                /* For a monomial g, expanding g(c+h)-g(c) and taking
                 * absolute values gives |g(|c|+r)| - |g(c)|. */
                MeshNum a = magnitude(&at_outer), b = magnitude(&at_center);
                s = mesh_num_sub(ctx, Q, &a, &b, &delta);
            }
            if (s == MESH_OK)
                s = add(ctx, variation + pos, &delta);
            mesh_num_clear(ctx, &at_center);
            mesh_num_clear(ctx, &at_outer);
            mesh_num_clear(ctx, &delta);
        }
        if (s != MESH_OK)
            return s;
    }
    return MESH_OK;
}

/* Bound one row of |I - M J(X)| by |I - M J(c)| + |M| variation.
 * Its unweighted sum controls contraction, its radius-weighted sum
 * controls invariance. Invariance alone does not imply uniqueness. */
static MeshApiStatus certify_row(MeshContext *ctx, Plan p, size_t i, const MeshNum *row,
                                 const MeshNum *jac, const MeshNum *variation, const MeshNum *center,
                                 const MeshNum *radius, const MeshNum *f, MeshNum *out)
{
    MeshNum one = {0}, zero = {0}, norm = {0}, spread = {0}, shift = {0}, image = {0};
    MeshApiStatus s = mesh_num_i64(ctx, Q, 1, &one);
    for (size_t j = 0; s == MESH_OK && j < p.n; ++j) {
        MeshNum dot = {0}, residual = {0}, limit = {0};
        s = dense_dot(ctx, p.n, row, 1, jac + j, p.n, &dot);
        if (s == MESH_OK)
            s = mesh_num_sub(ctx, Q, i == j ? &one : &zero, &dot, &residual);
        if (s == MESH_OK) {
            MeshNum a = magnitude(&residual);
            s = mesh_num_copy(ctx, &a, &limit);
        }
        for (size_t k = 0; s == MESH_OK && k < p.n; ++k) {
            MeshNum a = magnitude(row + k);
            s = product_add(ctx, &limit, &a, variation + k * p.n + j);
        }
        if (s == MESH_OK)
            s = add(ctx, &norm, &limit);
        if (s == MESH_OK)
            s = product_add(ctx, &spread, &limit, radius + j);
        mesh_num_clear(ctx, &dot);
        mesh_num_clear(ctx, &residual);
        mesh_num_clear(ctx, &limit);
    }
    int cmp;
    if (s == MESH_OK)
        s = mesh_num_compare(ctx, Q, &norm, &one, &cmp);
    if (s == MESH_OK && cmp >= 0)
        s = MESH_GUARANTEE;
    if (s == MESH_OK)
        s = dense_dot(ctx, p.n, row, 1, f, 1, &shift);
    if (s == MESH_OK) {
        MeshNum a = magnitude(&shift), reach = {0};
        s = mesh_num_add(ctx, Q, &a, &spread, &reach);
        if (s == MESH_OK)
            s = mesh_num_compare(ctx, Q, &reach, radius + i, &cmp);
        if (s == MESH_OK && cmp > 0)
            s = MESH_GUARANTEE;
        mesh_num_clear(ctx, &reach);
    }
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, center + i, &shift, &image);
    if (s == MESH_OK && p.point) {
        s = f[i].numerator.sign ? MESH_GUARANTEE : mesh_num_copy(ctx, center + i, out + i);
    } else if (s == MESH_OK) {
        s = mesh_num_sub(ctx, Q, &image, &spread, out + 2 * i);
        if (s == MESH_OK)
            s = mesh_num_add(ctx, Q, &image, &spread, out + 2 * i + 1);
    }
    mesh_num_clear(ctx, &one);
    mesh_num_clear(ctx, &norm);
    mesh_num_clear(ctx, &spread);
    mesh_num_clear(ctx, &shift);
    mesh_num_clear(ctx, &image);
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *in[] = {&inputs[0]->meta, &inputs[1]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    Plan p;
    MeshApiStatus s = plan_box(route, in, req, &meta, &bound, &p, mesh_api_v2(ctx));
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    const size_t n = p.n, bytes = (p.cells - 20) * sizeof(MeshNum);
    const MeshNum *data, *box;
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx)) {
        const size_t entries = in[0]->layout[MESH_VECTOR_LENGTH] + in[1]->layout[MESH_VECTOR_LENGTH];
        mesh_recount_expected(entries + (p.rows + n) * (n * n));
    }
#endif
    s = mesh_api_charge(ctx, (p.rows + n) * (n + 2) + p.rows * n * n + n * n * n);
    if (s == MESH_OK)
        s = dense_entries(inputs[0], &data);
    if (s == MESH_OK)
        s = dense_entries(inputs[1], &box);
    void *storage = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, bytes, &storage);
    if (s != MESH_OK)
        return s;
    memset(storage, 0, bytes);
    MeshNum *center = storage, *radius = center + n, *outer = radius + n, *f = outer + n;
    MeshNum *jac = f + n, *variation = jac + n * n;
    s = split_box(ctx, n, box, center, radius, outer);
    if (s == MESH_OK)
        s = linearize(ctx, p, data, center, outer, f, jac, variation);
    MeshValue *result = NULL;
    MeshNum *entries;
    uint64_t *ids;
    if (s == MESH_OK)
        s = mesh_vector_new(ctx, &meta, &result, &ids, &entries);
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        s = certify_row(ctx, p, i, box + 2 * n + i * n, jac, variation, center, radius, f, entries);
    dense_clear(ctx, storage, p.cells - 20);
    mesh_api_free(ctx, storage, bytes);
    if (s != MESH_OK)
        mesh_value_release(result);
    else {
        const size_t length = meta.layout[MESH_VECTOR_LENGTH];
        for (size_t i = 0; i < length; ++i)
            ids[i] = i;
        dense_measure(result, entries, length);
        *out = result;
    }
    return s;
}

const MeshNativeModule mesh_contraction_module = {
    .routes = routes,
    .route_count = sizeof routes / sizeof routes[0],
    .probe = probe,
    .run = run,
    .probe_metered = probe_v2,
};
