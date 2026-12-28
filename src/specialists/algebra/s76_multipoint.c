/* S76. Balanced subproduct and remainder trees in ascending powers over Q.
 * Each node stores its monic polynomial, then its left and right subtrees.
 * The split is fixed by the count, so the immutable payload needs no links. */
#include "specialists/algebra/dense_poly.h"

#define TREE(op, n, first, result)                                                                          \
    {"S76", "S76.tree." op ".v1", "polynomial.tree_" op, n, {MESH_KIND_##first, MESH_KIND_NUM_VECTOR},    \
     MESH_KIND_##result, MESH_PRECISION_EXACT, &mesh_multipoint_module, false}

static const MeshBuiltinRoute routes[] = {
    TREE("build", 1, NUM_VECTOR, PRODUCT_TREE),
    TREE("evaluate", 2, PRODUCT_TREE, NUM_VECTOR),
    TREE("interpolate", 2, PRODUCT_TREE, NUM_VECTOR)};
#undef TREE

/* At each complete level all degrees sum to n. At the last level,
 * 2^h - n leaves have already terminated. Every node also stores its 1.
 * The probe bounds n by the space for at least n explicit MeshNum cells. */
static size_t tree_size(size_t n, size_t h)
{
    const size_t partial = n - (((size_t)1 << h) - n);
    return poly_sum(poly_sum(poly_mul(n, h), partial), 2 * n - 1);
}

static size_t workspace(const MeshBuiltinRoute *route, size_t n)
{
    /* One path of remainders uses n + ceil(n/2) + ... < 3n cells.
     * Interpolation retains an additional vector of barycentric weights. */
    if (route->output == MESH_KIND_PRODUCT_TREE)
        return 0;
    return poly_mul(!strcmp(route->operation_id, "polynomial.tree_interpolate") ? 4 : 3, n);
}

static MeshApiStatus probe_metered(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const size_t n = in[0]->layout[0];
    const bool build = route->output == MESH_KIND_PRODUCT_TREE;
    const bool interpolate = !strcmp(route->operation_id, "polynomial.tree_interpolate");
    size_t bits;
    POLY_TRY(poly_visit(ctx, 1));
    POLY_TRY(poly_bits(ctx, req, &bits));
    if (in[0]->info.domain != MESH_DOMAIN_Q || (!build && in[1]->info.domain != MESH_DOMAIN_Q))
        return MESH_UNSUPPORTED;
    if (!n)
        return MESH_INVALID;
    if (n > SIZE_MAX / sizeof(MeshNum))
        return MESH_BUDGET;
    /* Sum of left_degree * right_degree over all nodes is n(n-1)/2.
     * Allow a second quadratic pass for interpolating the weighted samples. */
    size_t ops = poly_mul(2, poly_mul(n, n - 1));
    size_t h;
    POLY_TRY(poly_log(ctx, n, &h));
    ops = poly_sum(ops, poly_mul(n, 2 * h + 5));
    if (build) {
        const size_t terms = tree_size(n, h);
        size_t bytes, heap;
        if (!mesh_api_mul_size(terms, sizeof(MeshNum), &bytes) ||
            !mesh_num_heap_bound(MESH_DOMAIN_Q, bits, terms, &heap))
            return MESH_BUDGET;
        *out = mesh_api_metadata(MESH_KIND_PRODUCT_TREE, bytes, 0, 0);
        out->layout[0] = n;
        out->info.terms_upper = terms;
        out->info.coefficient_bits_upper = bits;
        if (!mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes))
            return MESH_BUDGET;
    } else {
        const size_t m = in[1]->layout[MESH_VECTOR_LENGTH];
        if (!m || m > n || (interpolate && m != n))
            return MESH_INVALID;
        POLY_TRY(mesh_vector_metadata(MESH_DOMAIN_Q, n, bits, out));
        if (interpolate)
            ops = poly_mul(2, ops);
    }
    return poly_bound(ctx, out, n, workspace(route, n), ops, bound);
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    return probe_metered(NULL, route, in, req, out, bound);
}


static MeshApiStatus build_tree(DensePoly *p, MeshNum *tree, size_t n, const MeshNum *points)
{
    POLY_TRY(poly_visit(p->ctx, 1));
    if (n == 1) {
        POLY_TRY(mesh_num_neg(p->ctx, MESH_DOMAIN_Q, points, tree));
        return mesh_num_u64(p->ctx, MESH_DOMAIN_Q, 1, tree + 1);
    }
    const size_t l = n / 2, r = n - l;
    size_t h;
    POLY_TRY(poly_log(p->ctx, l, &h));
    MeshNum *left = tree + n + 1, *right = left + tree_size(l, h);
    POLY_TRY(build_tree(p, left, l, points));
    POLY_TRY(build_tree(p, right, r, points + l));
    return poly_product(p, tree, n + 1, left, l + 1, right, r + 1);
}

/* Monic long division needs no quotient array. Each leading coefficient
 * cancels exactly and can be dropped without multiplying it by one. */
static MeshApiStatus evaluate(DensePoly *p, const MeshNum *tree, size_t n, const MeshNum *f, size_t m,
                              MeshNum *samples, MeshNum *scratch)
{
    POLY_TRY(poly_visit(p->ctx, 1));
    if (m > n) {
        POLY_TRY(poly_reset(p, scratch, m));
        for (size_t i = 0; i < m; ++i) {
            POLY_TRY(poly_visit(p->ctx, 1));
            POLY_TRY(mesh_num_copy(p->ctx, f + i, scratch + i));
        }
        for (size_t i = m; i-- > n;) {
            POLY_TRY(poly_visit(p->ctx, 1));
            for (size_t j = 0; j < n; ++j) {
                POLY_TRY(poly_visit(p->ctx, 3)); /* visit and destination index */
                POLY_TRY(poly_accumulate(p, scratch + (i - n + j), scratch + i, tree + j, true));
            }
        }
        f = scratch;
        scratch += m;
        m = n;
    }
    if (n == 1)
        return mesh_num_copy(p->ctx, f, samples);
    const size_t l = n / 2;
    const MeshNum *left = tree + n + 1;
    size_t h;
    POLY_TRY(poly_log(p->ctx, l, &h));
    POLY_TRY(evaluate(p, left, l, f, m, samples, scratch));
    return evaluate(p, left + tree_size(l, h), n - l, f, m, samples + l, scratch);
}

/* Combine the two halves of sum_i w_i P(x)/(x-a_i). Child outputs
 * occupy disjoint slices while their temporary space can be reused. */
static MeshApiStatus combine(DensePoly *p, const MeshNum *tree, size_t n, const MeshNum *weights,
                             MeshNum *out, MeshNum *scratch)
{
    POLY_TRY(poly_visit(p->ctx, 1));
    POLY_TRY(poly_reset(p, out, n));
    if (n == 1)
        return mesh_num_copy(p->ctx, weights, out);
    const size_t l = n / 2, r = n - l;
    size_t h;
    POLY_TRY(poly_log(p->ctx, l, &h));
    const MeshNum *left = tree + n + 1, *right = left + tree_size(l, h);
    POLY_TRY(combine(p, left, l, weights, scratch, scratch + n));
    POLY_TRY(combine(p, right, r, weights + l, scratch + l, scratch + n));
    POLY_TRY(poly_product(p, out, n, scratch, l, right, r + 1));
    return poly_product(p, out, n, scratch + l, r, left, l + 1);
}

static MeshApiStatus interpolate(DensePoly *p, const MeshNum *tree, size_t n, const MeshNum *samples,
                                 MeshNum *out)
{
    MeshNum *weights = p->cells, *scratch = weights + n;
    for (size_t i = 0; i < n; ++i) {
        POLY_TRY(poly_visit(p->ctx, 2));
        POLY_TRY(poly_index(p, i + 1));
        POLY_TRY(poly_op(p, out + i, mesh_num_mul, &p->index, tree + i + 1));
    }
    POLY_TRY(evaluate(p, tree, n, out, n, weights, scratch));
    /* P'(a_i) is zero precisely when a_i occurs more than once. */
    for (size_t i = 0; i < n; ++i) {
        POLY_TRY(poly_visit(p->ctx, 2)); /* visit and duplicate-point test */
        if (mesh_num_is_zero(MESH_DOMAIN_Q, weights + i))
            return MESH_GUARANTEE;
        POLY_TRY(poly_op(p, weights + i, mesh_num_div, samples + i, weights + i));
    }
    return combine(p, tree, n, weights, out, scratch);
}

static MeshApiStatus compute(DensePoly *p, const MeshBuiltinRoute *route, const MeshValue *const *in,
                             const MeshMetadata *meta, MeshValue **value)
{
    const bool build = route->output == MESH_KIND_PRODUCT_TREE;
    const size_t n = in[0]->meta.layout[0];
    const MeshNum *data;
    POLY_TRY(poly_view(p, in[build ? 0 : 1], &data));
    if (build) {
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(p->ctx))
            mesh_recount_expected(meta->info.stored_bytes / sizeof(MeshNum));
#endif
        POLY_TRY(poly_visit(p->ctx, meta->info.terms_upper)); /* release visits */
        POLY_TRY(mesh_native_new(p->ctx, meta, meta->info.stored_bytes, value));
        MeshNum *tree = (*value)->data.native.payload;
        POLY_TRY(build_tree(p, tree, n, data));
        return poly_measure(*value, tree, meta->info.terms_upper);
    } else {
        if (in[0]->meta.info.coefficient_bits_upper > p->bits) {
            if (mesh_api_v2(p->ctx))
                mesh_api_resource_failure(p->ctx, MESH_RESOURCE_COEFFICIENT_WIDTH,
                                          in[0]->meta.info.coefficient_bits_upper, p->bits);
            return MESH_BUDGET;
        }
        const MeshNum *tree = in[0]->data.native.payload;
        MeshNum *result;
        POLY_TRY(poly_open(p, workspace(route, n)));
        POLY_TRY(poly_vector(p, meta, value, &result));
        if (!strcmp(route->operation_id, "polynomial.tree_interpolate"))
            POLY_TRY(interpolate(p, tree, n, data, result));
        else
            POLY_TRY(evaluate(p, tree, n, data, in[1]->meta.layout[MESH_VECTOR_LENGTH], result, p->cells));
        return poly_measure(*value, result, n);
    }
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

static void destroy(MeshValue *v)
{
    if (v->data.native.payload) {
        DensePoly p = {.ctx = v->context};
        poly_clear(&p, v->data.native.payload, v->meta.info.terms_upper);
    }
}

const MeshNativeModule mesh_multipoint_module = {
    .routes = routes, .route_count = sizeof routes / sizeof routes[0],
    .probe = probe, .run = run, .probe_metered = probe_metered,
    .destroy = destroy,
};
