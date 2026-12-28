/* Reuse validated rational eigensystems instead of forming a Kronecker sum. */
#include "specialists/linear/dense_q.h"
#include <string.h>

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S73", "S73.sylvester.prepare.v1", "sylvester.prepare", 1, {MESH_KIND_NUM_VECTOR},
     MESH_KIND_SYLVESTER, MESH_PRECISION_EXACT, &mesh_sylvester_module, false},
    {"S73", "S73.sylvester.solve.v1", "sylvester.solve", 3,
     {MESH_KIND_SYLVESTER, MESH_KIND_SYLVESTER, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_sylvester_module, false}
};

typedef struct {
    MeshValue *source;
    const MeshNum *basis, *inverse, *eigenvalues;
} Spectrum;

static void destroy(MeshValue *value)
{
    Spectrum *p = value->data.native.payload;
    if (p)
        mesh_value_release(p->source);
}

static MeshApiStatus prepare_bound(const MeshMetadata *input, const MeshRequest *req,
                                   MeshMetadata *out, MeshApiBound *bound)
{
    const MeshAttr *size = mesh_native_attr(req, "size", MESH_ATTR_U64);
    if (req->attr_count != 1 || !size || !size->as.u64 || size->as.u64 > SIZE_MAX)
        return MESH_INVALID;
    const size_t n = (size_t)size->as.u64, width = input->info.coefficient_bits_upper;
    size_t square, length, steps, bits;
    if (!mesh_api_mul_size(n, n, &square) || !mesh_api_mul_size(square, 3, &length) ||
        !mesh_api_add_size(length, n, &length))
        return MESH_RANGE;
    if (length != input->layout[MESH_VECTOR_LENGTH])
        return MESH_INVALID;
    *out = mesh_api_metadata(MESH_KIND_SYLVESTER, sizeof(Spectrum), 0, 0);
    out->layout[0] = n;
    out->info.terms_upper = length;
    out->info.coefficient_bits_upper = width;
    /* Each dot product has n terms, each with a pair of denominators. */
    if (!mesh_api_add_size(out->retained_bytes, input->retained_bytes, &out->retained_bytes) ||
        !mesh_api_add_size(width, 2, &bits) || !mesh_api_mul_size(bits, 2 * n, &bits) ||
        !mesh_api_mul_size(square, n, &steps) || !mesh_api_mul_size(steps, 16, &steps))
        return MESH_RANGE;
    return dense_bound(out, bits, steps, 0, bound);
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (route->output == MESH_KIND_SYLVESTER)
        return inputs[0]->info.domain == Q ? prepare_bound(inputs[0], req, out, bound) : MESH_UNSUPPORTED;
    if (req->attr_count)
        return MESH_INVALID;
    if (inputs[2]->info.domain != Q)
        return MESH_UNSUPPORTED;
    const size_t a = inputs[0]->layout[0], b = inputs[1]->layout[0];
    size_t count, cells, steps, bits = 1, factors;
    if (!mesh_api_mul_size(a, b, &count))
        return MESH_RANGE;
    if (count != inputs[2]->layout[MESH_VECTOR_LENGTH])
        return MESH_INVALID;
    for (size_t i = 0; i < 3; ++i)
        if (bits < inputs[i]->info.coefficient_bits_upper)
            bits = inputs[i]->info.coefficient_bits_upper;
    /* Clear the four basis matrices and C once, plus one two-factor
     * numerator per spectral sum. The extra bits cover summation and
     * the numerators introduced by division. Preparation checked a²,b². */
    if (!mesh_api_add_size(a * a, b * b, &factors) ||
        !mesh_api_mul_size(count, 2, &cells) ||
        !mesh_api_add_size(factors, count, &factors) ||
        !mesh_api_mul_size(factors, 2, &factors) ||
        !mesh_api_add_size(factors, count, &factors) ||
        !mesh_api_mul_size(bits, factors, &bits) ||
        !mesh_api_add_size(bits, count, &bits) ||
        !mesh_api_add_size(bits, 2 * mesh_api_ceil_log2(count) + 1, &bits) ||
        !mesh_api_add_size(a, b, &steps) || !mesh_api_mul_size(steps, count, &steps) ||
        !mesh_api_mul_size(steps, 12, &steps))
        return MESH_RANGE;
    MeshApiStatus s = mesh_vector_metadata(Q, count, bits, out);
    return s == MESH_OK ? dense_bound(out, bits, steps, cells, bound) : s;
}

/* U U^-1 = I implies invertibility for a square rational matrix. Check
 * A U = U Lambda entrywise before publishing any borrowed slices. */
static MeshApiStatus prepare(MeshContext *ctx, const MeshValue *input, const MeshMetadata *meta,
                             MeshValue **out)
{
    const size_t n = meta->layout[0];
    const MeshNum *a;
    MeshApiStatus s = dense_entries(input, &a);
    if (s != MESH_OK)
        return s;
    const MeshNum *u = a + n * n, *inv = u + n * n, *lambda = inv + n * n;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) {
            MeshNum unit = {0}, product = {0}, left = {0}, right = {0};
            s = dense_dot(ctx, n, u + i * n, 1, inv + j, n, &product);
            if (s == MESH_OK)
                s = mesh_num_i64(ctx, Q, i == j, &unit);
            if (s == MESH_OK)
                s = dense_check(ctx, &product, &unit);
            if (s == MESH_OK)
                s = dense_dot(ctx, n, a + i * n, 1, u + j, n, &left);
            if (s == MESH_OK)
                s = mesh_num_mul(ctx, Q, u + i * n + j, lambda + j, &right);
            if (s == MESH_OK)
                s = dense_check(ctx, &left, &right);
            mesh_num_clear(ctx, &unit);
            mesh_num_clear(ctx, &product);
            mesh_num_clear(ctx, &left);
            mesh_num_clear(ctx, &right);
            if (s != MESH_OK)
                return s;
        }
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, meta, sizeof(Spectrum), &v);
    if (s == MESH_OK)
        s = mesh_value_retain((MeshValue *)input);
    if (s != MESH_OK) {
        mesh_value_release(v);
        return s;
    }
    *(Spectrum *)v->data.native.payload = (Spectrum){(MeshValue *)input, u, inv, lambda};
    *out = v;
    return MESH_OK;
}

static MeshApiStatus product(MeshContext *ctx, size_t rows, size_t inner, size_t cols,
                             const MeshNum *a, const MeshNum *b, MeshNum *c)
{
    for (size_t i = 0; i < rows; ++i)
        for (size_t j = 0; j < cols; ++j) {
            MeshApiStatus s = dense_dot(ctx, inner, a + i * inner, 1, b + j, cols, c + i * cols + j);
            if (s != MESH_OK)
                return s;
        }
    return MESH_OK;
}

static MeshApiStatus solve(MeshContext *ctx, const MeshValue *const *inputs, const MeshMetadata *meta,
                           MeshValue **out)
{
    const Spectrum *u = inputs[0]->data.native.payload, *v = inputs[1]->data.native.payload;
    const size_t a = inputs[0]->meta.layout[0], b = inputs[1]->meta.layout[0], count = a * b;
    const MeshNum *c;
    void *storage = NULL;
    MeshApiStatus s = dense_entries(inputs[2], &c);
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, 2 * count * sizeof(MeshNum), &storage);
    if (s != MESH_OK)
        return s;
    memset(storage, 0, 2 * count * sizeof(MeshNum));
    MeshNum *tmp = storage, *d = tmp + count;
    s = product(ctx, a, a, b, u->inverse, c, tmp);
    if (s == MESH_OK)
        s = product(ctx, a, b, b, tmp, v->basis, d);
    dense_clear(ctx, tmp, count);
    for (size_t k = 0; s == MESH_OK && k < count; ++k) {
        MeshNum sum = {0}, quotient = {0};
        s = mesh_num_add(ctx, Q, u->eigenvalues + k / b, v->eigenvalues + k % b, &sum);
        if (s == MESH_OK && mesh_num_is_zero(Q, &sum))
            s = MESH_GUARANTEE;
        if (s == MESH_OK)
            s = mesh_num_div(ctx, Q, d + k, &sum, &quotient);
        mesh_num_clear(ctx, &sum);
        mesh_num_clear(ctx, d + k);
        d[k] = quotient;
    }
    MeshValue *result = NULL;
    uint64_t *ids;
    MeshNum *x;
    if (s == MESH_OK)
        s = product(ctx, a, a, b, u->basis, d, tmp);
    if (s == MESH_OK)
        s = mesh_vector_new(ctx, meta, &result, &ids, &x);
    if (s == MESH_OK) {
        for (size_t k = 0; k < count; ++k)
            ids[k] = k;
        s = product(ctx, a, b, b, tmp, v->inverse, x);
    }
    dense_clear(ctx, tmp, 2 * count);
    mesh_api_free(ctx, storage, 2 * count * sizeof(MeshNum));
    if (s == MESH_OK) {
        dense_measure(result, x, count);
        *out = result;
    } else
        mesh_value_release(result);
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *in[3] = {&inputs[0]->meta};
    if (route->output == MESH_KIND_NUM_VECTOR) {
        in[1] = &inputs[1]->meta;
        in[2] = &inputs[2]->meta;
    }
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = probe(route, in, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
#ifdef MESH_BENCH_RECOUNT
    if (s == MESH_OK) {
        const size_t a = meta.kind == MESH_KIND_SYLVESTER ? meta.layout[0] : in[0]->layout[0];
        mesh_recount_expected(meta.kind == MESH_KIND_SYLVESTER
                                  ? a * (a + a + a + 1) : a * in[1]->layout[0]);
    }
#endif
    if (s == MESH_OK)
        s = mesh_api_charge(ctx, meta.info.terms_upper);
    if (s != MESH_OK)
        return s;
    return meta.kind == MESH_KIND_SYLVESTER ? prepare(ctx, inputs[0], &meta, out)
                                             : solve(ctx, inputs, &meta, out);
}

const MeshNativeModule mesh_sylvester_module = {routes, 2, NULL, probe, run, NULL, NULL, destroy, NULL};
