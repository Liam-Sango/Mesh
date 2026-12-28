/* S79. Taylor coefficients, not derivatives, in the S91 graded basis.
 * Layout slots hold dimension, order and basis size. Coefficient width
 * also covers numerators lifted to one common denominator for the jet. */
#include "core/vector.h"
#include "specialists/algebra/jet.h"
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

static size_t jet_probe_work(enum JetOperation op)
{
    /* A representable binomial has min(d,p) < size_t bits, since otherwise
     * choose(d+p, min(d,p)) >= choose(2*bits, bits) >= 2^bits. At step j
     * the Euclidean divisor starts at j and strictly decreases. */
    const size_t bits = sizeof(size_t) * CHAR_BIT;
    return POLY_PROBE_WORK + (op == BUILD ? 3 + bits * (8 + 2 * bits) : 0);
}

static MeshApiStatus probe_metered(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const enum JetOperation op = (enum JetOperation)(route - routes);
    const MeshMetadata *a = in[0], *b = route->input_count == 2 ? in[1] : NULL;
    size_t d = a->layout[0], p = a->layout[1], n = a->layout[2];
    size_t bits = a->info.coefficient_bits_upper;
    POLY_TRY(poly_visit(ctx, 1));
    if (op == BUILD) {
        if (req->attr_count != 2)
            return a->info.domain != Q ? MESH_UNSUPPORTED : MESH_INVALID;
        const MeshAttr *dim, *order;
        POLY_TRY(poly_attr(ctx, req, "dimensions", &dim));
        POLY_TRY(poly_attr(ctx, req, "order", &order));
        if (a->info.domain != Q)
            return MESH_UNSUPPORTED;
        if (!dim || !order || !dim->as.u64 ||
            dim->as.u64 > SIZE_MAX || order->as.u64 > SIZE_MAX)
            return MESH_INVALID;
        d = (size_t)dim->as.u64;
        p = (size_t)order->as.u64;
        POLY_TRY(jet_count(ctx, d, p, &n));
        if (n == SIZE_MAX)
            return MESH_BUDGET;
        if (n != a->layout[MESH_VECTOR_LENGTH])
            return MESH_INVALID;
        /* Each lifted numerator contains its own numerator and at most
         * n-1 other denominators. One-bit denominators are all units. */
        bits = bits > 1 ? moment_mul(bits, n) : 1;
    } else if (op == DERIVATIVE || op == COMPOSE) {
        if (req->attr_count != 1)
            return MESH_INVALID;
        const MeshAttr *at;
        POLY_TRY(poly_attr(ctx, req, op == COMPOSE ? "axis" : "index", &at));
        if (!at || at->as.u64 >= (op == COMPOSE ? d : n))
            return MESH_INVALID;
    } else if (req->attr_count)
        return MESH_INVALID;
    if (b && (d != b->layout[0] || p != b->layout[1]))
        return MESH_INVALID;

    size_t ops = n, cells = 3, extra = 0, indexing = 0;
    const size_t other = b ? b->info.coefficient_bits_upper : 0;
    size_t log_n;
    POLY_TRY(poly_log(ctx, n, &log_n));
    if (op == ADD)
        bits = moment_add(moment_add(bits, other), 1);
    if (op == DERIVATIVE) {
        size_t log_p;
        POLY_TRY(poly_log(ctx, p ? p : 1, &log_p));
        bits = moment_add(bits, moment_mul(p, log_p));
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
    if (bits == SIZE_MAX || extra == SIZE_MAX || indexing == SIZE_MAX ||
        (ops == SIZE_MAX && !mesh_api_incremental(ctx)))
        return MESH_BUDGET;
    if (op == DERIVATIVE) {
        *out = mesh_native_scalar_metadata(Q, bits);
        if (!out->info.bounds_known)
            return MESH_BUDGET;
    } else if (mesh_api_v2(ctx)) {
        size_t bytes, heap;
        if (!mesh_api_mul_size(n, sizeof(MeshNum), &bytes) ||
            !mesh_num_heap_bound(Q, bits, n, &heap))
            return MESH_BUDGET;
        *out = mesh_api_metadata(MESH_KIND_JET, bytes, 0, 0);
        out->layout[0] = d;
        out->layout[1] = p;
        out->layout[2] = n;
        out->info.domain = Q;
        out->info.terms_upper = n;
        out->info.coefficient_bits_upper = bits;
        if (!mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes))
            return MESH_BUDGET;
    } else {
        MeshApiStatus s = moment_metadata(MESH_KIND_JET, d, p, bits, 0, out);
        if (s != MESH_OK)
            return s;
    }
    if (mesh_api_incremental(ctx)) {
        /* Separate pricing overflow from the storage checks in moment_bound.
         * The storage envelope is identical to that function's Q envelope. */
        size_t unit, scratch, heap;
        if (!poly_number_bound(ctx, bits, &unit, &scratch) ||
            !mesh_num_heap_bound(Q, bits, cells, &heap))
            return MESH_BUDGET;
        extra = moment_add(extra, moment_add(heap, moment_mul(cells, sizeof(MeshNum))));
        bound->live_bytes = moment_add(out->retained_bytes, moment_add(extra, moment_mul(2, scratch)));
        if (bound->live_bytes == SIZE_MAX)
            return MESH_BUDGET;
        bound->work = moment_add(moment_mul(unit, ops), moment_mul(4, bound->live_bytes));
    } else {
        POLY_TRY(moment_bound(out, ops, cells, extra, bound));
    }
    bound->work = moment_add(bound->work, moment_mul(32, indexing));
    if (mesh_api_v2(ctx))
        bound->work = moment_add(bound->work, 2 * jet_probe_work(op));
    return bound->work == SIZE_MAX && !mesh_api_incremental(ctx) ? MESH_BUDGET : MESH_OK;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    return probe_metered(NULL, route, in, req, out, bound);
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
        POLY_TRY(poly_visit(ctx, 2));
        if (ids[i] != i)
            return MESH_INVALID;
        s = mesh_num_copy(ctx, src + i, dst + i);
    }
    return s;
}

/* Horner in one variable, with the other variables left in the coefficient
 * ring. Zero constant term ensures discarded monomials stay above order p. */
static MeshApiStatus compose(MeshContext *ctx, size_t d, size_t p, size_t n, uint64_t *basis,
                             size_t axis, const MeshNum *f, const MeshNum *g, MeshNum *dst)
{
    POLY_TRY(poly_visit(ctx, 1));
    if (g[0].numerator.sign)
        return MESH_INVALID;
    void *scratch = NULL;
    size_t bytes = n * sizeof(MeshNum);
    MeshApiStatus s = mesh_api_alloc(ctx, bytes, &scratch);
    if (s != MESH_OK)
        return s;
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx))
        mesh_recount_expected((sizeof(MeshNum) * n + 3) / 4 + n);
#endif
    s = poly_pass(ctx, bytes, n, 1);
    if (s != MESH_OK) {
        mesh_api_free(ctx, scratch, bytes);
        return s;
    }
    MeshNum *temp = memset(scratch, 0, bytes);
    for (size_t k = p + 1; k && s == MESH_OK;) {
        s = poly_visit(ctx, 2);
        if (s != MESH_OK)
            break;
        --k;
        if (k != p) {
            s = jet_convolution(ctx, d, n, basis, dst, g, temp, false, true);
#ifdef MESH_BENCH_RECOUNT
            if (s == MESH_OK && mesh_api_v2(ctx))
                mesh_recount_expected(n + 2 * ((sizeof(MeshNum) * n + 3) / 4));
#endif
            if (s == MESH_OK)
                s = poly_pass(ctx, bytes, n, 2);
            if (s != MESH_OK)
                break;
            moment_clear(ctx, dst, n);
            memcpy(dst, temp, bytes);
            memset(temp, 0, bytes);
        }
        for (size_t i = 0; i < n && s == MESH_OK; ++i) {
            s = poly_visit(ctx, 2);
            if (s != MESH_OK)
                break;
            uint64_t *alpha = basis + i * d;
            if (alpha[axis] != k)
                continue;
            alpha[axis] = 0;
            size_t rank;
            s = jet_rank(ctx, alpha, d, &rank);
            alpha[axis] = k;
            if (s != MESH_OK)
                break;
            MeshNum value = {0};
            s = mesh_num_add(ctx, Q, dst + rank, f + i, &value);
            if (s == MESH_OK) {
                mesh_num_clear(ctx, dst + rank);
                dst[rank] = value;
            }
        }
    }
    if (s != MESH_OK)
        moment_clear(ctx, temp, n);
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
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx))
        mesh_recount_expected(d * (sizeof *alpha / 4));
#endif
    s = poly_pass(ctx, bytes, 0, 1);
    if (s == MESH_OK)
        memset(alpha, 0, bytes);
    for (size_t i = 0; i < index && s == MESH_OK; ++i) {
        s = poly_visit(ctx, 1);
        if (s == MESH_OK)
            s = jet_next(ctx, alpha, d);
    }

    /* alpha! is a product of factorials, not the total-degree factorial. */
    MeshNum value = {0};
    if (s == MESH_OK)
        s = mesh_num_copy(ctx, f + index, &value);
    for (size_t i = 0; i < d && s == MESH_OK; ++i) {
        s = poly_visit(ctx, 1);
        for (uint64_t j = 2; s == MESH_OK && j <= alpha[i]; ++j) {
            s = poly_visit(ctx, 1);
            if (s != MESH_OK)
                break;
            MeshNum factor = {0}, product = {0};
            s = mesh_num_u64(ctx, Q, j, &factor);
            if (s == MESH_OK)
                s = mesh_num_mul(ctx, Q, &value, &factor, &product);
            mesh_num_clear(ctx, &factor);
            mesh_num_clear(ctx, &value);
            value = product;
        }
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
        for (size_t i = 0; i < n && s == MESH_OK; ++i) {
            s = poly_visit(ctx, 1);
            if (s == MESH_OK)
                s = mesh_num_add(ctx, Q, a + i, b + i, dst + i);
        }
        return s;
    }
    if (op == RECIPROCAL) {
        POLY_TRY(poly_visit(ctx, 1));
        if (!a[0].numerator.sign)
            return MESH_INVALID;
    }
    const size_t bytes = (n + 1) * d * sizeof(uint64_t);
    void *buffer = NULL;
    s = mesh_api_alloc(ctx, bytes, &buffer);
    if (s != MESH_OK)
        return s;
    uint64_t *basis = buffer;
    const size_t row_bytes = d * sizeof *basis;
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx))
        mesh_recount_expected(d * (sizeof *basis / 4));
#endif
    s = poly_pass(ctx, row_bytes, 0, 1);
    if (s == MESH_OK)
        memset(basis, 0, row_bytes);
    for (size_t i = 1; i < n && s == MESH_OK; ++i) {
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(ctx))
            mesh_recount_expected(1 + d * (sizeof *basis / 4));
#endif
        s = poly_pass(ctx, row_bytes, 1, 1);
        if (s == MESH_OK) {
            memcpy(basis + i * d, basis + (i - 1) * d, row_bytes);
            s = jet_next(ctx, basis + i * d, d);
        }
    }
    if (s == MESH_OK && op == COMPOSE) {
        const MeshAttr *axis;
        s = poly_attr(ctx, req, "axis", &axis);
        if (s == MESH_OK)
            s = compose(ctx, d, p, n, basis, (size_t)axis->as.u64, a, b, dst);
    } else if (s == MESH_OK)
        s = jet_convolution(ctx, d, n, basis, a, b, dst, op == RECIPROCAL, true);
    mesh_api_free(ctx, buffer, bytes);
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *meta[] = {&in[0]->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata result;
    MeshApiBound bound = {0};
    POLY_TRY(probe_metered(ctx, route, meta, req, &result, &bound));
    const enum JetOperation op = (enum JetOperation)(route - routes);
    if (mesh_api_v2(ctx) && bound.work != SIZE_MAX)
        bound.work -= 2 * jet_probe_work(op);
    const bool incremental = mesh_api_incremental(ctx);
    if (incremental) {
        POLY_TRY(mesh_api_check_metadata(ctx, &result));
        POLY_TRY(mesh_api_admit_phase(ctx, bound.work, bound.live_bytes));
    } else {
        POLY_TRY(moment_begin(ctx, &result, &bound));
    }
    if (mesh_api_v2(ctx))
        mesh_api_work_stage(ctx, "jet arithmetic");
    MeshApiStatus s;
    if (op == DERIVATIVE) {
        const MeshAttr *index;
        s = poly_attr(ctx, req, "index", &index);
        if (s == MESH_OK)
            s = derivative(ctx, meta[0]->layout[0], (size_t)index->as.u64, in[0]->data.native.payload, out);
    } else {
        MeshValue *v = NULL;
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(ctx))
            mesh_recount_expected(result.info.stored_bytes / sizeof(MeshNum));
#endif
        s = poly_visit(ctx, result.layout[2]); /* destruction visits */
        if (s == MESH_OK)
            s = mesh_native_new(ctx, &result, result.info.stored_bytes, &v);
        if (s == MESH_OK)
            s = compute(ctx, op, in, req, v);
        if (s == MESH_OK)
            *out = v;
        else
            mesh_value_release(v);
    }
    if (!incremental)
        mesh_api_end_kernel(ctx);
    return s;
}

const MeshNativeModule mesh_jet_module = {
    .routes = routes, .route_count = sizeof routes / sizeof routes[0],
    .probe = probe, .run = run, .destroy = destroy, .probe_metered = probe_metered
};
