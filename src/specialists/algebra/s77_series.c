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

static MeshApiStatus probe_metered(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const size_t n = in[0]->layout[MESH_VECTOR_LENGTH];
    size_t bits;
    POLY_TRY(poly_visit(ctx, 1));
    POLY_TRY(poly_bits(ctx, req, &bits));
    for (size_t i = 0; i < route->input_count; ++i) {
        POLY_TRY(poly_visit(ctx, 1));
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
    return poly_bound(ctx, out, n, workspace(route, n), ops, bound);
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    return probe_metered(NULL, route, in, req, out, bound);
}


/* If fg = 1 mod z^d, only the high part of fg is needed to compute
 * g' = g - g(fg-1) mod z^(2d). Keep the low d coefficients in place. */
static MeshApiStatus reciprocal(DensePoly *p, const MeshNum *f, size_t n, MeshNum *g, MeshNum *high)
{
    POLY_TRY(poly_visit(p->ctx, 1));
    if (mesh_num_is_zero(MESH_DOMAIN_Q, f))
        return MESH_GUARANTEE;
    POLY_TRY(poly_index(p, 1));
    POLY_TRY(poly_op(p, g, mesh_num_div, &p->index, f));
    for (size_t d = 1; d < n; d *= 2) {
        POLY_TRY(poly_visit(p->ctx, 1));
        const size_t len = n - d < d ? n - d : d;
        for (size_t i = 0; i < len; ++i) {
            POLY_TRY(poly_visit(p->ctx, 1));
            for (size_t j = 0; j < d; ++j) {
                POLY_TRY(poly_visit(p->ctx, 3));
                POLY_TRY(poly_accumulate(p, high + i, f + (d + i - j), g + j, false));
            }
        }
        for (size_t i = 0; i < len; ++i) {
            POLY_TRY(poly_visit(p->ctx, 1));
            for (size_t j = 0; j <= i; ++j) {
                POLY_TRY(poly_visit(p->ctx, 2));
                POLY_TRY(poly_accumulate(p, g + d + i, high + i - j, g + j, true));
            }
        }
        POLY_TRY(poly_reset(p, high, len));
    }
    return MESH_OK;
}

/* For g = log(f), z g' = (z f') / f. For g = exp(f), z g' = (z f') g.
 * In the latter recurrence only earlier coefficients of g are read. */
static MeshApiStatus differential(DensePoly *p, const MeshNum *f, size_t n, MeshNum *g, bool logarithm)
{
    MeshNum *weights = p->cells, *factor = g;
    if (logarithm) {
        POLY_TRY(poly_visit(p->ctx, 1));
        int64_t c;
        if (mesh_num_get_i64(MESH_DOMAIN_Q, f, &c) != MESH_OK || c != 1)
            return MESH_GUARANTEE;
        factor = weights + n;
        POLY_TRY(reciprocal(p, f, n, factor, weights));
    } else {
        POLY_TRY(poly_visit(p->ctx, 1));
        if (!mesh_num_is_zero(MESH_DOMAIN_Q, f))
            return MESH_GUARANTEE;
        POLY_TRY(mesh_num_u64(p->ctx, MESH_DOMAIN_Q, 1, g));
    }
    for (size_t k = 1; k < n; ++k) {
        POLY_TRY(poly_visit(p->ctx, 1));
        POLY_TRY(poly_index(p, k));
        POLY_TRY(poly_op(p, weights + k, mesh_num_mul, &p->index, f + k));
        for (size_t j = 1; j <= k; ++j) {
            POLY_TRY(poly_visit(p->ctx, 2));
            POLY_TRY(poly_accumulate(p, g + k, weights + j, factor + k - j, false));
        }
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
        for (size_t i = 0; i < n; ++i) {
            POLY_TRY(poly_visit(p->ctx, 1));
            POLY_TRY(poly_op(p, z + i, mesh_num_add, x + i, y + i));
        }
    } else if (route == routes + MULTIPLY) {
        POLY_TRY(poly_product(p, z, n, x, n, y, n));
    } else if (route == routes + RECIPROCAL) {
        POLY_TRY(reciprocal(p, x, n, z, p->cells));
    } else {
        POLY_TRY(differential(p, x, n, z, route == routes + LOGARITHM));
    }
    return poly_measure(*value, z, n);
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *inputs[] = {&in[0]->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    POLY_TRY(probe_metered(ctx, route, inputs, req, &meta, &bound));
    if (mesh_api_v2(ctx) && bound.work != SIZE_MAX)
        bound.work -= 2 * POLY_PROBE_WORK;
    const bool incremental = mesh_api_incremental(ctx);
    POLY_TRY(mesh_api_admit(ctx, incremental ? 1 : bound.work, bound.live_bytes));
    if (!incremental)
        POLY_TRY(mesh_api_begin_kernel(ctx, bound.work));
    if (mesh_api_v2(ctx))
        mesh_api_work_stage(ctx, "dense polynomial arithmetic");
    DensePoly p = {.ctx = ctx, .bits = meta.info.coefficient_bits_upper};
    MeshValue *value = NULL;
    MeshApiStatus status = compute(&p, route, in, &meta, &value);
    poly_close(&p);
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    if (!incremental)
        mesh_api_end_kernel(ctx);
    return status;
}

const MeshNativeModule mesh_series_module = {
    .routes = routes, .route_count = sizeof routes / sizeof routes[0],
    .probe = probe, .run = run, .probe_metered = probe_metered,
};
