/* S100. A complete dyadic table certifies the observable's range and
 * sampler mapping. The caller supplies the independent fair bit source.
 * The returned rational statistics are exact functions of that tape. */
#include "specialists/linear/dense_q.h"

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S100", "S100.monte.estimate.v1", "monte.estimate", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_monte_module, false}
};

enum { MEAN, ERROR, CONFIDENCE, DRAWS, FIELDS };

static size_t bit_length(size_t n)
{
    size_t bits = 0;
    for (; n; n /= 2)
        ++bits;
    return bits;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    const MeshAttr *iid = mesh_native_attr(req, "iid", MESH_ATTR_U64);
    const size_t count = in[0]->layout[MESH_VECTOR_LENGTH], tape = in[1]->layout[MESH_VECTOR_LENGTH];
    if (!iid || req->attr_count != 1 || iid->as.u64 != 1 || count < 3 || !tape)
        return MESH_INVALID;
    if (in[0]->info.domain != Q || in[1]->info.domain != Q)
        return MESH_UNSUPPORTED;
    const size_t n = count - 2, stride = n == 1 ? 1 : bit_length(n - 1);
    if ((n & (n - 1)) || tape % stride)
        return MESH_INVALID;

    /* The reduced sum's denominator divides the product over distinct
     * table entries. The count contributes logarithmic growth. Include
     * the squared range and products used by the concentration check. */
    const size_t draws = tape / stride, distinct = draws < n ? draws : n;
    size_t bits, steps;
    if (!mesh_api_add_size(in[0]->info.coefficient_bits_upper, 1, &bits) ||
        !mesh_api_mul_size(bits, distinct + 6, &bits) ||
        !mesh_api_add_size(bits, 2 * bit_length(draws) + 4, &bits) ||
        !mesh_api_add_size(count, tape, &steps) || !mesh_api_add_size(steps, 8, &steps) ||
        !mesh_api_mul_size(steps, 6, &steps))
        return MESH_RANGE;
    if (bits < in[1]->info.coefficient_bits_upper)
        bits = in[1]->info.coefficient_bits_upper;
    MeshApiStatus s = mesh_vector_metadata(Q, FIELDS, bits, out);
    return s == MESH_OK ? dense_bound(out, bits, steps, 10, bound) : s;
}

/* For delta=p/q in (0,1), log(2/delta) <= log2(2q) <= 1+bits(q).
 * Compare after clearing the positive denominator. This rounds the
 * required sample count up without floating-point logs or division. */
static MeshApiStatus sufficient(MeshContext *ctx, const MeshNum *range, const MeshNum *epsilon,
                                const MeshNum *delta, const MeshNum *draws)
{
    MeshNum log_bound = {0}, square = {0}, rhs = {0}, tolerance = {0}, twice = {0}, lhs = {0};
    MeshApiStatus s = mesh_num_u64(ctx, Q, 1 + mesh_num_bits(Q, delta), &log_bound);
    if (s == MESH_OK)
        s = mesh_num_mul(ctx, Q, range, range, &square);
    if (s == MESH_OK)
        s = mesh_num_mul(ctx, Q, &square, &log_bound, &rhs);
    if (s == MESH_OK)
        s = mesh_num_mul(ctx, Q, epsilon, epsilon, &tolerance);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, draws, draws, &twice);
    if (s == MESH_OK)
        s = mesh_num_mul(ctx, Q, &twice, &tolerance, &lhs);
    int cmp = 0;
    if (s == MESH_OK)
        s = mesh_num_compare(ctx, Q, &lhs, &rhs, &cmp);
    mesh_num_clear(ctx, &log_bound);
    mesh_num_clear(ctx, &square);
    mesh_num_clear(ctx, &rhs);
    mesh_num_clear(ctx, &tolerance);
    mesh_num_clear(ctx, &twice);
    mesh_num_clear(ctx, &lhs);
    return s == MESH_OK && cmp < 0 ? MESH_GUARANTEE : s;
}

static MeshApiStatus estimate(MeshContext *ctx, const MeshNum *model, size_t n, const MeshNum *bits,
                              size_t length, MeshNum *out)
{
    const MeshNum *epsilon = model, *delta = model + 1, *table = model + 2;
    if (epsilon->numerator.sign <= 0 || delta->numerator.sign <= 0)
        return MESH_INVALID;
    const size_t stride = n == 1 ? 1 : bit_length(n - 1);
    const MeshNum *lo = table, *hi = table;
    MeshNum one = {0}, range = {0}, sum = {0};
    MeshApiStatus s = mesh_num_i64(ctx, Q, 1, &one);
    int cmp = 0;
    if (s == MESH_OK)
        s = mesh_num_compare(ctx, Q, delta, &one, &cmp);
    if (s == MESH_OK && cmp >= 0)
        s = MESH_INVALID;
    for (size_t i = 1; s == MESH_OK && i < n; ++i) {
        s = mesh_num_compare(ctx, Q, table + i, lo, &cmp);
        if (s == MESH_OK && cmp < 0)
            lo = table + i;
        s = s == MESH_OK ? mesh_num_compare(ctx, Q, table + i, hi, &cmp) : s;
        if (s == MESH_OK && cmp > 0)
            hi = table + i;
    }
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, hi, lo, &range);
    if (s == MESH_OK)
        s = mesh_num_u64(ctx, Q, length / stride, out + DRAWS);
    const bool constant = !range.numerator.sign;
    if (s == MESH_OK && !constant)
        s = sufficient(ctx, &range, epsilon, delta, out + DRAWS);
    for (size_t i = 0; s == MESH_OK && i < length; i += stride) {
        size_t index = 0;
        for (size_t j = 0; j < stride; ++j) {
            int64_t bit;
            if (mesh_num_get_i64(Q, bits + i + j, &bit) != MESH_OK || (bit != 0 && bit != 1)) {
                s = MESH_INVALID;
                break;
            }
            index = 2 * index + (size_t)bit;
        }
        if (s == MESH_OK && !constant) {
            MeshNum next = {0};
            s = mesh_num_add(ctx, Q, &sum, table + index, &next);
            if (s == MESH_OK) {
                mesh_num_clear(ctx, &sum);
                sum = next;
            }
        }
    }
    if (s == MESH_OK)
        s = constant ? mesh_num_copy(ctx, lo, out + MEAN)
                     : mesh_num_div(ctx, Q, &sum, out + DRAWS, out + MEAN);
    if (s == MESH_OK && !constant)
        s = mesh_num_copy(ctx, epsilon, out + ERROR);
    if (s == MESH_OK)
        s = constant ? mesh_num_copy(ctx, &one, out + CONFIDENCE)
                     : mesh_num_sub(ctx, Q, &one, delta, out + CONFIDENCE);
    mesh_num_clear(ctx, &one);
    mesh_num_clear(ctx, &range);
    mesh_num_clear(ctx, &sum);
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
    const size_t count = in[0]->layout[MESH_VECTOR_LENGTH], length = in[1]->layout[MESH_VECTOR_LENGTH];
    const MeshNum *model = NULL, *bits = NULL;
    if (s == MESH_OK)
        s = mesh_api_charge(ctx, count + length);
    if (s == MESH_OK)
        s = dense_entries(inputs[0], &model);
    if (s == MESH_OK)
        s = dense_entries(inputs[1], &bits);
    if (s != MESH_OK)
        return s;

    MeshValue *result = NULL;
    MeshNum *entries;
    uint64_t *ids;
    s = mesh_vector_new(ctx, &meta, &result, &ids, &entries);
    if (s == MESH_OK)
        s = estimate(ctx, model, count - 2, bits, length, entries);
    if (s != MESH_OK)
        mesh_value_release(result);
    else {
        for (size_t i = 0; i < FIELDS; ++i)
            ids[i] = i;
        dense_measure(result, entries, FIELDS);
        *out = result;
    }
    return s;
}

const MeshNativeModule mesh_monte_module = {routes, 1, NULL, probe, run, NULL, NULL, NULL, NULL};
