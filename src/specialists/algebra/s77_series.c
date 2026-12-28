/* S77. Arithmetic in Q[z]/(z^m), with m given by the coefficient count. */
#include "specialists/algebra/dense_poly.h"

#define SERIES(op, arity)                                                                                   \
    {"S77", "S77.series." op ".v1", "series." op, arity, {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},      \
     MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_series_module, false}

enum { ADD, MULTIPLY, RECIPROCAL, LOGARITHM, EXPONENTIAL };
static const MeshBuiltinRoute routes[] = {
    SERIES("add", 2), SERIES("multiply", 2), SERIES("reciprocal", 1), SERIES("log", 1), SERIES("exp", 1)};
#undef SERIES

static size_t workspace(const MeshBuiltinRoute *route, size_t n)
{
    if (route == routes + LOGARITHM)
        return poly_mul(2, n);
    return route->input_count == 1 ? n : 0;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const size_t n = in[0]->layout[MESH_VECTOR_LENGTH];
    size_t bits;
    POLY_TRY(poly_bits(req, &bits));
    for (size_t i = 0; i < route->input_count; ++i) {
        if (in[i]->info.domain != MESH_DOMAIN_Q)
            return MESH_UNSUPPORTED;
        if (!n || n != in[i]->layout[MESH_VECTOR_LENGTH])
            return MESH_INVALID;
    }
    /* A lifted coefficient k uses at most k+1 products and additions.
     * Log also integrates a product. Exp uses a preweighted derivative. */
    size_t ops = poly_mul(n, poly_sum(n, 1));
    if (route == routes + ADD)
        ops = n;
    else if (route == routes + LOGARITHM)
        ops = poly_sum(poly_mul(2, ops), poly_mul(6, n));
    else if (route->input_count == 1)
        ops = poly_sum(ops, poly_mul(4, n));
    POLY_TRY(mesh_vector_metadata(MESH_DOMAIN_Q, n, bits, out));
    return poly_bound(out, n, workspace(route, n), ops, bound);
}

/* If fg = 1 mod z^d, only the high part of fg is needed to compute
 * g' = g - g(fg-1) mod z^(2d). Keep the low d coefficients in place. */
static MeshApiStatus reciprocal(DensePoly *p, const MeshNum *f, size_t n, MeshNum *g, MeshNum *high)
{
    if (mesh_num_is_zero(MESH_DOMAIN_Q, f))
        return MESH_GUARANTEE;
    POLY_TRY(poly_index(p, 1));
    POLY_TRY(poly_op(p, g, mesh_num_div, &p->index, f));
    for (size_t d = 1; d < n; d *= 2) {
        const size_t len = n - d < d ? n - d : d;
        for (size_t i = 0; i < len; ++i)
            for (size_t j = 0; j < d; ++j)
                POLY_TRY(poly_accumulate(p, high + i, f + (d + i - j), g + j, false));
        for (size_t i = 0; i < len; ++i)
            for (size_t j = 0; j <= i; ++j)
                POLY_TRY(poly_accumulate(p, g + d + i, high + i - j, g + j, true));
        poly_clear(p, high, len);
    }
    return MESH_OK;
}

/* For g = log(f), z g' = (z f') / f. For g = exp(f), z g' = (z f') g.
 * In the latter recurrence only earlier coefficients of g are read. */
static MeshApiStatus differential(DensePoly *p, const MeshNum *f, size_t n, MeshNum *g, bool logarithm)
{
    MeshNum *weights = p->cells, *factor = g;
    if (logarithm) {
        int64_t c;
        if (mesh_num_get_i64(MESH_DOMAIN_Q, f, &c) != MESH_OK || c != 1)
            return MESH_GUARANTEE;
        factor = weights + n;
        POLY_TRY(reciprocal(p, f, n, factor, weights));
    } else {
        if (!mesh_num_is_zero(MESH_DOMAIN_Q, f))
            return MESH_GUARANTEE;
        POLY_TRY(mesh_num_u64(p->ctx, MESH_DOMAIN_Q, 1, g));
    }
    for (size_t k = 1; k < n; ++k) {
        POLY_TRY(poly_index(p, k));
        POLY_TRY(poly_op(p, weights + k, mesh_num_mul, &p->index, f + k));
        for (size_t j = 1; j <= k; ++j)
            POLY_TRY(poly_accumulate(p, g + k, weights + j, factor + k - j, false));
        POLY_TRY(poly_op(p, g + k, mesh_num_div, g + k, &p->index));
    }
    return MESH_OK;
}

static MeshApiStatus compute(DensePoly *p, const MeshBuiltinRoute *route, const MeshValue *const *in,
                             const MeshMetadata *meta, MeshValue **value)
{
    const size_t n = meta->layout[MESH_VECTOR_LENGTH];
    const MeshNum *x, *y = NULL;
    MeshNum *z;
    POLY_TRY(poly_view(p, in[0], &x));
    if (route->input_count == 2)
        POLY_TRY(poly_view(p, in[1], &y));
    POLY_TRY(poly_open(p, workspace(route, n)));
    POLY_TRY(poly_vector(p, meta, value, &z));
    if (route == routes + ADD) {
        for (size_t i = 0; i < n; ++i)
            POLY_TRY(poly_op(p, z + i, mesh_num_add, x + i, y + i));
    } else if (route == routes + MULTIPLY) {
        POLY_TRY(poly_product(p, z, n, x, n, y, n));
    } else if (route == routes + RECIPROCAL) {
        POLY_TRY(reciprocal(p, x, n, z, p->cells));
    } else {
        POLY_TRY(differential(p, x, n, z, route == routes + LOGARITHM));
    }
    poly_measure(*value, z, n);
    return MESH_OK;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *inputs[] = {&in[0]->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    POLY_TRY(probe(route, inputs, req, &meta, &bound));
    POLY_TRY(mesh_api_admit(ctx, bound.work, bound.live_bytes));
    POLY_TRY(mesh_api_begin_kernel(ctx, bound.work));
    DensePoly p = {.ctx = ctx, .bits = meta.info.coefficient_bits_upper};
    MeshValue *value = NULL;
    MeshApiStatus status = compute(&p, route, in, &meta, &value);
    poly_close(&p);
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    mesh_api_end_kernel(ctx);
    return status;
}

const MeshNativeModule mesh_series_module = {
    routes, sizeof routes / sizeof routes[0], NULL, probe, run, NULL, NULL, NULL};
