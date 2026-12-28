/* S41 — finite field convolution. */
/* Transform residues by a radix-2 number-theoretic transform or compute linear convolution modulo
 * 998244353. Use canonical residues. Transform length must be a power of two from 1 through
 * 2^23. Generator 3 supplies the roots. */
/* Length L uses O(L log L) operations and O(L) storage. Convolution uses direct products for nm ≤
 * 64 and otherwise pads for three transforms. */

#include "core/ntt.h"
#include "specialists/linear/structured_numeric_module.h"

enum { MESH_CONVOLUTION_LENGTH = 0 };

#define PRIME UINT32_C(998244353)
#define MAX_NTT (UINT32_C(1) << 23)

static MeshApiStatus field_meta(size_t n, MeshMetadata *meta)
{
    size_t bytes;
    if (!mesh_api_mul_size(n, sizeof(uint32_t), &bytes))
        return MESH_BUDGET;
    *meta = mesh_api_metadata(MESH_KIND_FIELD_MOD, bytes, n, 0);
    meta->layout[MESH_CONVOLUTION_LENGTH] = n;
    meta->info.domain = MESH_DOMAIN_MODULAR;
    meta->info.guarantee = MESH_PRECISION_EXACT;
    meta->info.coefficient_bits_upper = 30;
    return MESH_OK;
}

static void transform(uint32_t *a, size_t n, bool inverse)
{
    mesh_ntt_transform(a, n, inverse, PRIME, 3);
}

static bool field_direct_convolution(size_t n, size_t m)
{
    return m && n <= 64 / m;
}

MeshApiStatus mesh_structured_numeric_field_import(MeshContext *ctx, const char *id, const void *data,
                                                   size_t size, MeshValue **out)
{
    if (strcmp(id, "signal.modular@1"))
        return MESH_UNSUPPORTED;
    if (size != sizeof(MeshModularSignalInput))
        return MESH_INVALID;
    const MeshModularSignalInput *in = data;
    if (in->length && !in->coefficients)
        return MESH_INVALID;
    MeshMetadata meta;
    MeshApiStatus s = field_meta(in->length, &meta);
    if (s != MESH_OK)
        return s;
    size_t work = 2; /* The final loop test also visits the stop branch. */
    if (!mesh_ntt_add_work(in->length, 6, &work) || !mesh_api_add_size(work, meta.info.stored_bytes, &work))
        return MESH_BUDGET;
    s = mesh_api_charge(ctx, work);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < in->length; i++)
        if (in->coefficients[i] >= PRIME)
            return MESH_INVALID;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s == MESH_OK) {
        if (in->length)
            memcpy(v->data.native.payload, in->coefficients, meta.info.stored_bytes);
        *out = v;
    }
    return s;
}

MeshApiStatus mesh_structured_numeric_field_probe(const MeshBuiltinRoute *route,
                                                  const MeshMetadata *const *in, const MeshRequest *req,
                                                  MeshMetadata *out, MeshApiBound *bound)
{
    const bool convolution = !strcmp(route->operation_id, "signal.convolve");
    const MeshAttr *inverse = NULL;
    size_t n = in[0]->layout[MESH_CONVOLUTION_LENGTH], m = 0, result = n, length = n, stages = 0;
    if (convolution) {
        if (req->attr_count)
            return MESH_INVALID;
        m = in[1]->layout[MESH_CONVOLUTION_LENGTH];
        if (!n || !m)
            result = 0;
        else if (!mesh_api_add_size(n, m - 1, &result))
            return MESH_BUDGET;
        length = 1;
        while (length < result && length < MAX_NTT) {
            length <<= 1;
            ++stages;
        }
        if (length < result)
            return MESH_UNSUPPORTED;
    } else {
        if (req->attr_count > 1)
            return MESH_INVALID;
        inverse = mesh_native_attr(req, "inverse", MESH_ATTR_BOOL);
        if (req->attr_count && !inverse)
            return MESH_INVALID;
        if (!n || n > MAX_NTT || (n & (n - 1)))
            return MESH_INVALID;
        for (size_t i = n; i > 1; i >>= 1)
            ++stages;
    }
    MeshApiStatus s = field_meta(result, out);
    if (s != MESH_OK)
        return s;
    /* Fixed metadata, allocation and dispatch bookkeeping plus length
     * scans. mesh_native_new clears the entire output under this precharge. */
    const size_t bytes = out->info.stored_bytes;
    size_t work = 512 + 16 * (stages + 1), scratch = 0;
    if (!mesh_api_add_size(work, bytes ? bytes : 1, &work))
        return MESH_BUDGET;
    if (!convolution) {
        size_t transform_units;
        if (!mesh_ntt_work(length, stages, inverse && inverse->as.boolean, &transform_units) ||
            !mesh_api_add_size(work, transform_units, &work) || !mesh_api_add_size(work, bytes, &work))
            return MESH_BUDGET;
    } else if (result && field_direct_convolution(n, m)) {
        /* Three indexed reads, one write, a modular multiply/add and loop
         * control per pair, with separate outer visits and stop tests. */
        if (!mesh_ntt_add_work(n * m, 24, &work) || !mesh_ntt_add_work(n + 1, 16, &work))
            return MESH_BUDGET;
    } else if (result) {
        size_t forward, reverse;
        if (!mesh_ntt_work(length, stages, false, &forward) ||
            !mesh_ntt_work(length, stages, true, &reverse) || !mesh_ntt_add_work(forward, 2, &work) ||
            !mesh_api_add_size(work, reverse, &work) ||
            !mesh_ntt_add_work(length, 12, &work) || /* Pointwise modular products. */
            !mesh_api_mul_size(length, 2 * sizeof(uint32_t), &scratch) ||
            !mesh_api_add_size(work, scratch, &work) || /* Padding zeroes. */
            !mesh_api_add_size(work, in[0]->info.stored_bytes, &work) ||
            !mesh_api_add_size(work, in[1]->info.stored_bytes, &work) ||
            !mesh_api_add_size(work, bytes, &work))
            return MESH_BUDGET;
    }
    if (!mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes))
        return MESH_BUDGET;
    bound->work = work;
    return MESH_OK;
}

MeshApiStatus mesh_structured_numeric_field_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                const MeshValue *const *in, const MeshRequest *req,
                                                MeshValue **out)
{
    const MeshMetadata *inputs[2] = {&in[0]->meta, NULL};
    bool convolution = !strcmp(route->operation_id, "signal.convolve");
    if (convolution)
        inputs[1] = &in[1]->meta;
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_structured_numeric_field_probe(route, inputs, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s == MESH_OK && !convolution) {
        size_t n = meta.layout[MESH_CONVOLUTION_LENGTH];
        memcpy(v->data.native.payload, in[0]->data.native.payload, n * sizeof(uint32_t));
        const MeshAttr *inv = mesh_native_attr(req, "inverse", MESH_ATTR_BOOL);
        transform(v->data.native.payload, n, inv && inv->as.boolean);
    } else if (s == MESH_OK && meta.layout[MESH_CONVOLUTION_LENGTH] &&
               field_direct_convolution(in[0]->meta.layout[MESH_CONVOLUTION_LENGTH],
                                        in[1]->meta.layout[MESH_CONVOLUTION_LENGTH])) {
        const uint32_t *a = in[0]->data.native.payload, *b = in[1]->data.native.payload;
        uint32_t *result = v->data.native.payload;
        for (size_t i = 0; i < in[0]->meta.layout[MESH_CONVOLUTION_LENGTH]; ++i)
            for (size_t j = 0; j < in[1]->meta.layout[MESH_CONVOLUTION_LENGTH]; ++j)
                result[i + j] = (uint32_t)(((uint64_t)a[i] * b[j] + result[i + j]) % PRIME);
    } else if (s == MESH_OK && meta.layout[MESH_CONVOLUTION_LENGTH]) {
        size_t len = 1;
        while (len < meta.layout[MESH_CONVOLUTION_LENGTH])
            len <<= 1;
        size_t bytes = len * 2 * sizeof(uint32_t);
        uint32_t *buf = NULL;
        s = mesh_api_alloc(ctx, bytes, (void **)&buf);
        if (s == MESH_OK) {
            memset(buf, 0, bytes);
            uint32_t *b = buf + len;
            memcpy(buf, in[0]->data.native.payload,
                   in[0]->meta.layout[MESH_CONVOLUTION_LENGTH] * sizeof(uint32_t));
            memcpy(b, in[1]->data.native.payload,
                   in[1]->meta.layout[MESH_CONVOLUTION_LENGTH] * sizeof(uint32_t));
            transform(buf, len, false);
            transform(b, len, false);
            for (size_t i = 0; i < len; i++)
                buf[i] = (uint32_t)((uint64_t)buf[i] * b[i] % PRIME);
            transform(buf, len, true);
            memcpy(v->data.native.payload, buf, meta.info.stored_bytes);
            mesh_api_free(ctx, buf, bytes);
        }
    }
    if (s == MESH_OK)
        *out = v;
    else if (v)
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}
