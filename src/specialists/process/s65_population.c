/* S65. Selected factorial moments require no basis allocation.
 * Ordinary moments collect terms by total falling-factorial degree. */
#include "specialists/process/moments.h"
#include <string.h>

#define Q MESH_DOMAIN_Q

static MeshApiStatus import_population(MeshContext *ctx, const char *format, const void *data,
                                       size_t bytes, MeshValue **out)
{
    if (strcmp(format, "population@1"))
        return MESH_UNSUPPORTED;
    const MeshPopulationInput *p = data;
    if (!p || bytes != sizeof *p || !p->dimensions || !p->sizes)
        return MESH_INVALID;
    size_t d = p->dimensions, storage = moment_mul(d, sizeof(uint64_t));
    if (storage == SIZE_MAX || d > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_charge(ctx, storage);
    if (s != MESH_OK)
        return s;
    size_t total = 0;
    for (size_t i = 0; i < d; ++i) {
        if (p->sizes[i] > SIZE_MAX - total)
            return MESH_RANGE;
        total += p->sizes[i];
    }
    if (p->sample > total)
        return MESH_INVALID;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_POPULATION, storage, 0, 0);
    m.layout[0] = d;
    m.layout[1] = total;
    m.layout[2] = p->sample;
    m.info.domain = MESH_DOMAIN_NAT;
    m.info.terms_upper = d;
    m.info.coefficient_bits_upper = 1 + mesh_api_ceil_log2(total / 2 + 1);
    s = mesh_native_new(ctx, &m, storage, out);
    if (s == MESH_OK)
        memcpy((*out)->data.native.payload, p->sizes, storage);
    return s;
}

static MeshApiStatus scale(MeshContext *ctx, MeshNum *value, size_t factor, bool divide)
{
    MeshNum f = {0}, result = {0};
    MeshApiStatus s = mesh_num_u64(ctx, Q, factor, &f);
    if (s == MESH_OK)
        s = divide ? mesh_num_div(ctx, Q, value, &f, &result)
                   : mesh_num_mul(ctx, Q, value, &f, &result);
    mesh_num_clear(ctx, &f);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, value);
        *value = result;
    }
    return s;
}

static MeshApiStatus factorial(MeshContext *ctx, const MeshValue *v, const uint64_t *orders,
                               size_t r, MeshNum *out)
{
    const uint64_t *sizes = v->data.native.payload;
    const size_t *shape = v->meta.layout;
    if (r > shape[2])
        return MESH_OK;
    for (size_t i = 0; i < shape[0]; ++i)
        if (orders[i] > sizes[i])
            return MESH_OK;
    MeshApiStatus s = mesh_num_u64(ctx, Q, 1, out);
    for (size_t i = 0; i < shape[0] && s == MESH_OK; ++i)
        for (size_t j = 0; j < orders[i] && s == MESH_OK; ++j)
            s = scale(ctx, out, sizes[i] - j, false);
    for (size_t j = 0; j < r && s == MESH_OK; ++j) {
        s = scale(ctx, out, shape[2] - j, false);
        if (s == MESH_OK)
            s = scale(ctx, out, shape[1] - j, true);
    }
    return s;
}

/* c[j] = S(power,j) (size)_j. Multiplication by x uses
 * x (x)_j = (x)_(j+1) + j (x)_j. Descending update preserves c[j-1]. */
static MeshApiStatus stirling(MeshContext *ctx, size_t size, size_t power, MeshNum *c)
{
    MeshApiStatus s = mesh_num_u64(ctx, Q, 1, c);
    for (size_t p = 1; p <= power && s == MESH_OK; ++p) {
        for (size_t j = p < size ? p : size; j && s == MESH_OK; --j) {
            s = scale(ctx, c + j, j, false);
            MeshNum factor = {0};
            if (s == MESH_OK)
                s = mesh_num_u64(ctx, Q, size - j + 1, &factor);
            if (s == MESH_OK)
                s = moment_accumulate(ctx, c + j, c + j - 1, &factor);
            mesh_num_clear(ctx, &factor);
        }
        mesh_num_clear(ctx, c);
    }
    return s;
}

static MeshApiStatus ordinary(MeshContext *ctx, const MeshValue *v, const uint64_t *orders,
                              size_t k, MeshNum *scratch, MeshNum *out)
{
    const size_t *shape = v->meta.layout;
    const uint64_t *sizes = v->data.native.payload;
    MeshNum *a = scratch, *b = a + k + 1, *c = b + k + 1;
    MeshApiStatus s = mesh_num_u64(ctx, Q, 1, a);
    size_t degree = 0;
    for (size_t i = 0; i < shape[0] && s == MESH_OK; ++i) {
        size_t p = orders[i];
        if (!p)
            continue;
        s = stirling(ctx, sizes[i], p, c);
        for (size_t j = 0; j <= degree && s == MESH_OK; ++j)
            for (size_t h = 1; h <= p && s == MESH_OK; ++h)
                s = moment_accumulate(ctx, b + j + h, a + j, c + h);
        moment_clear(ctx, a, degree + 1);
        moment_clear(ctx, c, p + 1);
        MeshNum *tmp = a;
        a = b;
        b = tmp;
        degree += p;
    }
    /* Evaluate sum_j a[j] (s)_j / (N)_j using nested products.
     * Truncating at s removes all impossible draws before division. */
    size_t top = degree < shape[2] ? degree : shape[2];
    for (size_t j = top; j && s == MESH_OK; ) {
        --j;
        s = scale(ctx, a + j + 1, shape[2] - j, false);
        if (s == MESH_OK)
            s = scale(ctx, a + j + 1, shape[1] - j, true);
        if (s == MESH_OK) {
            MeshNum result = {0};
            s = mesh_num_add(ctx, Q, a + j, a + j + 1, &result);
            mesh_num_clear(ctx, a + j);
            a[j] = result;
        }
    }
    if (s == MESH_OK) {
        *out = a[0];
        a[0] = (MeshNum){0};
    }
    moment_clear(ctx, scratch, 3 * (k + 1));
    return s;
}

static const MeshBuiltinRoute routes[] = {
    {"S65", "S65.population.factorial.v1", "population.factorial", 1, {MESH_KIND_POPULATION},
     MESH_KIND_NUM_Q, MESH_PRECISION_EXACT, &mesh_population_module, false},
    {"S65", "S65.population.ordinary.v1", "population.ordinary", 1, {MESH_KIND_POPULATION},
     MESH_KIND_NUM_Q, MESH_PRECISION_EXACT, &mesh_population_module, false},
    {"S65", "S65.population.moments.v1", "population.moments", 1, {MESH_KIND_POPULATION},
     MESH_KIND_MOMENTS, MESH_PRECISION_EXACT, &mesh_population_module, false}
};

static MeshApiStatus probe(const MeshBuiltinRoute *r, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *m = inputs[0];
    size_t d = m->layout[0], total = m->layout[1], k = 0;
    bool vector = r->output == MESH_KIND_MOMENTS;
    if (req->attr_count != 1)
        return MESH_INVALID;
    if (vector) {
        const MeshAttr *a = mesh_native_attr(req, "order", MESH_ATTR_U64);
        if (!a || a->as.u64 > total)
            return MESH_INVALID;
        k = a->as.u64;
    } else {
        const MeshAttr *a = mesh_native_attr(req, "orders", MESH_ATTR_U64_LIST);
        if (!a || a->as.u64_list.length != d || !a->as.u64_list.data)
            return MESH_INVALID;
        for (size_t i = 0; i < d; ++i) {
            if (a->as.u64_list.data[i] > total - k)
                return MESH_INVALID;
            k += a->as.u64_list.data[i];
        }
    }
    /* The basis coefficients sum to product_i N_i^alpha_i <= N^k.
     * All partial sums lift to denominator (N)_k, also <= N^k. */
    size_t width = moment_mul(k, m->info.coefficient_bits_upper);
    size_t bits = moment_add(1, moment_mul(2, width));
    if (bits == SIZE_MAX)
        return MESH_BUDGET;
    if (vector) {
        MeshApiStatus s = moment_metadata(MESH_KIND_MOMENTS, d, k, bits, width, out);
        if (s != MESH_OK)
            return s;
    } else
        *out = mesh_native_scalar_metadata(Q, bits);
    size_t n = vector ? out->layout[2] : 1;
    size_t ops = moment_add(1, moment_mul(6, k)), cells = 4;
    if (r != routes) {
        cells = moment_add(cells, moment_mul(3, k + 1));
        ops = moment_add(ops, moment_mul(10, moment_mul(k, k + 1)));
    }
    MeshApiStatus s = moment_bound(out, moment_mul(n, ops), cells,
                                   vector ? moment_mul(d, sizeof(uint64_t)) : 0, bound);
    if (s != MESH_OK)
        return s;
    bound->work = moment_add(bound->work, moment_mul(16, moment_mul(n, d)));
    return bound->work == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *meta = &inputs[0]->meta;
    MeshMetadata result;
    MeshApiBound bound;
    MeshApiStatus s = probe(r, &meta, req, &result, &bound);
    if (s == MESH_OK)
        s = moment_begin(ctx, &result, &bound);
    if (s != MESH_OK)
        return s;
    bool vector = r->output == MESH_KIND_MOMENTS;
    size_t d = meta->layout[0], k = 0;
    const uint64_t *orders = NULL;
    if (vector)
        k = result.layout[1];
    else {
        orders = req->attrs[0].as.u64_list.data;
        for (size_t i = 0; i < d; ++i)
            k += orders[i];
    }
    MeshValue *v = NULL;
    MeshNum scalar = {0};
    if (r == routes)
        s = factorial(ctx, inputs[0], orders, k, &scalar);
    else {
        size_t cells = 3 * (k + 1);
        size_t bytes = cells * sizeof(MeshNum) + (vector ? d * sizeof(uint64_t) : 0);
        void *buf = NULL;
        s = mesh_api_alloc(ctx, bytes, &buf);
        if (s == MESH_OK) {
            memset(buf, 0, bytes);
            if (vector) {
                uint64_t *alpha = (void *)((MeshNum *)buf + cells);
                s = mesh_native_new(ctx, &result, result.info.stored_bytes, &v);
                for (size_t i = 0; i < result.layout[2] && s == MESH_OK; ++i) {
                    MeshNum *dst = v->data.native.payload;
                    s = ordinary(ctx, inputs[0], alpha, k, buf, dst + i);
                    mesh_multi_index_next(alpha, d);
                }
            } else
                s = ordinary(ctx, inputs[0], orders, k, buf, &scalar);
            mesh_api_free(ctx, buf, bytes);
        }
    }
    if (s == MESH_OK && !vector)
        s = mesh_native_number(ctx, Q, &scalar, &v);
    mesh_num_clear(ctx, &scalar);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}

const MeshNativeModule mesh_population_module = {
    .routes = routes, .route_count = 3, .import = import_population, .probe = probe, .run = run
};
