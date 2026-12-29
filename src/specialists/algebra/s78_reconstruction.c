/* S78 — linear integer convolution through two independent NTT fields.
 * Each residue operation is available separately. The signed route uses
 * the same kernels and reuses their scratch space, charging both passes. */
#include "core/ntt.h"
#include "core/vector.h"
#include <string.h>

#define P UINT32_C(2013265921)
#define Q UINT32_C(1811939329)
#define PRODUCT ((uint64_t)P * Q)

typedef struct {
    uint32_t prime, generator;
} Field;

static const Field fields[] = {{P, 31}, {Q, 13}};

/* A 2^26-th root with half power -1 has order 2^26 modulo every
 * prime divisor of p. Each divisor therefore exceeds sqrt(p), proving
 * primality as well as the required orders at every shorter length. */
static bool certified(Field field, size_t length)
{
    const uint32_t p = field.prime, order = UINT32_C(1) << 26;
    return length && !(length & (length - 1)) && length <= order &&
           (p - 1) % order == 0 &&
           mesh_ntt_power(field.generator, (p - 1) / 2, p) == p - 1;
}

static int variant(const MeshBuiltinRoute *route)
{
    if (!strcmp(route->operation_id, "signal.convolve_p2013265921"))
        return 0;
    if (!strcmp(route->operation_id, "signal.convolve_p1811939329"))
        return 1;
    return 2;
}

static MeshApiStatus plan(const MeshMetadata *const *in, int mode, MeshMetadata *out,
                          MeshApiBound *bound, size_t *length)
{
    size_t work = 8192, n = in[0]->layout[MESH_VECTOR_LENGTH], m = in[1]->layout[MESH_VECTOR_LENGTH];
    for (size_t i = 0; i < 2; ++i) {
        if (in[i]->info.domain != MESH_DOMAIN_Z)
            return MESH_UNSUPPORTED;
        const size_t limbs = in[i]->info.coefficient_bits_upper / 32 + 1;
        size_t cost = 256;
        if (!mesh_ntt_add_work(limbs, 48, &cost) ||
            !mesh_ntt_add_work(in[i]->layout[MESH_VECTOR_LENGTH], cost, &work))
            return MESH_BUDGET;
    }
    if (!n || !m)
        return MESH_INVALID;
    size_t result, stages = 0;
    if (!mesh_api_add_size(n, m - 1, &result))
        return MESH_BUDGET;
    if (result > (UINT32_C(1) << 26))
        return MESH_UNSUPPORTED;
    *length = 1;
    while (*length < result) {
        *length <<= 1;
        ++stages;
    }
    MeshApiStatus s = mesh_vector_metadata(MESH_DOMAIN_Z, result, mode == 2 ? 61 : 31, out);
    if (s != MESH_OK)
        return s;
    size_t forward, reverse, scratch;
    const size_t passes = mode == 2 ? 2 : 1;
    if (!mesh_ntt_work(*length, stages, false, &forward) ||
        !mesh_ntt_work(*length, stages, true, &reverse) ||
        !mesh_ntt_add_work(forward, 2 * passes, &work) ||
        !mesh_ntt_add_work(reverse, passes, &work) ||
        !mesh_ntt_add_work(*length, 384, &work) ||
        !mesh_api_add_size(work, out->info.stored_bytes, &work) ||
        !mesh_api_mul_size(*length, 3 * sizeof(uint32_t), &scratch) ||
        !mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes))
        return MESH_BUDGET;
    bound->work = work;
    return MESH_OK;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    size_t length;
    return req->attr_count ? MESH_INVALID : plan(in, variant(route), out, bound, &length);
}

typedef struct {
    size_t n;
    const MeshNum *entries;
    uint64_t maximum;
} Input;

static MeshApiStatus inspect(const MeshValue *v, Input *input)
{
    const uint64_t *ids;
    MeshApiStatus s = mesh_vector_view(v, &input->n, &ids, &input->entries);
    if (s != MESH_OK)
        return s;
    input->maximum = 0;
    for (size_t i = 0; i < input->n; ++i) {
        if (ids[i] != i)
            return MESH_INVALID;
        const MeshInteger *x = &input->entries[i].numerator;
        const uint32_t *d = x->heap ? x->heap : x->small;
        /* Saturate above the CRT range. An all-zero partner still
         * certifies a zero result, regardless of this input's width. */
        uint64_t a = x->size > 2 ? UINT64_MAX : x->size ? d[0] : 0;
        if (x->size == 2)
            a |= (uint64_t)d[1] << 32;
        if (a > input->maximum)
            input->maximum = a;
    }
    return MESH_OK;
}

static void residues(uint32_t *a, const Input *input, size_t length, Field field)
{
    const uint32_t p = field.prime;
    for (size_t i = 0; i < input->n; ++i) {
        const MeshInteger *x = &input->entries[i].numerator;
        const uint32_t *d = x->heap ? x->heap : x->small;
        uint64_t r = 0;
        for (size_t j = x->size; j; --j)
            r = ((r << 32) | d[j - 1]) % p;
        a[i] = (uint32_t)(x->sign < 0 && r ? p - r : r);
    }
    memset(a + input->n, 0, (length - input->n) * sizeof *a);
    mesh_ntt_transform(a, length, false, p, field.generator);
}

static void convolve(Field field, const Input *a, const Input *b, size_t length,
                     uint32_t *left, uint32_t *right)
{
    residues(left, a, length, field);
    residues(right, b, length, field);
    for (size_t i = 0; i < length; ++i)
        left[i] = (uint32_t)((uint64_t)left[i] * right[i] % field.prime);
    mesh_ntt_transform(left, length, true, field.prime, field.generator);
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    const int mode = variant(route);
    const MeshMetadata *meta[] = {&in[0]->meta, &in[1]->meta};
    MeshMetadata result;
    MeshApiBound bound = {0};
    size_t length = 0;
    MeshApiStatus s = req->attr_count ? MESH_INVALID : plan(meta, mode, &result, &bound, &length);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    Input a, b = {0};
    s = inspect(in[0], &a);
    if (s == MESH_OK)
        s = inspect(in[1], &b);
    /* Each coefficient has at most min(n,m) products. Compare by
     * division so even a rejected bound cannot overflow. */
    if (s == MESH_OK && mode == 2 && a.maximum &&
        b.maximum > (PRODUCT / 2) / a.maximum / (a.n < b.n ? a.n : b.n))
        s = MESH_GUARANTEE;
    for (int i = 0; s == MESH_OK && i < 2; ++i)
        if ((mode == 2 || mode == i) && !certified(fields[i], length))
            s = MESH_GUARANTEE;
    const size_t bytes = 3 * length * sizeof(uint32_t);
    uint32_t *buf = NULL;
    MeshValue *v = NULL;
    uint64_t *ids = NULL;
    MeshNum *values = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, bytes, (void **)&buf);
    if (s == MESH_OK)
        s = mesh_vector_new(ctx, &result, &v, &ids, &values);
    if (s == MESH_OK) {
        uint32_t *second = buf + length, *scratch = second + length;
        convolve(fields[mode == 1], &a, &b, length, buf, scratch);
        uint32_t inverse = 0;
        if (mode == 2) {
            convolve(fields[1], &a, &b, length, second, scratch);
            inverse = mesh_ntt_power(P % Q, Q - 2, Q);
        }
        for (size_t i = 0; i < result.layout[MESH_VECTOR_LENGTH] && s == MESH_OK; ++i) {
            int64_t x = buf[i];
            if (mode == 2) {
                const uint64_t delta = (second[i] + Q - buf[i] % Q) % Q;
                const uint64_t r = buf[i] + (uint64_t)P * (delta * inverse % Q);
                x = r > PRODUCT / 2 ? -(int64_t)(PRODUCT - r) : (int64_t)r;
            }
            ids[i] = i;
            s = mesh_num_i64(ctx, MESH_DOMAIN_Z, x, &values[i]);
        }
    }
    if (buf)
        mesh_api_free(ctx, buf, bytes);
    mesh_api_end_kernel(ctx);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

#define CONVOLUTION(PIN, OP)                                                                                 \
    {"S78", "S78.convolution." PIN ".v1", "signal.convolve_" OP, 2,                                          \
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,                                      \
     MESH_PRECISION_EXACT, &mesh_reconstruction_module, false}

static const MeshBuiltinRoute routes[] = {
    CONVOLUTION("p2013265921", "p2013265921"),
    CONVOLUTION("p1811939329", "p1811939329"),
    CONVOLUTION("integer", "integer")
};

const MeshNativeModule mesh_reconstruction_module = {
    routes, sizeof routes / sizeof routes[0], NULL, probe, run, NULL, NULL, NULL, NULL};
