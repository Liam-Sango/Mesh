/* S84. Exact Clenshaw evaluation with a checked, uniform residual. */
#include "specialists/algebra/chebyshev.h"

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S84", "S84.chebyshev.evaluate.v1", "chebyshev.evaluate", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_chebyshev_module, false}
};

MeshApiStatus mesh_chebyshev_bound(const MeshMetadata *const *in, size_t factors, size_t n,
                                   MeshMetadata *out, MeshApiBound *bound)
{
    if (in[0]->info.domain != Q || in[1]->info.domain != Q)
        return MESH_UNSUPPORTED;
    size_t w = in[0]->info.coefficient_bits_upper, log = 0;
    if (w < in[1]->info.coefficient_bits_upper)
        w = in[1]->info.coefficient_bits_upper;
    for (size_t k = n; k; k /= 2)
        ++log;

    /* With w-bit inputs the mapped argument has denominator of at most
     * 3w+1 bits. Clear its powers, n center and n error denominators and
     * the (n+1)w-bit tail denominator. Clenshaw states grow at most as
     * n^2 max|c| on [-1,1]. For integration allow instead n log bits
     * for the even moments. Include interval scaling and sum growth. */
    size_t width, bits, steps;
    if (!mesh_api_mul_size(w, 6, &width) ||
        !mesh_api_add_size(width, log + 4, &bits) ||
        !mesh_api_mul_size(bits, n, &bits) ||
        !mesh_api_add_size(bits, width, &bits) ||
        !mesh_api_add_size(bits, 4, &bits) ||
        !mesh_api_mul_size(bits, factors, &bits) ||
        !mesh_api_mul_size(n, 18, &steps) ||
        !mesh_api_add_size(steps, 32, &steps) ||
        !mesh_api_mul_size(steps, factors, &steps))
        return MESH_RANGE;
    MeshApiStatus s = mesh_vector_metadata(Q, 2, bits, out);
    return s == MESH_OK ? dense_bound(out, bits, steps, 24, bound) : s;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    const size_t len = in[0]->layout[MESH_VECTOR_LENGTH];
    if (req->attr_count || len <= CHEB_HEADER || len % 2 || in[1]->layout[MESH_VECTOR_LENGTH] != 1)
        return MESH_INVALID;
    return mesh_chebyshev_bound(in, 1, (len - CHEB_HEADER) / 2, out, bound);
}

MeshApiStatus mesh_chebyshev_radius(MeshContext *ctx, const MeshNum *h, const MeshNum *pairs,
                                     size_t n, MeshNum *radius)
{
    int cmp;
    MeshApiStatus s = mesh_num_compare(ctx, Q, h + CHEB_LEFT, h + CHEB_RIGHT, &cmp);
    if (s != MESH_OK || cmp >= 0)
        return s == MESH_OK ? MESH_INVALID : s;

    const MeshNum *r = h + CHEB_RATIO;
    if (!r->numerator.sign) {
        if (h[CHEB_SCALE].numerator.sign)
            return MESH_INVALID;
        for (size_t k = 0; k < n; ++k)
            if (pairs[2 * k + 1].numerator.sign)
                return MESH_INVALID;
        return MESH_OK;
    }

    MeshNum abs_r = *r; /* Borrow limbs, change only the local sign. */
    abs_r.numerator.sign = 1;
    MeshNum one = {0}, gap = {0}, exact = {0}, tail = {0};
    s = mesh_num_i64(ctx, Q, 1, &one);
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, &one, &abs_r, &gap);
    if (s == MESH_OK && gap.numerator.sign <= 0)
        s = MESH_INVALID;
    if (s == MESH_OK)
        s = mesh_num_copy(ctx, h + CHEB_SCALE, &exact);
    for (size_t k = 0; s == MESH_OK && k < n; ++k) {
        const MeshNum *center = pairs + 2 * k, *err = center + 1;
        if (err->numerator.sign < 0) {
            s = MESH_INVALID;
            break;
        }
        MeshNum diff = {0}, next = {0};
        s = mesh_num_sub(ctx, Q, &exact, center, &diff);
        if (diff.numerator.sign < 0)
            diff.numerator.sign = 1;
        if (s == MESH_OK)
            s = mesh_num_compare(ctx, Q, &diff, err, &cmp);
        mesh_num_clear(ctx, &diff);
        if (s == MESH_OK && cmp > 0)
            s = MESH_GUARANTEE;
        if (s == MESH_OK)
            s = cheb_add(ctx, radius, err);
        if (s == MESH_OK)
            s = mesh_num_mul(ctx, Q, &exact, r, &next);
        mesh_num_clear(ctx, &exact);
        exact = next;
    }
    /* |T_k| <= 1, so sum the supplied radii and the absolute tail. */
    if (exact.numerator.sign < 0)
        exact.numerator.sign = 1;
    if (s == MESH_OK)
        s = mesh_num_div(ctx, Q, &exact, &gap, &tail);
    if (s == MESH_OK)
        s = cheb_add(ctx, radius, &tail);
    mesh_num_clear(ctx, &tail);
    mesh_num_clear(ctx, &exact);
    mesh_num_clear(ctx, &gap);
    mesh_num_clear(ctx, &one);
    return s;
}

static MeshApiStatus clenshaw(MeshContext *ctx, const MeshNum *h, size_t n,
                              const MeshNum *x, MeshNum *out)
{
    MeshNum left = {0}, right = {0}, width = {0}, diff = {0}, t = {0}, twice = {0};
    MeshApiStatus s = mesh_num_sub(ctx, Q, x, h + CHEB_LEFT, &left);
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, h + CHEB_RIGHT, x, &right);
    if (s == MESH_OK && (left.numerator.sign < 0 || right.numerator.sign < 0))
        s = MESH_INVALID;
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, &left, &right, &width);
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, &left, &right, &diff);
    if (s == MESH_OK)
        s = mesh_num_div(ctx, Q, &diff, &width, &t);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, &t, &t, &twice);
    MeshNum b1 = {0}, b2 = {0};
    for (size_t k = n; s == MESH_OK && k-- > 0;) {
        /* The last recurrence uses t instead of 2t. */
        MeshNum product = {0}, next = {0};
        s = mesh_num_mul(ctx, Q, k ? &twice : &t, &b1, &product);
        if (s == MESH_OK)
            s = mesh_num_sub(ctx, Q, &product, &b2, &next);
        if (s == MESH_OK)
            s = cheb_add(ctx, &next, h + CHEB_HEADER + 2 * k);
        mesh_num_clear(ctx, &product);
        mesh_num_clear(ctx, &b2);
        b2 = b1;
        b1 = next;
    }
    if (s == MESH_OK)
        *out = b1;
    else
        mesh_num_clear(ctx, &b1);
    mesh_num_clear(ctx, &b2);
    mesh_num_clear(ctx, &left);
    mesh_num_clear(ctx, &right);
    mesh_num_clear(ctx, &width);
    mesh_num_clear(ctx, &diff);
    mesh_num_clear(ctx, &t);
    mesh_num_clear(ctx, &twice);
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *in[] = {&inputs[0]->meta, &inputs[1]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = probe(route, in, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    const size_t len = in[0]->layout[MESH_VECTOR_LENGTH];
    const MeshNum *model, *point;
#ifdef MESH_BENCH_RECOUNT
    if (s == MESH_OK && mesh_api_v2(ctx))
        mesh_recount_expected((in[0]->info.stored_bytes + in[1]->info.stored_bytes) /
                              (sizeof(MeshNum) + sizeof(uint64_t)));
#endif
    if (s == MESH_OK)
        s = mesh_api_charge(ctx, len + 1);
    if (s == MESH_OK)
        s = dense_entries(inputs[0], &model);
    if (s == MESH_OK)
        s = dense_entries(inputs[1], &point);
    if (s != MESH_OK)
        return s;

    const size_t n = (len - CHEB_HEADER) / 2;
    MeshNum radius = {0}, center = {0}, *cells;
    MeshValue *result = NULL;
    uint64_t *ids;
    s = mesh_chebyshev_radius(ctx, model, model + CHEB_HEADER, n, &radius);
    if (s == MESH_OK)
        s = clenshaw(ctx, model, n, point, &center);
    if (s == MESH_OK)
        s = mesh_vector_new(ctx, &meta, &result, &ids, &cells);
    if (s == MESH_OK) {
        ids[0] = 0;
        ids[1] = 1;
        s = cheb_enclose(ctx, &center, &radius, cells);
    }
    mesh_num_clear(ctx, &radius);
    mesh_num_clear(ctx, &center);
    if (s != MESH_OK)
        mesh_value_release(result);
    else {
        dense_measure(result, cells, 2);
        *out = result;
    }
    return s;
}

const MeshNativeModule mesh_chebyshev_module = {routes, 1, NULL, probe, run, NULL, NULL, NULL, NULL};
