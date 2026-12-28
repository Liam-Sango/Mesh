/* S99. A support observation owns both h_P(u) and u. This makes scalar
 * additions and maxima conditional on equality of the directions, and
 * lets an affine lift verify the pullback used in the child query. */
#include "specialists/linear/lp.h"

#include <string.h>

#define Q MESH_DOMAIN_Q
#define ROUTE(NAME, N, A, B, C, OUT) \
    {"S99", "S99.support." #NAME ".v1", "support." #NAME, N, \
     {MESH_KIND_##A, MESH_KIND_##B, MESH_KIND_##C}, MESH_KIND_##OUT, \
     MESH_PRECISION_EXACT, &mesh_support_module, false}

static const MeshBuiltinRoute routes[] = {
    ROUTE(vertices, 2, NUM_VECTOR, NUM_VECTOR, NUM_VECTOR, SUPPORT),
    ROUTE(bounded, 2, NUM_VECTOR, NUM_VECTOR, NUM_VECTOR, SUPPORT),
    ROUTE(sum, 2, SUPPORT, SUPPORT, SUPPORT, SUPPORT),
    ROUTE(hull, 2, SUPPORT, SUPPORT, SUPPORT, SUPPORT),
    ROUTE(pullback, 2, NUM_VECTOR, NUM_VECTOR, NUM_VECTOR, NUM_VECTOR),
    ROUTE(affine, 3, SUPPORT, NUM_VECTOR, NUM_VECTOR, SUPPORT),
    ROUTE(value, 1, SUPPORT, SUPPORT, SUPPORT, NUM_Q)
};
#undef ROUTE

typedef struct {
    MeshNum value;
    MeshNum direction[];
} Support;

static void destroy(MeshValue *v)
{
    Support *p = v->data.native.payload;
    if (p) {
        mesh_num_clear(v->context, &p->value);
        dense_clear(v->context, p->direction, v->meta.layout[0]);
    }
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    size_t bits = 1;
    for (size_t i = 0; i < route->input_count; ++i) {
        if (in[i]->info.domain != Q)
            return MESH_UNSUPPORTED;
        if (in[i]->info.coefficient_bits_upper > bits)
            bits = in[i]->info.coefficient_bits_upper;
    }
    if (route->output == MESH_KIND_NUM_Q) {
        *out = mesh_native_scalar_metadata(Q, bits);
        return dense_bound(out, bits, 2, 0, bound);
    }
    const size_t last = route->input_count - 1;
    const bool pair = in[last]->kind == MESH_KIND_SUPPORT;
    const size_t d = pair ? in[last]->layout[0] : in[last]->layout[MESH_VECTOR_LENGTH];
    const size_t length = pair ? d : in[last - 1]->layout[MESH_VECTOR_LENGTH];
    if (!d || !length)
        return MESH_INVALID;
    size_t steps, scratch = 0;
    if (!mesh_api_add_size(length, d, &steps) || !mesh_api_mul_size(steps, 8, &steps))
        return MESH_RANGE;
    if (!strcmp(route->operation_id, "support.bounded")) {
        MeshLpPlan plan;
        MeshApiStatus s = mesh_lp_plan(in[0], in[1], &plan);
        if (s != MESH_OK)
            return s;
        if (!mesh_api_add_size(steps, plan.steps, &steps))
            return MESH_RANGE;
        bits = plan.bits;
        scratch = plan.cells;
    } else if (pair) {
        if (in[0]->layout[0] != d)
            return MESH_INVALID;
        if (!mesh_api_mul_size(bits, 2, &bits) || !mesh_api_add_size(bits, 1, &bits))
            return MESH_RANGE;
    } else {
        /* Every column dot has d products. Allow an extra rational
         * summand for the child support in h_P(A^T u) + b^T u. */
        if (length % d)
            return MESH_INVALID;
        const size_t cols = length / d;
        if (route->output == MESH_KIND_NUM_VECTOR || last == 2) {
            if (cols < 2 || (last == 2 && cols - 1 != in[0]->layout[0]))
                return MESH_INVALID;
        }
        size_t factors;
        if (!mesh_api_mul_size(d, 2, &factors) || !mesh_api_add_size(factors, 1, &factors) ||
            !mesh_api_mul_size(factors, bits, &bits) ||
            !mesh_api_add_size(bits, mesh_api_ceil_log2(d) + 2, &bits))
            return MESH_RANGE;
        if (route->output == MESH_KIND_NUM_VECTOR) {
            MeshApiStatus s = mesh_vector_metadata(Q, cols - 1, bits, out);
            return s == MESH_OK ? dense_bound(out, bits, steps, 0, bound) : s;
        }
    }
    size_t bytes, heap;
    if (!mesh_api_mul_size(d, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(Support), &bytes) ||
        !mesh_num_heap_bound(Q, bits, d + 1, &heap))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_SUPPORT, bytes, 0, 0);
    out->layout[0] = d;
    out->info.terms_upper = d + 1;
    out->info.coefficient_bits_upper = bits;
    if (!mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes))
        return MESH_RANGE;
    return dense_bound(out, bits, steps, scratch, bound);
}

static MeshApiStatus vertices(MeshContext *ctx, const MeshNum *points, size_t length,
                              const MeshNum *u, size_t d, MeshNum *out)
{
    /* The first point initializes the maximum even if every dot is negative. */
    for (size_t i = 0; i < length; i += d) {
        MeshNum dot = {0};
        int cmp = 1;
        MeshApiStatus s = dense_dot(ctx, d, points + i, 1, u, 1, &dot);
        if (s == MESH_OK && i)
            s = mesh_num_compare(ctx, Q, &dot, out, &cmp);
        if (s == MESH_OK && cmp > 0) {
            mesh_num_clear(ctx, out);
            *out = dot;
        } else
            mesh_num_clear(ctx, &dot);
        if (s != MESH_OK)
            return s;
    }
    return MESH_OK;
}

static MeshApiStatus combine(MeshContext *ctx, const Support *a, const Support *b, size_t d,
                             bool sum, MeshNum *out)
{
    for (size_t i = 0; i < d; ++i) {
        MeshApiStatus s = dense_check(ctx, a->direction + i, b->direction + i);
        if (s != MESH_OK)
            return s;
    }
    if (sum)
        return mesh_num_add(ctx, Q, &a->value, &b->value, out);
    int cmp;
    MeshApiStatus s = mesh_num_compare(ctx, Q, &a->value, &b->value, &cmp);
    return s == MESH_OK ? mesh_num_copy(ctx, cmp > 0 ? &a->value : &b->value, out) : s;
}

/* Rows are [A_i, b_i]. Recompute one pulled-back coordinate at a time
 * when verifying a child, without allocating a second direction vector. */
static MeshApiStatus affine(MeshContext *ctx, const MeshNum *rows, size_t stride, const MeshNum *u,
                            size_t d, const Support *child, MeshNum *out)
{
    for (size_t j = 0; j < stride - 1; ++j) {
        MeshNum dot = {0};
        MeshApiStatus s = dense_dot(ctx, d, rows + j, stride, u, 1, &dot);
        if (s == MESH_OK && child)
            s = dense_check(ctx, &dot, child->direction + j);
        if (s == MESH_OK && !child)
            out[j] = dot;
        else
            mesh_num_clear(ctx, &dot);
        if (s != MESH_OK)
            return s;
    }
    if (!child)
        return MESH_OK;
    MeshNum shift = {0};
    MeshApiStatus s = dense_dot(ctx, d, rows + stride - 1, stride, u, 1, &shift);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, &child->value, &shift, out);
    mesh_num_clear(ctx, &shift);
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *in[3];
    for (size_t i = 0; i < route->input_count; ++i)
        in[i] = &inputs[i]->meta;
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = probe(route, in, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    const Support *child = in[0]->kind == MESH_KIND_SUPPORT ? inputs[0]->data.native.payload : NULL;
    if (meta.kind == MESH_KIND_NUM_Q)
        return mesh_native_number(ctx, Q, &child->value, out);

    const size_t last = route->input_count - 1;
    const Support *right = in[last]->kind == MESH_KIND_SUPPORT ? inputs[last]->data.native.payload : NULL;
    const size_t d = right ? in[last]->layout[0] : in[last]->layout[MESH_VECTOR_LENGTH];
    const size_t n = right ? d : in[last - 1]->layout[MESH_VECTOR_LENGTH];
    const MeshNum *u = NULL, *rows = NULL;
#ifdef MESH_BENCH_RECOUNT
    mesh_recount_expected(right ? 2 * (in[last]->info.terms_upper - 1) :
                         inputs[last - 1]->meta.info.terms_upper +
                         inputs[last]->meta.info.terms_upper);
#endif
    s = mesh_api_charge(ctx, n + d);
    if (s == MESH_OK && right)
        u = right->direction;
    if (s == MESH_OK && !right)
        s = dense_entries(inputs[last], &u);
    if (s == MESH_OK && !right)
        s = dense_entries(inputs[last - 1], &rows);
    if (s != MESH_OK)
        return s;
    MeshValue *result = NULL;
    if (meta.kind == MESH_KIND_NUM_VECTOR) {
        MeshNum *entries;
        uint64_t *ids;
        s = mesh_vector_new(ctx, &meta, &result, &ids, &entries);
        if (s == MESH_OK)
            s = affine(ctx, rows, n / d, u, d, NULL, entries);
        if (s == MESH_OK) {
            for (size_t j = 0; j < n / d - 1; ++j)
                ids[j] = j;
            dense_measure(result, entries, n / d - 1);
        }
    } else {
        s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &result);
        if (s != MESH_OK)
            return s;
        Support *p = result->data.native.payload;
        if (right)
            s = combine(ctx, child, right, d, !strcmp(route->operation_id, "support.sum"), &p->value);
        else if (child)
            s = affine(ctx, rows, n / d, u, d, child, &p->value);
        else if (!strcmp(route->operation_id, "support.bounded")) {
            MeshLpPlan plan;
            s = mesh_lp_plan(in[0], in[1], &plan);
            if (s == MESH_OK)
                s = mesh_lp_solve(ctx, &plan, inputs[0], u, &p->value, NULL);
        } else
            s = vertices(ctx, rows, n, u, d, &p->value);
        for (size_t i = 0; s == MESH_OK && i < d; ++i)
            s = mesh_num_copy(ctx, u + i, p->direction + i);
        if (s == MESH_OK) {
            size_t bits = mesh_num_bits(Q, &p->value);
            if (bits < in[last]->info.coefficient_bits_upper)
                bits = in[last]->info.coefficient_bits_upper;
            result->meta.info.coefficient_bits_upper = bits;
        }
    }
    if (s == MESH_OK)
        *out = result;
    else
        mesh_value_release(result);
    return s;
}

const MeshNativeModule mesh_support_module = {
    routes, sizeof routes / sizeof routes[0], NULL, probe, run, NULL, NULL, destroy, NULL};
