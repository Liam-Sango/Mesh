/* Dispatch polynomial and continuous function operations. Precision follows the coefficient
 * domain, including interval-valued results. */
#include "specialists/algebra/polynomial_module.h"

bool mesh_polynomial_polynomial_domain(MeshDomain domain)
{
    return domain == MESH_DOMAIN_Z || domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_INTERVAL;
}

MeshPrecision mesh_polynomial_domain_precision(MeshDomain domain)
{
    return domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
}

bool mesh_polynomial_is_op(const MeshRequest *request, const char *id)
{
    return strcmp(request->operation_id, id) == 0;
}

static MeshApiStatus axis_continuous(const MeshValue *value, const char *space, size_t i, MeshAxisGroup *out)
{
    if (strcmp(space, "domain"))
        return MESH_INVALID;
    if (value->meta.kind == MESH_KIND_UNIVARIATE) {
        if (i != 0)
            return MESH_RANGE;
        *out = (MeshAxisGroup){0, 1, 0};
        return MESH_OK;
    }
    if (i >= value->meta.layout[MESH_CONTINUOUS_AXES])
        return MESH_RANGE;
    *out = (MeshAxisGroup){mesh_polynomial_continuous_view(value).axis_ids[i], 1, 0};
    return MESH_OK;
}

#define R(ID, IMPL, OP, N, A, B, C, O, G)                                                                    \
    {ID,                                                                                                     \
     IMPL,                                                                                                   \
     OP,                                                                                                     \
     N,                                                                                                      \
     {MESH_KIND_##A, MESH_KIND_##B, MESH_KIND_##C},                                                          \
     MESH_KIND_##O,                                                                                          \
     MESH_PRECISION_##G,                                                                                     \
     &mesh_polynomial_module,                                                                                \
     false}

static const MeshBuiltinRoute routes[] = {
    R("S25", "S25.poly.evaluate.v1", "polynomial.evaluate", 2, UNIVARIATE, NUM_Q, I64, NUM_Q, EXACT),
    R("S25", "S25.poly.evaluate.interval.v1", "polynomial.evaluate", 2, UNIVARIATE, INTERVAL, I64, INTERVAL,
      ENCLOSED),
    R("S25", "S25.poly.add.v1", "math.add", 2, UNIVARIATE, UNIVARIATE, I64, UNIVARIATE, EXACT),
    R("S25", "S25.poly.multiply.v1", "math.multiply", 2, UNIVARIATE, UNIVARIATE, I64, UNIVARIATE, EXACT),
    R("S25", "S25.poly.derivative.v1", "calculus.partial", 1, UNIVARIATE, I64, I64, UNIVARIATE, EXACT),
    R("S25", "S25.poly.integral.v1", "calculus.definite_integral", 3, UNIVARIATE, NUM_Q, NUM_Q, NUM_Q, EXACT),
    R("S25", "S25.poly.integral.interval.v1", "calculus.definite_integral", 3, UNIVARIATE, INTERVAL, INTERVAL,
      INTERVAL, ENCLOSED),
    R("S26", "S26.cp.evaluate.v1", "function.evaluate", 2, CONTINUOUS_CP, NUM_VECTOR, I64, NUM_Q, EXACT),
    R("S26", "S26.cp.add.v1", "function.add", 2, CONTINUOUS_CP, CONTINUOUS_CP, I64, CONTINUOUS_CP, EXACT),
    R("S26", "S26.cp.multiply.v1", "function.multiply", 2, CONTINUOUS_CP, CONTINUOUS_CP, I64, CONTINUOUS_CP,
      EXACT),
    R("S26", "S26.cp.derivative.v1", "calculus.partial", 1, CONTINUOUS_CP, I64, I64, CONTINUOUS_CP, EXACT),
    R("S26", "S26.cp.integral.v1", "calculus.box_integral", 3, CONTINUOUS_CP, NUM_VECTOR, NUM_VECTOR, NUM_Q,
      EXACT),
};
#undef R

static MeshApiStatus polynomial_import_value(MeshContext *ctx, const char *id, const void *input, size_t size,
                                  MeshValue **out)
{
    if (!strcmp(id, "polynomial.univariate@1"))
        return size == sizeof(MeshUnivariateInput) ? mesh_polynomial_import(ctx, input, out) : MESH_INVALID;
    if (!strcmp(id, "function.continuous_cp@1"))
        return size == sizeof(MeshContinuousCpInput) ? mesh_polynomial_import_continuous(ctx, input, out)
                                                     : MESH_INVALID;
    return MESH_UNSUPPORTED;
}

static MeshApiStatus polynomial_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *request, MeshMetadata *out, MeshApiBound *bound)
{
    return route->inputs[0] == MESH_KIND_UNIVARIATE
               ? mesh_polynomial_probe_univariate(route, in, request, out, bound)
               : mesh_polynomial_probe_continuous(route, in, request, out, bound, false);
}

static MeshApiStatus polynomial_probe_v2(MeshContext *ctx, const MeshBuiltinRoute *route,
                                         const MeshMetadata *const *in, const MeshRequest *request,
                                         MeshMetadata *out, MeshApiBound *bound)
{
    (void)ctx;
    const MeshApiStatus status = route->inputs[0] == MESH_KIND_CONTINUOUS_CP
                                     ? mesh_polynomial_probe_continuous(route, in, request, out, bound, true)
                                     : polynomial_probe(route, in, request, out, bound);
#if SIZE_MAX == UINT32_MAX
    /* Sampling a continuous CP model only computes checked bounds in the
     * probe. Its legacy budget status means a bound exceeded size_t. */
    if (status == MESH_BUDGET && route->inputs[0] == MESH_KIND_CONTINUOUS_CP &&
        route->output != MESH_KIND_CONTINUOUS_CP)
        return MESH_RANGE;
#endif
    return status;
}

static MeshApiStatus polynomial_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                    const MeshValue *const *in, const MeshRequest *request, MeshValue **out)
{
    return route->inputs[0] == MESH_KIND_UNIVARIATE
               ? mesh_polynomial_run_univariate(ctx, route, in, request, out)
               : mesh_polynomial_run_continuous(ctx, route, in, request, out);
}

static void polynomial_destroy(MeshValue *value)
{
    if (value->meta.kind == MESH_KIND_UNIVARIATE)
        mesh_polynomial_clear_poly(value);
    else
        mesh_polynomial_clear_continuous(value);
}

const MeshNativeModule mesh_polynomial_module = {
    .routes = routes,
    .route_count = sizeof routes / sizeof routes[0],
    .import = polynomial_import_value,
    .probe = polynomial_probe,
    .probe_metered = polynomial_probe_v2,
    .run = polynomial_run,
    .axis = axis_continuous,
    .destroy = polynomial_destroy,
};
