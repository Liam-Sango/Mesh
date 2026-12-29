/* S91. Each transfer row is the expansion of (AX+b)^alpha.
 * Layout: dimension, order, basis size, common denominator log bound.
 * coefficient_bits_upper covers even numerators lifted to that denominator. */
#include "specialists/process/moments.h"
#include <string.h>

#define Q MESH_DOMAIN_Q

size_t mesh_multi_index_count(size_t d, size_t k)
{
    size_t result = 1, n = moment_add(d, k);
    if (n == SIZE_MAX)
        return SIZE_MAX;
    size_t m = d < k ? d : k;
    for (size_t j = 1; j <= m; ++j) {
        size_t factor = n - m + j, g = mesh_num_gcd_u64(factor, j);
        result = moment_mul(result / (j / g), factor / g);
        if (result == SIZE_MAX)
            break;
    }
    return result;
}

void mesh_multi_index_next(uint64_t *alpha, size_t d)
{
    uint64_t tail = alpha[d - 1];
    alpha[d - 1] = 0;
    size_t i = d - 1;
    while (i && !alpha[i - 1])
        --i;
    if (i)
        --alpha[i - 1];
    alpha[i] = tail + 1;
}

MeshApiStatus moment_metadata(MeshKind kind, size_t d, size_t k, size_t bits, size_t log_den,
                              MeshMetadata *out)
{
    size_t n = mesh_multi_index_count(d, k);
    size_t terms = kind == MESH_KIND_TRANSFER ? moment_mul(n, n) : n;
    size_t bytes = moment_mul(terms, sizeof(MeshNum)), heap;
    if (bits == SIZE_MAX || bytes == SIZE_MAX || !mesh_num_heap_bound(Q, bits, terms, &heap))
        return MESH_BUDGET;
    *out = mesh_api_metadata(kind, bytes, 0, 0);
    out->layout[0] = d;
    out->layout[1] = k;
    out->layout[2] = n;
    out->layout[3] = log_den;
    out->info.domain = Q;
    out->info.terms_upper = terms;
    out->info.coefficient_bits_upper = bits;
    out->retained_bytes = moment_add(out->retained_bytes, heap);
    return out->retained_bytes == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

MeshApiStatus moment_bound(const MeshMetadata *meta, size_t ops, size_t cells, size_t extra,
                           MeshApiBound *bound)
{
    size_t unit, scratch, heap, bits = meta->info.coefficient_bits_upper;
    if (!mesh_num_bound(Q, bits, &unit, &scratch) || !mesh_num_heap_bound(Q, bits, cells, &heap))
        return MESH_BUDGET;
    extra = moment_add(extra, moment_add(heap, moment_mul(cells, sizeof(MeshNum))));
    bound->live_bytes = moment_add(meta->retained_bytes, moment_add(extra, moment_mul(2, scratch)));
    bound->work = moment_add(moment_mul(unit, ops), moment_mul(4, bound->live_bytes));
    return bound->work == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

MeshApiStatus moment_begin(MeshContext *ctx, const MeshMetadata *meta, const MeshApiBound *bound)
{
    MeshApiStatus s = mesh_api_check_metadata(ctx, meta);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound->work, bound->live_bytes);
    return s == MESH_OK ? mesh_api_begin_kernel(ctx, bound->work) : s;
}

void moment_clear(MeshContext *ctx, MeshNum *a, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        mesh_num_clear(ctx, a + i);
}

MeshApiStatus moment_accumulate(MeshContext *ctx, MeshNum *sum, const MeshNum *a, const MeshNum *b)
{
    if (!a->numerator.sign || !b->numerator.sign)
        return MESH_OK;
    MeshNum product = {0}, result = {0};
    MeshApiStatus s = mesh_num_mul(ctx, Q, a, b, &product);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, sum, &product, &result);
    mesh_num_clear(ctx, &product);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, sum);
        *sum = result;
    }
    return s;
}

static void destroy(MeshValue *v)
{
    if (v->data.native.payload)
        moment_clear(v->context, v->data.native.payload, v->meta.info.terms_upper);
}

static MeshApiStatus independent_row(MeshContext *ctx, MeshNum *row, const MeshNum *local,
                                     size_t d, size_t k, const uint64_t *alpha)
{
    MeshApiStatus s = mesh_num_u64(ctx, Q, 1, row);
    for (size_t i = 0; i < d && s == MESH_OK; ++i) {
        if (!alpha[i])
            continue;
        MeshNum product = {0};
        s = mesh_num_mul(ctx, Q, row, local + i * (k + 1) + alpha[i], &product);
        mesh_num_clear(ctx, row);
        *row = product;
    }
    return s;
}

/* Row alpha is row alpha-e_i multiplied by the ith affine form.
 * The parent has smaller degree, so all source rows are complete. */
static MeshApiStatus expand(MeshContext *ctx, MeshNum *table, const MeshNum *affine,
                            size_t d, size_t n, uint64_t *alpha, uint64_t *beta)
{
    MeshApiStatus s = mesh_num_u64(ctx, Q, 1, table);
    for (size_t i = 1; i < n && s == MESH_OK; ++i) {
        mesh_multi_index_next(alpha, d);
        size_t axis = 0;
        while (!alpha[axis])
            ++axis;
        --alpha[axis];
        const MeshNum *parent = table + n * mesh_multi_index_rank(alpha, d);
        ++alpha[axis];
        MeshNum *row = table + n * i;
        memset(beta, 0, d * sizeof *beta);
        /* The parent has strictly lower total degree. In graded order
         * every possible nonzero parent column precedes row i. */
        const MeshNum *linear = affine + axis * d;
        for (size_t j = 0; j < i && s == MESH_OK; ++j, mesh_multi_index_next(beta, d)) {
            if (!parent[j].numerator.sign)
                continue;
            s = moment_accumulate(ctx, row + j, parent + j, affine + d * d + axis);
            for (size_t a = 0; a < d && s == MESH_OK; ++a) {
                if (!linear[a].numerator.sign)
                    continue;
                ++beta[a];
                size_t column = mesh_multi_index_rank(beta, d);
                --beta[a];
                s = moment_accumulate(ctx, row + column, parent + j, linear + a);
            }
        }
    }
    return s;
}

static MeshApiStatus import_moments(MeshContext *ctx, const char *format, const void *data,
                                    size_t bytes, MeshValue **out)
{
    bool transfer = !strcmp(format, "moments.transfer@1");
    if (!transfer && strcmp(format, "moments.raw@1"))
        return MESH_UNSUPPORTED;
    const MeshMomentsInput *x = data;
    const MeshMomentTransferInput *t = data;
    if (!data || bytes != (transfer ? sizeof *t : sizeof *x))
        return MESH_INVALID;
    size_t d = transfer ? t->dimensions : x->dimensions;
    size_t k = transfer ? t->order : x->order;
    bool local = !transfer && x->independent;
    if (!d || (transfer ? !t->matrix || !t->offset : !x->values))
        return MESH_INVALID;
    size_t n = mesh_multi_index_count(d, k), terms = transfer ? moment_mul(n, n) : n;
    size_t count = transfer ? moment_mul(d, moment_add(d, 1)) :
                   local ? moment_mul(d, moment_add(k, 1)) : n;
    size_t storage = moment_mul(count, sizeof(MeshNum));
    size_t indices = moment_mul(d, 2 * sizeof(uint64_t));
    size_t total = moment_add(storage, indices);
    if (terms > ctx->config.budget.max_terms || count > ctx->config.budget.max_terms ||
        total == SIZE_MAX || moment_mul(terms, sizeof(MeshNum)) == SIZE_MAX)
        return MESH_BUDGET;
    if (!transfer && count != x->count)
        return MESH_INVALID;
    /* Each rank uses at most d binomials with at most min(d,k) factors. */
    size_t visits = moment_mul(terms, moment_add(d, 1));
    if (transfer)
        visits = moment_mul(visits, moment_mul(d, moment_add(1, d < k ? d : k)));
    size_t work = moment_add(total, moment_mul(16, visits));
    if (work == SIZE_MAX)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_charge(ctx, work);
    void *buf = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, total, &buf);
    if (s != MESH_OK)
        return s;
    memset(buf, 0, total);
    MeshNum *src = buf;
    uint64_t *alpha = (void *)(src + count);
    MeshDenominatorBound den = {.lcm = 1};
    size_t width = 1;
    for (size_t i = 0; i < count && s == MESH_OK; ++i) {
        const MeshNumberInput *item = !transfer ? x->values + i :
                                      i < d * d ? t->matrix + i : t->offset + (i - d * d);
        s = mesh_num_import(ctx, Q, item, src + i);
        if (s != MESH_OK)
            break;
        if (!transfer && (!i || (local && !(i % (k + 1))))) {
            int64_t value;
            if (mesh_num_get_i64(Q, src + i, &value) != MESH_OK || value != 1)
                s = MESH_INVALID;
        }
        size_t bits = mesh_num_bits(Q, src + i);
        if (bits > width)
            width = bits;
        mesh_num_denominator_add(&den, src + i);
    }
    /* A degree k product uses at most k input factors and (d+1)^k
     * summands. All denominators divide the kth power of a shared LCM. */
    size_t factors = transfer ? k : local ? (d < k ? d : k) : 1;
    size_t log_den = moment_mul(factors, mesh_num_denominator_log2(den));
    if (transfer)
        width = moment_add(width, mesh_api_ceil_log2(d + 1));
    size_t bits = factors ? moment_add(log_den, moment_mul(factors, width)) : 1;
    MeshMetadata meta = {0};
    if (s == MESH_OK)
        s = moment_metadata(transfer ? MESH_KIND_TRANSFER : MESH_KIND_MOMENTS, d, k, bits,
                            log_den, &meta);
    MeshValue *v = NULL;
    if (s == MESH_OK)
        s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s == MESH_OK) {
        MeshNum *dst = v->data.native.payload;
        if (transfer)
            s = expand(ctx, dst, src, d, n, alpha, alpha + d);
        else if (local)
            for (size_t i = 0; i < n && s == MESH_OK; ++i, mesh_multi_index_next(alpha, d))
                s = independent_row(ctx, dst + i, src, d, k, alpha);
        else {
            memcpy(dst, src, storage);
            memset(src, 0, storage);
        }
    }
    moment_clear(ctx, src, count);
    mesh_api_free(ctx, buf, total);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

static MeshApiStatus probe(const MeshBuiltinRoute *r, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *v = inputs[0];
    size_t d = v->layout[0], k = v->layout[1], n = v->layout[2];
    size_t bits = v->info.coefficient_bits_upper;
    if (r->output == MESH_KIND_NUM_Q) {
        const MeshAttr *a = mesh_native_attr(req, "orders", MESH_ATTR_U64_LIST);
        if (req->attr_count != 1 || !a || a->as.u64_list.length != d || !a->as.u64_list.data)
            return MESH_INVALID;
        size_t left = k;
        for (size_t i = 0; i < d; ++i) {
            if (a->as.u64_list.data[i] > left)
                return MESH_INVALID;
            left -= a->as.u64_list.data[i];
        }
        *out = mesh_native_scalar_metadata(Q, bits);
        MeshApiStatus s = moment_bound(out, 1, 1, 0, bound);
        if (s != MESH_OK)
            return s;
        size_t rank = moment_mul(d, moment_add(1, d < k ? d : k));
        bound->work = moment_add(bound->work, moment_mul(16, rank));
        return bound->work == SIZE_MAX ? MESH_BUDGET : MESH_OK;
    }
    const MeshMetadata *t = inputs[1];
    if (req->attr_count || d != t->layout[0] || k != t->layout[1])
        return MESH_INVALID;
    /* Common denominator of the dot products divides that of the inputs
     * multiplied together. Add widths at each step of a composed graph. */
    bits = moment_add(moment_add(bits, t->info.coefficient_bits_upper), mesh_api_ceil_log2(n));
    MeshApiStatus s = moment_metadata(MESH_KIND_MOMENTS, d, k, bits,
                                      moment_add(v->layout[3], t->layout[3]), out);
    return s == MESH_OK ? moment_bound(out, moment_mul(2, moment_mul(n, n)), 2, 0, bound) : s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *meta[] = {&inputs[0]->meta, r->input_count == 2 ? &inputs[1]->meta : NULL};
    MeshMetadata result;
    MeshApiBound bound = {0};
    MeshApiStatus s = probe(r, meta, req, &result, &bound);
    if (s == MESH_OK)
        s = moment_begin(ctx, &result, &bound);
    if (s != MESH_OK)
        return s;
    const MeshNum *values = inputs[0]->data.native.payload;
    if (r->output == MESH_KIND_NUM_Q) {
        const MeshAttr *a = mesh_native_attr(req, "orders", MESH_ATTR_U64_LIST);
        size_t i = mesh_multi_index_rank(a->as.u64_list.data, meta[0]->layout[0]);
        s = mesh_native_number(ctx, Q, values + i, out);
    } else {
        MeshValue *v = NULL;
        s = mesh_native_new(ctx, &result, result.info.stored_bytes, &v);
        if (s == MESH_OK) {
            size_t n = result.layout[2];
            MeshNum *dst = v->data.native.payload;
            const MeshNum *table = inputs[1]->data.native.payload;
            for (size_t i = 0; i < n && s == MESH_OK; ++i)
                for (size_t j = 0; j < n && s == MESH_OK; ++j)
                    s = moment_accumulate(ctx, dst + i, table + i * n + j, values + j);
        }
        if (s == MESH_OK)
            *out = v;
        else
            mesh_value_release(v);
    }
    mesh_api_end_kernel(ctx);
    return s;
}

static const MeshBuiltinRoute routes[] = {
    {"S91", "S91.moments.apply.v1", "moments.apply", 2, {MESH_KIND_MOMENTS, MESH_KIND_TRANSFER},
     MESH_KIND_MOMENTS, MESH_PRECISION_EXACT, &mesh_moments_module, false},
    {"S91", "S91.moments.get.v1", "moments.get", 1, {MESH_KIND_MOMENTS}, MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT, &mesh_moments_module, false}
};

const MeshNativeModule mesh_moments_module = {
    .routes = routes, .route_count = 2, .import = import_moments, .probe = probe,
    .run = run, .destroy = destroy
};
