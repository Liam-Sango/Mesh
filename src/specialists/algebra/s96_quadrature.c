/* S96. Lebesgue product measure on a finite box. Each term gives one
 * checked Chebyshev model per axis, in the same order for every term. */
#include "specialists/algebra/chebyshev.h"

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S96", "S96.quadrature.integrate.v1", "quadrature.integrate", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_quadrature_module, false}
};

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    const MeshAttr *dims = mesh_native_attr(req, "dimensions", MESH_ATTR_U64);
    const size_t headers = in[0]->layout[MESH_VECTOR_LENGTH], length = in[1]->layout[MESH_VECTOR_LENGTH];
    const size_t count = headers / CHEB_HEADER;
    if (!dims || req->attr_count != 1 || !dims->as.u64 || !count || headers % CHEB_HEADER ||
        count % dims->as.u64 || !length || length % (2 * count))
        return MESH_INVALID;
    return mesh_chebyshev_bound(in, count, length / (2 * count), out, bound);
}

/* The mean of T_k on [-1,1] is zero for odd k and 1/(1-k^2) for even k.
 * Apply the interval length once, to both ends of the enclosed mean. */
static MeshApiStatus local_integral(MeshContext *ctx, const MeshNum *h, const MeshNum *pairs,
                                    size_t n, MeshNum *ends)
{
    MeshNum radius = {0}, mean = {0}, width = {0}, bounds[2] = {0};
    MeshApiStatus s = mesh_chebyshev_radius(ctx, h, pairs, n, &radius);
    if (s == MESH_OK)
        s = mesh_num_copy(ctx, pairs, &mean);
    for (size_t k = 2; s == MESH_OK && k < n; k += 2) {
        MeshNum index = {0}, square = {0}, one = {0}, divisor = {0}, term = {0};
        s = mesh_num_u64(ctx, Q, k, &index);
        if (s == MESH_OK)
            s = mesh_num_mul(ctx, Q, &index, &index, &square);
        if (s == MESH_OK)
            s = mesh_num_i64(ctx, Q, 1, &one);
        if (s == MESH_OK)
            s = mesh_num_sub(ctx, Q, &one, &square, &divisor);
        if (s == MESH_OK)
            s = mesh_num_div(ctx, Q, pairs + 2 * k, &divisor, &term);
        if (s == MESH_OK)
            s = cheb_add(ctx, &mean, &term);
        mesh_num_clear(ctx, &term);
        mesh_num_clear(ctx, &divisor);
        mesh_num_clear(ctx, &one);
        mesh_num_clear(ctx, &square);
        mesh_num_clear(ctx, &index);
    }
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, h + CHEB_RIGHT, h + CHEB_LEFT, &width);
    if (s == MESH_OK)
        s = cheb_enclose(ctx, &mean, &radius, bounds);
    for (size_t i = 0; s == MESH_OK && i < 2; ++i)
        s = mesh_num_mul(ctx, Q, &width, bounds + i, ends + i);
    dense_clear(ctx, bounds, 2);
    mesh_num_clear(ctx, &width);
    mesh_num_clear(ctx, &mean);
    mesh_num_clear(ctx, &radius);
    return s;
}

static MeshApiStatus multiply(MeshContext *ctx, MeshNum *product, const MeshNum *factor)
{
    MeshNum corners[4] = {0};
    const MeshNum *low = corners, *high = corners;
    MeshApiStatus s = MESH_OK;
    for (size_t i = 0; s == MESH_OK && i < 4; ++i) {
        s = mesh_num_mul(ctx, Q, product + i / 2, factor + i % 2, corners + i);
        int cmp;
        if (s == MESH_OK && i) {
            s = mesh_num_compare(ctx, Q, corners + i, low, &cmp);
            if (s == MESH_OK && cmp < 0)
                low = corners + i;
            if (s == MESH_OK)
                s = mesh_num_compare(ctx, Q, corners + i, high, &cmp);
            if (s == MESH_OK && cmp > 0)
                high = corners + i;
        }
    }
    dense_clear(ctx, product, 2);
    if (s == MESH_OK)
        s = mesh_num_copy(ctx, low, product);
    if (s == MESH_OK)
        s = mesh_num_copy(ctx, high, product + 1);
    dense_clear(ctx, corners, 4);
    return s;
}

static MeshApiStatus integrate(MeshContext *ctx, const MeshNum *headers, const MeshNum *pairs,
                               size_t count, size_t dims, size_t n, MeshNum *total)
{
    MeshApiStatus s = MESH_OK;
    for (size_t base = 0; s == MESH_OK && base < count; base += dims) {
        MeshNum product[2] = {0};
        for (size_t axis = 0; s == MESH_OK && axis < dims; ++axis) {
            const size_t i = base + axis;
            const MeshNum *h = headers + CHEB_HEADER * i;
            /* All summands must integrate over the same box. */
            for (size_t j = 0; base && s == MESH_OK && j < 2; ++j)
                s = dense_check(ctx, h + j, headers + CHEB_HEADER * axis + j);
            MeshNum factor[2] = {0};
            if (s == MESH_OK)
                s = local_integral(ctx, h, pairs + 2 * n * i, n, axis ? factor : product);
            if (s == MESH_OK && axis)
                s = multiply(ctx, product, factor);
            dense_clear(ctx, factor, 2);
        }
        for (size_t j = 0; s == MESH_OK && j < 2; ++j)
            s = cheb_add(ctx, total + j, product + j);
        dense_clear(ctx, product, 2);
    }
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
    const size_t len = in[0]->layout[MESH_VECTOR_LENGTH], length = in[1]->layout[MESH_VECTOR_LENGTH];
    const MeshNum *headers, *pairs;
#ifdef MESH_BENCH_RECOUNT
    if (s == MESH_OK && mesh_api_v2(ctx)) {
        const size_t bytes = in[0]->info.stored_bytes + in[1]->info.stored_bytes;
        mesh_recount_expected(bytes / (sizeof(MeshNum) + sizeof(uint64_t)));
    }
#endif
    if (s == MESH_OK)
        s = mesh_api_charge(ctx, len + length);
    if (s == MESH_OK)
        s = dense_entries(inputs[0], &headers);
    if (s == MESH_OK)
        s = dense_entries(inputs[1], &pairs);
    if (s != MESH_OK)
        return s;

    const size_t count = len / CHEB_HEADER;
    const size_t dims = (size_t)mesh_native_attr(req, "dimensions", MESH_ATTR_U64)->as.u64;
    MeshValue *result = NULL;
    MeshNum *cells;
    uint64_t *ids;
    s = mesh_vector_new(ctx, &meta, &result, &ids, &cells);
    if (s == MESH_OK) {
        ids[0] = 0;
        ids[1] = 1;
        s = integrate(ctx, headers, pairs, count, dims, length / (2 * count), cells);
    }
    if (s != MESH_OK)
        mesh_value_release(result);
    else {
        dense_measure(result, cells, 2);
        *out = result;
    }
    return s;
}

const MeshNativeModule mesh_quadrature_module = {routes, 1, NULL, probe, run, NULL, NULL, NULL, NULL};
