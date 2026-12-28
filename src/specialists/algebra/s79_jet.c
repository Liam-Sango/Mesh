/* S79. Taylor coefficients, not derivatives, in the S91 graded basis.
 * Layout slots hold dimension, order and basis size. Coefficient width
 * also covers numerators lifted to one common denominator for the jet. */
#include "core/vector.h"
#include "specialists/process/moments.h"
#include <string.h>

#define Q MESH_DOMAIN_Q

enum JetOperation { BUILD, ADD, MULTIPLY, RECIPROCAL, COMPOSE, DERIVATIVE };
#define JET_ROUTE(op, n, a, b, out)                                                                          \
    {"S79", "S79.jet." op ".v1", "jet." op, n, {MESH_KIND_##a, MESH_KIND_##b}, MESH_KIND_##out,             \
     MESH_PRECISION_EXACT, &mesh_jet_module, false}

static const MeshBuiltinRoute routes[] = {
    [BUILD] = JET_ROUTE("build", 1, NUM_VECTOR, NUM_VECTOR, JET),
    [ADD] = JET_ROUTE("add", 2, JET, JET, JET),
    [MULTIPLY] = JET_ROUTE("multiply", 2, JET, JET, JET),
    [RECIPROCAL] = JET_ROUTE("reciprocal", 1, JET, JET, JET),
    [COMPOSE] = JET_ROUTE("compose", 2, JET, JET, JET),
    [DERIVATIVE] = JET_ROUTE("derivative", 1, JET, JET, NUM_Q)
};
#undef JET_ROUTE

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const enum JetOperation op = (enum JetOperation)(route - routes);
    const MeshMetadata *a = in[0], *b = route->input_count == 2 ? in[1] : NULL;
    size_t d = a->layout[0], p = a->layout[1], n = a->layout[2];
    size_t bits = a->info.coefficient_bits_upper;
    if (op == BUILD) {
        const MeshAttr *dim = mesh_native_attr(req, "dimensions", MESH_ATTR_U64);
        const MeshAttr *order = mesh_native_attr(req, "order", MESH_ATTR_U64);
        if (a->info.domain != Q)
            return MESH_UNSUPPORTED;
        if (!dim || !order || req->attr_count != 2 || !dim->as.u64 ||
            dim->as.u64 > SIZE_MAX || order->as.u64 > SIZE_MAX)
            return MESH_INVALID;
        d = (size_t)dim->as.u64;
        p = (size_t)order->as.u64;
        n = mesh_multi_index_count(d, p);
        if (n == SIZE_MAX)
            return MESH_BUDGET;
        if (n != a->layout[MESH_VECTOR_LENGTH])
            return MESH_INVALID;
        /* Each lifted numerator contains its own numerator and at most
         * n-1 other denominators. One-bit denominators are all units. */
        bits = bits > 1 ? moment_mul(bits, n) : 1;
    } else if (op == DERIVATIVE || op == COMPOSE) {
        const MeshAttr *at = mesh_native_attr(req, op == COMPOSE ? "axis" : "index", MESH_ATTR_U64);
        if (!at || req->attr_count != 1 || at->as.u64 >= (op == COMPOSE ? d : n))
            return MESH_INVALID;
    } else if (req->attr_count)
        return MESH_INVALID;
    if (b && (d != b->layout[0] || p != b->layout[1]))
        return MESH_INVALID;

    size_t ops = n, cells = 3, extra = 0, indexing = 0;
    const size_t other = b ? b->info.coefficient_bits_upper : 0;
    const size_t log_n = mesh_api_ceil_log2(n);
    if (op == ADD)
        bits = moment_add(moment_add(bits, other), 1);
    if (op == DERIVATIVE) {
        bits = moment_add(bits, moment_mul(p, mesh_api_ceil_log2(p ? p : 1)));
        ops = moment_add(1, moment_mul(2, p));
        extra = moment_mul(d, sizeof(uint64_t));
        indexing = moment_mul(n, d);
    }
    if (op == MULTIPLY || op == RECIPROCAL || op == COMPOSE) {
        size_t pairs = moment_mul(n, n);
        if (op == RECIPROCAL) {
            /* For f=A/D, the common denominator of inverse terms through
             * degree p divides A[0]^(p+1). Include the intermediate f*g
             * and at most n choices per factor in the geometric expansion. */
            bits = moment_mul(moment_add(p, 2), moment_add(bits, moment_add(log_n, 1)));
        } else if (op == COMPOSE) {
            /* Horner stages multiply by g at most p times. Each output
             * coefficient sums at most n products in a stage plus f's term. */
            bits = moment_add(bits, moment_mul(p, moment_add(other, moment_add(log_n, 1))));
            pairs = moment_mul(pairs, moment_add(p, 1));
            cells = moment_add(cells, n);
        } else
            bits = moment_add(moment_add(bits, other), log_n);
        ops = moment_mul(4, pairs);
        extra = moment_mul(moment_mul(moment_add(n, 1), d), sizeof(uint64_t));
        indexing = moment_mul(pairs, moment_mul(d, moment_add(1, p < d ? p : d)));
    }
    if (bits == SIZE_MAX || extra == SIZE_MAX || indexing == SIZE_MAX || ops == SIZE_MAX)
        return MESH_BUDGET;
    if (op == DERIVATIVE) {
        *out = mesh_native_scalar_metadata(Q, bits);
        if (!out->info.bounds_known)
            return MESH_BUDGET;
    } else {
        MeshApiStatus s = moment_metadata(MESH_KIND_JET, d, p, bits, 0, out);
        if (s != MESH_OK)
            return s;
    }
    MeshApiStatus s = moment_bound(out, ops, cells, extra, bound);
    if (s != MESH_OK)
        return s;
    bound->work = moment_add(bound->work, moment_mul(32, indexing));
    return bound->work == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

static void destroy(MeshValue *v)
{
    if (v->data.native.payload)
        moment_clear(v->context, v->data.native.payload, v->meta.layout[2]);
}

static MeshApiStatus build(MeshContext *ctx, const MeshValue *v, MeshNum *dst)
{
    size_t n;
    const uint64_t *ids;
    const MeshNum *src;
    MeshApiStatus s = mesh_vector_view(v, &n, &ids, &src);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < n && s == MESH_OK; ++i) {
        if (ids[i] != i)
            return MESH_INVALID;
        s = mesh_num_copy(ctx, src + i, dst + i);
    }
    return s;
}

#include "specialists/algebra/jet.h"

/* Horner in one variable, with the other variables left in the coefficient
 * ring. Zero constant term ensures discarded monomials stay above order p. */
static MeshApiStatus compose(MeshContext *ctx, size_t d, size_t p, size_t n, uint64_t *basis,
                             size_t axis, const MeshNum *f, const MeshNum *g, MeshNum *dst)
{
    if (g[0].numerator.sign)
        return MESH_INVALID;
    void *scratch = NULL;
    size_t bytes = n * sizeof(MeshNum);
    MeshApiStatus s = mesh_api_alloc(ctx, bytes, &scratch);
    if (s != MESH_OK)
        return s;
    MeshNum *temp = scratch;
    memset(temp, 0, bytes);
    for (size_t k = p + 1; k && s == MESH_OK;) {
        --k;
        if (k != p) {
            s = convolution(ctx, d, n, basis, dst, g, temp, false);
            moment_clear(ctx, dst, n);
            memcpy(dst, temp, bytes);
            memset(temp, 0, bytes);
        }
        for (size_t i = 0; i < n && s == MESH_OK; ++i) {
            uint64_t *alpha = basis + i * d;
            if (alpha[axis] != k)
                continue;
            alpha[axis] = 0;
            size_t rank = mesh_multi_index_rank(alpha, d);
            alpha[axis] = k;
            MeshNum value = {0};
            s = mesh_num_add(ctx, Q, dst + rank, f + i, &value);
            if (s == MESH_OK) {
                mesh_num_clear(ctx, dst + rank);
                dst[rank] = value;
            }
        }
    }
    mesh_api_free(ctx, scratch, bytes);
    return s;
}

static MeshApiStatus derivative(MeshContext *ctx, size_t d, size_t index,
                                const MeshNum *f, MeshValue **out)
{
    void *buffer = NULL;
    const size_t bytes = d * sizeof(uint64_t);
    MeshApiStatus s = mesh_api_alloc(ctx, bytes, &buffer);
    if (s != MESH_OK)
        return s;
    uint64_t *alpha = buffer;
    memset(alpha, 0, bytes);
    for (size_t i = 0; i < index; ++i)
        mesh_multi_index_next(alpha, d);

    /* alpha! is a product of factorials, not the total-degree factorial. */
    MeshNum value = {0};
    s = mesh_num_copy(ctx, f + index, &value);
    for (size_t i = 0; i < d && s == MESH_OK; ++i)
        for (uint64_t j = 2; j <= alpha[i] && s == MESH_OK; ++j) {
            MeshNum factor = {0}, product = {0};
            s = mesh_num_u64(ctx, Q, j, &factor);
            if (s == MESH_OK)
                s = mesh_num_mul(ctx, Q, &value, &factor, &product);
            mesh_num_clear(ctx, &factor);
            mesh_num_clear(ctx, &value);
            value = product;
        }
    if (s == MESH_OK)
        s = mesh_native_number(ctx, Q, &value, out);
    mesh_num_clear(ctx, &value);
    mesh_api_free(ctx, buffer, bytes);
    return s;
}

static MeshApiStatus compute(MeshContext *ctx, enum JetOperation op, const MeshValue *const *in,
                             const MeshRequest *req, MeshValue *v)
{
    MeshNum *dst = v->data.native.payload;
    if (op == BUILD)
        return build(ctx, in[0], dst);

    const MeshNum *a = in[0]->data.native.payload;
    const MeshNum *b = op == RECIPROCAL ? dst : in[1]->data.native.payload;
    const size_t d = v->meta.layout[0], p = v->meta.layout[1], n = v->meta.layout[2];
    MeshApiStatus s = MESH_OK;
    if (op == ADD) {
        for (size_t i = 0; i < n && s == MESH_OK; ++i)
            s = mesh_num_add(ctx, Q, a + i, b + i, dst + i);
        return s;
    }
    if (op == RECIPROCAL && !a[0].numerator.sign)
        return MESH_INVALID;
    const size_t bytes = (n + 1) * d * sizeof(uint64_t);
    void *buffer = NULL;
    s = mesh_api_alloc(ctx, bytes, &buffer);
    if (s != MESH_OK)
        return s;
    uint64_t *basis = buffer;
    memset(basis, 0, d * sizeof *basis);
    for (size_t i = 1; i < n; ++i) {
        memcpy(basis + i * d, basis + (i - 1) * d, d * sizeof *basis);
        mesh_multi_index_next(basis + i * d, d);
    }
    if (op == COMPOSE) {
        const MeshAttr *axis = mesh_native_attr(req, "axis", MESH_ATTR_U64);
        s = compose(ctx, d, p, n, basis, (size_t)axis->as.u64, a, b, dst);
    } else
        s = convolution(ctx, d, n, basis, a, b, dst, op == RECIPROCAL);
    mesh_api_free(ctx, buffer, bytes);
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *meta[] = {&in[0]->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata result;
    MeshApiBound bound = {0};
    MeshApiStatus s = probe(route, meta, req, &result, &bound);
    if (s == MESH_OK)
        s = moment_begin(ctx, &result, &bound);
    if (s != MESH_OK)
        return s;
    const enum JetOperation op = (enum JetOperation)(route - routes);
    if (op == DERIVATIVE) {
        const MeshAttr *index = mesh_native_attr(req, "index", MESH_ATTR_U64);
        s = derivative(ctx, meta[0]->layout[0], (size_t)index->as.u64, in[0]->data.native.payload, out);
    } else {
        MeshValue *v = NULL;
        s = mesh_native_new(ctx, &result, result.info.stored_bytes, &v);
        if (s == MESH_OK)
            s = compute(ctx, op, in, req, v);
        if (s == MESH_OK)
            *out = v;
        else
            mesh_value_release(v);
    }
    mesh_api_end_kernel(ctx);
    return s;
}

const MeshNativeModule mesh_jet_module = {
    .routes = routes, .route_count = sizeof routes / sizeof routes[0],
    .probe = probe, .run = run, .destroy = destroy
};
