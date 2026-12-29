/* Each coordinate minimizes f(x) + rho/2 * (x - center)^2. Contiguous
 * quadratic pieces agree in value and have nondecreasing slopes at joins.
 * Positive rho makes the minimizer unique, including on unbounded rays. */
#include "specialists/linear/dense_q.h"

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S90", "S90.proximal.solve.v1", "proximal.solve", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_proximal_module, false}
};

enum { FIRST, LEFT_RAY, LO, RIGHT_RAY, HI, CURVATURE, LINEAR, CONSTANT, STRIDE };

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    if (req->attr_count)
        return MESH_INVALID;
    if (inputs[0]->info.domain != Q || inputs[1]->info.domain != Q)
        return MESH_UNSUPPORTED;
    const size_t length = inputs[0]->layout[MESH_VECTOR_LENGTH];
    const size_t cells = inputs[1]->layout[MESH_VECTOR_LENGTH];
    if (!length || length % 2 || cells % STRIDE || cells / STRIDE < length / 2)
        return MESH_INVALID;

    /* The stationary point has five input factors counting multiplicity,
     * the certificate seven. Allow for cross-products in the join checks. */
    size_t bits = inputs[0]->info.coefficient_bits_upper, steps;
    if (bits < inputs[1]->info.coefficient_bits_upper)
        bits = inputs[1]->info.coefficient_bits_upper;
    if (!mesh_api_add_size(bits, 2, &bits) || !mesh_api_mul_size(bits, 12, &bits) ||
        !mesh_api_mul_size(cells / STRIDE, 48, &steps))
        return MESH_RANGE;
    MeshApiStatus s = mesh_vector_metadata(Q, length, bits, out);
    return s == MESH_OK ? dense_bound(out, bits, steps, 12, bound) : s;
}

/* Evaluate f' and 2f = (f' + b)x + 2c at a common endpoint. */
static MeshApiStatus endpoint(MeshContext *ctx, const MeshNum *p, const MeshNum *x,
                              MeshNum *slope, MeshNum *value)
{
    MeshNum ax = {0}, sum = {0}, product = {0}, twice = {0};
    MeshApiStatus s = mesh_num_mul(ctx, Q, p + CURVATURE, x, &ax);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, &ax, p + LINEAR, slope);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, slope, p + LINEAR, &sum);
    if (s == MESH_OK)
        s = mesh_num_mul(ctx, Q, &sum, x, &product);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, p + CONSTANT, p + CONSTANT, &twice);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, &product, &twice, value);
    mesh_num_clear(ctx, &ax);
    mesh_num_clear(ctx, &sum);
    mesh_num_clear(ctx, &product);
    mesh_num_clear(ctx, &twice);
    return s;
}

static MeshApiStatus join(MeshContext *ctx, const MeshNum *left, const MeshNum *right)
{
    if (left[RIGHT_RAY].numerator.sign || right[LEFT_RAY].numerator.sign)
        return MESH_INVALID;
    int cmp;
    MeshApiStatus s = mesh_num_compare(ctx, Q, left + HI, right + LO, &cmp);
    if (s != MESH_OK || cmp)
        return s == MESH_OK ? MESH_INVALID : s;
    MeshNum dl = {0}, dr = {0}, fl = {0}, fr = {0};
    s = endpoint(ctx, left, left + HI, &dl, &fl);
    if (s == MESH_OK)
        s = endpoint(ctx, right, right + LO, &dr, &fr);
    if (s == MESH_OK)
        s = dense_check(ctx, &fl, &fr);
    if (s == MESH_OK)
        s = mesh_num_compare(ctx, Q, &dl, &dr, &cmp);
    mesh_num_clear(ctx, &dl);
    mesh_num_clear(ctx, &dr);
    mesh_num_clear(ctx, &fl);
    mesh_num_clear(ctx, &fr);
    return s == MESH_OK && cmp > 0 ? MESH_GUARANTEE : s;
}

static MeshApiStatus validate(MeshContext *ctx, const MeshNum *p, const MeshNum *end,
                              size_t n, const MeshNum *one)
{
    size_t count = 0;
    for (; p < end; p += STRIDE) {
        const size_t flags[] = {FIRST, LEFT_RAY, RIGHT_RAY};
        int cmp;
        for (size_t i = 0; i < 3; ++i) {
            if (!p[flags[i]].numerator.sign)
                continue;
            MeshApiStatus s = mesh_num_compare(ctx, Q, p + flags[i], one, &cmp);
            if (s != MESH_OK || cmp)
                return s == MESH_OK ? MESH_INVALID : s;
        }
        const bool first = p[FIRST].numerator.sign != 0;
        const bool left = p[LEFT_RAY].numerator.sign != 0;
        const bool right = p[RIGHT_RAY].numerator.sign != 0;
        if ((left && p[LO].numerator.sign) || (right && p[HI].numerator.sign))
            return MESH_INVALID;
        if (!left && !right) {
            MeshApiStatus s = mesh_num_compare(ctx, Q, p + LO, p + HI, &cmp);
            if (s != MESH_OK)
                return s;
            /* A singleton is a valid entire domain. */
            if (cmp > 0 || (!cmp && (!first || (p + STRIDE < end && !p[STRIDE + FIRST].numerator.sign))))
                return MESH_INVALID;
        }
        if (p[CURVATURE].numerator.sign < 0)
            return MESH_GUARANTEE;
        if (first)
            ++count;
        else {
            if (!count)
                return MESH_INVALID;
            MeshApiStatus s = join(ctx, p - STRIDE, p);
            if (s != MESH_OK)
                return s;
        }
    }
    return count == n ? MESH_OK : MESH_INVALID;
}

/* Skip precisely the pieces where the objective is still decreasing at
 * the right edge. A root below the next left edge selects the kink. */
static MeshApiStatus coordinate(MeshContext *ctx, const MeshNum *pair, const MeshNum *p,
                                const MeshNum *end, MeshNum *out)
{
    const MeshNum *rho = pair + 1;
    if (rho->numerator.sign <= 0)
        return MESH_INVALID;
    MeshNum weighted = {0}, delta = {0};
    MeshApiStatus s = mesh_num_mul(ctx, Q, rho, pair, &weighted);
    for (; s == MESH_OK && p < end; p += STRIDE) {
        MeshNum num = {0}, den = {0}, root = {0};
        s = mesh_num_sub(ctx, Q, &weighted, p + LINEAR, &num);
        if (s == MESH_OK)
            s = mesh_num_add(ctx, Q, rho, p + CURVATURE, &den);
        if (s == MESH_OK)
            s = mesh_num_div(ctx, Q, &num, &den, &root);
        mesh_num_clear(ctx, &num);
        mesh_num_clear(ctx, &den);
        int upper = 0, lower = 0;
        if (s == MESH_OK && !p[RIGHT_RAY].numerator.sign)
            s = mesh_num_compare(ctx, Q, &root, p + HI, &upper);
        if (s == MESH_OK && upper > 0 && p + STRIDE < end) {
            mesh_num_clear(ctx, &root);
            continue;
        }
        if (s == MESH_OK && !p[LEFT_RAY].numerator.sign)
            s = mesh_num_compare(ctx, Q, &root, p + LO, &lower);
        if (s == MESH_OK)
            s = mesh_num_copy(ctx, upper > 0 ? p + HI : lower < 0 ? p + LO : &root, out);
        mesh_num_clear(ctx, &root);
        break;
    }
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, pair, out, &delta);
    if (s == MESH_OK)
        s = mesh_num_mul(ctx, Q, rho, &delta, out + 1);
    mesh_num_clear(ctx, &weighted);
    mesh_num_clear(ctx, &delta);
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
    if (s != MESH_OK)
        return s;
    const size_t length = in[0]->layout[MESH_VECTOR_LENGTH], cells = in[1]->layout[MESH_VECTOR_LENGTH];
    const MeshNum *pairs = NULL, *pieces = NULL;
    s = mesh_api_charge(ctx, length + cells);
    if (s == MESH_OK)
        s = dense_entries(inputs[0], &pairs);
    if (s == MESH_OK)
        s = dense_entries(inputs[1], &pieces);
    MeshNum one = {0};
    if (s == MESH_OK)
        s = mesh_num_i64(ctx, Q, 1, &one);
    if (s == MESH_OK)
        s = validate(ctx, pieces, pieces + cells, length / 2, &one);
    mesh_num_clear(ctx, &one);
    if (s != MESH_OK)
        return s;

    MeshValue *result = NULL;
    MeshNum *entries;
    uint64_t *ids;
    s = mesh_vector_new(ctx, &meta, &result, &ids, &entries);
    const MeshNum *p = pieces;
    for (size_t i = 0; s == MESH_OK && i < length; i += 2) {
        const MeshNum *end = p + STRIDE;
        while (end < pieces + cells && !end[FIRST].numerator.sign)
            end += STRIDE;
        ids[i] = i;
        ids[i + 1] = i + 1;
        s = coordinate(ctx, pairs + i, p, end, entries + i);
        p = end;
    }
    if (s != MESH_OK)
        mesh_value_release(result);
    else {
        dense_measure(result, entries, length);
        *out = result;
    }
    return s;
}

const MeshNativeModule mesh_proximal_module = {routes, 1, NULL, probe, run, NULL, NULL, NULL, NULL};
