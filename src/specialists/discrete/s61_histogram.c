/* S61. A table indexed only by histograms certifies permutation invariance. */
#include "specialists/discrete/symmetry.h"

#define Q MESH_DOMAIN_Q

/* Compute C(n+d-1,min(n,d-1)), cancelling before multiplying. Every
 * intermediate is integral. Stop as soon as the declared table is too small. */
static MeshApiStatus check_count(MeshContext *ctx, const MeshHistogramInput *x)
{
    size_t k = x->n < x->d - 1 ? x->n : x->d - 1;
    size_t base = k == x->n ? x->d - 1 : x->n;
    size_t count = 1;
    for (size_t i = 1; i <= k; ++i) {
        MeshApiStatus s = mesh_api_charge(ctx, 256);
        if (s != MESH_OK)
            return s;
        size_t a = sym_add(base, i);
        size_t gcd = mesh_num_gcd_u64(a, i);
        count = sym_mul(count / (i / gcd), a / gcd);
        if (a == SIZE_MAX || count == SIZE_MAX || count > ctx->config.budget.max_terms)
            return MESH_BUDGET;
        if (count > x->count)
            return MESH_INVALID;
    }
    return count == x->count ? MESH_OK : MESH_INVALID;
}

static void destroy(MeshValue *v)
{
    MeshNum *table = v->data.native.payload;
    if (table)
        for (size_t i = 0; i < v->meta.layout[2]; ++i)
            mesh_num_clear(v->context, table + i);
}

static MeshApiStatus import_histogram(MeshContext *ctx, const char *format, const void *data,
                                      size_t bytes, MeshValue **out)
{
    if (strcmp(format, "histogram@1"))
        return MESH_UNSUPPORTED;
    const MeshHistogramInput *x = data;
    if (!x || bytes != sizeof *x || !x->d || !x->count || !x->values)
        return MESH_INVALID;
    size_t payload = sym_mul(x->count, sizeof(MeshNum));
    if (payload == SIZE_MAX || x->count > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    MeshApiStatus s = check_count(ctx, x);
    if (s != MESH_OK)
        return s;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_HISTOGRAM, payload, 0, 0);
    m.layout[0] = x->n;
    m.layout[1] = x->d;
    m.info.coefficient_bits_upper = 1;
    m.layout[2] = m.info.terms_upper = x->count;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &m, payload, &v);
    if (s != MESH_OK)
        return s;
    MeshNum *table = v->data.native.payload;
    MeshDenominatorBound den = {.lcm = 1};
    size_t bits = 1;
    for (size_t i = 0; i < x->count; ++i) {
        s = mesh_num_import(ctx, Q, x->values + i, table + i);
        if (s != MESH_OK)
            break;
        size_t width = mesh_num_bits(Q, table + i);
        if (width > bits)
            bits = width;
        mesh_num_denominator_add(&den, table + i);
        v->meta.retained_bytes = sym_add(v->meta.retained_bytes, mesh_num_heap_bytes(table + i));
    }
    v->meta.info.coefficient_bits_upper = bits;
    v->meta.factor_table_bits_upper = mesh_num_denominator_log2(den);
    if (s == MESH_OK)
        s = v->meta.retained_bytes == SIZE_MAX ? MESH_BUDGET : mesh_api_check_metadata(ctx, &v->meta);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

/* Move one occurrence from the rightmost nonempty bin j to j-1, moving
 * the remaining suffix to the last bin. The latter move does not affect
 * multiplicity, so the ratio is old h[j] / new h[j-1]. */
static void advance(size_t *h, size_t d, size_t *a, size_t *b)
{
    size_t j = d - 1;
    while (!h[j])
        --j;
    *a = h[j];
    *b = ++h[j - 1];
    h[j] = 0;
    h[d - 1] = *a - 1;
}

static MeshApiStatus reweight(MeshContext *ctx, MeshNum *weight, size_t a, size_t b)
{
    MeshNum x = {0}, y = {0}, ratio = {0}, next = {0};
    MeshApiStatus s = mesh_num_u64(ctx, Q, a, &x);
    if (s == MESH_OK)
        s = mesh_num_u64(ctx, Q, b, &y);
    if (s == MESH_OK)
        s = mesh_num_div(ctx, Q, &x, &y, &ratio);
    if (s == MESH_OK)
        s = mesh_num_mul(ctx, Q, weight, &ratio, &next);
    mesh_num_clear(ctx, &x);
    mesh_num_clear(ctx, &y);
    mesh_num_clear(ctx, &ratio);
    mesh_num_clear(ctx, weight);
    *weight = next;
    return s;
}

static MeshApiStatus weighted_sum(MeshContext *ctx, const MeshNum *table, size_t count,
                                  size_t *h, size_t d, MeshValue **out)
{
    MeshNum total = {0}, weight = {0};
    MeshApiStatus s = mesh_num_u64(ctx, Q, 1, &weight);
    for (size_t i = 0; s == MESH_OK && i < count; ++i) {
        if (i) {
            size_t a, b;
            advance(h, d, &a, &b);
            s = reweight(ctx, &weight, a, b);
        }
        MeshNum term = {0}, next = {0};
        if (s == MESH_OK)
            s = mesh_num_mul(ctx, Q, table + i, &weight, &term);
        if (s == MESH_OK)
            s = mesh_num_add(ctx, Q, &total, &term, &next);
        mesh_num_clear(ctx, &term);
        mesh_num_clear(ctx, &total);
        total = next;
    }
    if (s == MESH_OK)
        s = mesh_native_number(ctx, Q, &total, out);
    mesh_num_clear(ctx, &weight);
    mesh_num_clear(ctx, &total);
    return s;
}

#define HIST_ROUTE(name, kind) \
    {"S61", "S61.histogram." name ".v1", "histogram." name, 1, {MESH_KIND_HISTOGRAM}, \
     kind, MESH_PRECISION_EXACT, &mesh_histogram_module, false}

static const MeshBuiltinRoute routes[] = {
    HIST_ROUTE("sum", MESH_KIND_NUM_Q), HIST_ROUTE("min", MESH_KIND_NUM_Q),
    HIST_ROUTE("max", MESH_KIND_NUM_Q), HIST_ROUTE("argmin", MESH_KIND_U64_VECTOR),
    HIST_ROUTE("argmax", MESH_KIND_U64_VECTOR)
};

static MeshApiStatus probe(const MeshBuiltinRoute *r, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    const MeshMetadata *m = inputs[0];
    size_t n = m->layout[0], d = m->layout[1], count = m->layout[2];
    bool word = r->output == MESH_KIND_U64_VECTOR;
    size_t bits = m->info.coefficient_bits_upper, bytes = 0, scans = 0;
    if (r == routes && count > 1) {
        /* Partial multiplicities sum to at most d^n. Lift each coefficient
         * to a common denominator, including when signs cancel. */
        bits = sym_add(bits, sym_add(m->factor_table_bits_upper, sym_mul(n, mesh_api_ceil_log2(d))));
    }
    if ((word || r == routes) && count > 1) {
        bytes = sym_mul(d, sizeof(size_t));
        scans = sym_mul(count, sym_mul(8, d));
    }
    if (word) {
        size_t length = sym_mul(n, sizeof(uint64_t));
        *out = mesh_api_metadata(MESH_KIND_U64_VECTOR, length, 0, 0);
        out->layout[0] = n;
        bytes = sym_add(bytes, length);
    } else {
        *out = mesh_native_scalar_metadata(Q, bits);
    }
    return sym_bound(bits, sym_add(2, sym_mul(count, r == routes ? 6 : 1)), scans,
                     sym_add(bytes, out->retained_bytes), bound);
}

static MeshApiStatus evaluate(MeshContext *ctx, const MeshBuiltinRoute *r,
                              const MeshValue *v, MeshValue **out)
{
    const MeshNum *table = v->data.native.payload;
    size_t n = v->meta.layout[0], d = v->meta.layout[1], count = v->meta.layout[2];
    bool word = r->output == MESH_KIND_U64_VECTOR;
    size_t best = 0;
    if (r != routes) {
        bool maximum = r == routes + 2 || r == routes + 4;
        for (size_t i = 1; i < count; ++i) {
            int cmp;
            MeshApiStatus s = mesh_num_compare(ctx, Q, table + i, table + best, &cmp);
            if (s != MESH_OK)
                return s;
            if (maximum ? cmp > 0 : cmp < 0)
                best = i;
        }
        if (!word)
            return mesh_native_number(ctx, Q, table + best, out);
    } else if (count == 1) {
        return mesh_native_number(ctx, Q, table, out);
    }
    if (word && !n)
        return mesh_native_u64_vector(ctx, NULL, 0, out);
    size_t bytes = count > 1 ? d * sizeof(size_t) : 0;
    void *storage = NULL;
    MeshApiStatus s = bytes ? mesh_api_alloc(ctx, bytes, &storage) : MESH_OK;
    if (s != MESH_OK)
        return s;
    size_t singleton = n;
    size_t *h = bytes ? storage : &singleton;
    if (bytes) {
        memset(h, 0, bytes);
        h[d - 1] = n;
    }
    if (!word) {
        s = weighted_sum(ctx, table, count, h, d, out);
    } else {
        for (size_t i = 0; i < best; ++i) {
            size_t a, b;
            advance(h, d, &a, &b);
        }
        void *buffer = NULL;
        s = mesh_api_alloc(ctx, n * sizeof(uint64_t), &buffer);
        if (s == MESH_OK) {
            uint64_t *symbols = buffer;
            size_t pos = 0;
            for (size_t j = 0; j < d; ++j)
                for (size_t k = 0; k < h[j]; ++k)
                    symbols[pos++] = j;
            s = mesh_native_u64_vector(ctx, symbols, n, out);
            mesh_api_free(ctx, buffer, n * sizeof(uint64_t));
        }
    }
    mesh_api_free(ctx, storage, bytes);
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    MeshMetadata meta;
    MeshApiBound bound;
    const MeshMetadata *input = &inputs[0]->meta;
    MeshApiStatus s = probe(r, &input, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    s = evaluate(ctx, r, inputs[0], out);
    mesh_api_end_kernel(ctx);
    return s;
}

const MeshNativeModule mesh_histogram_module = {
    .routes = routes, .route_count = sizeof routes / sizeof *routes, .import = import_histogram,
    .probe = probe, .run = run, .destroy = destroy
};
