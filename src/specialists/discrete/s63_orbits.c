/* S63. Explicit permutation groups acting on points or on colorings. */
#include "specialists/discrete/symmetry.h"
#include "specialists/discrete/discrete_module.h"

#define NAT MESH_DOMAIN_NAT

static int compare_rows(const size_t *a, const size_t *b, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return 0;
}

static size_t lower_bound(const size_t *rows, size_t n, size_t count, const size_t *key)
{
    size_t lo = 0;
    while (lo < count) {
        size_t mid = lo + (count - lo) / 2;
        if (compare_rows(rows + mid * n, key, n) < 0)
            lo = mid + 1;
        else
            count = mid;
    }
    return lo;
}

/* A nonempty finite subset of permutations closed under composition
 * contains each inverse and the identity by taking positive powers.
 * Associativity and the action law follow from function composition. */
static MeshApiStatus validate(const MeshActionInput *x, size_t *rows, size_t *temp)
{
    const size_t n = x->degree, g = x->order;
    for (size_t i = 0; i < g; ++i) {
        const size_t *row = x->permutations + i * n;
        memset(temp, 0, n * sizeof *temp);
        for (size_t j = 0; j < n; ++j) {
            if (row[j] >= n || temp[row[j]])
                return MESH_INVALID;
            temp[row[j]] = 1;
        }
        size_t pos = lower_bound(rows, n, i, row);
        if (pos < i && !compare_rows(rows + pos * n, row, n))
            return MESH_INVALID;
        memmove(rows + (pos + 1) * n, rows + pos * n, (i - pos) * n * sizeof *rows);
        memcpy(rows + pos * n, row, n * sizeof *rows);
    }
    for (size_t i = 0; i < g; ++i)
        for (size_t j = 0; j < g; ++j) {
            for (size_t k = 0; k < n; ++k)
                temp[k] = rows[i * n + rows[j * n + k]];
            size_t pos = lower_bound(rows, n, g, temp);
            if (pos == g || compare_rows(rows + pos * n, temp, n))
                return MESH_INVALID;
        }
    return MESH_OK;
}

static MeshApiStatus import_action(MeshContext *ctx, const char *format, const void *data,
                                   size_t bytes, MeshValue **out)
{
    if (strcmp(format, "group.action@1"))
        return MESH_UNSUPPORTED;
    const MeshActionInput *x = data;
    if (!x || bytes != sizeof *x || !x->order || (x->degree && !x->permutations) ||
        (!x->degree && x->order != 1))
        return MESH_INVALID;
    if (x->kind != MESH_ACTION_POINTS && x->kind != MESH_ACTION_COLORINGS)
        return MESH_UNSUPPORTED;
    if ((x->kind == MESH_ACTION_COLORINGS) != (x->colors != 0))
        return MESH_INVALID;
    size_t n = x->degree, g = x->order, cells = sym_mul(g, n);
    size_t payload = sym_mul(cells, sizeof(size_t));
    size_t work = sym_mul(sym_mul(cells, g), 48 + 8 * mesh_api_ceil_log2(g));
    if (payload == SIZE_MAX || work == SIZE_MAX || cells > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_ACTION, payload, 0, 0);
    m.info.coefficient_bits_upper = n > 1 ? mesh_api_ceil_log2(n) : 1;
    m.info.terms_upper = cells ? cells : 1;
    m.layout[0] = n;
    m.layout[1] = g;
    m.layout[2] = x->colors;
    MeshApiStatus s = mesh_api_charge(ctx, work);
    MeshValue *v = NULL;
    if (s == MESH_OK)
        s = mesh_native_new(ctx, &m, payload, &v);
    if (s != MESH_OK)
        return s;
    if (n) {
        void *temp = NULL;
        s = mesh_api_alloc(ctx, n * sizeof(size_t), &temp);
        if (s == MESH_OK) {
            s = validate(x, v->data.native.payload, temp);
            mesh_api_free(ctx, temp, n * sizeof(size_t));
        }
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

static const MeshBuiltinRoute routes[] = {
    {"S63", "S63.group.orbits.v1", "group.orbits", 1, {MESH_KIND_ACTION},
     MESH_KIND_NUM_NAT, MESH_PRECISION_EXACT, &mesh_orbits_module, false}
};

static MeshApiStatus probe(const MeshBuiltinRoute *r, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)r;
    if (req->attr_count)
        return MESH_INVALID;
    const size_t *shape = inputs[0]->layout;
    size_t n = shape[0], g = shape[1], colors = shape[2];
    size_t log_domain = colors ? sym_mul(n, mesh_api_ceil_log2(colors)) : mesh_api_ceil_log2(n);
    size_t bits = sym_add(log_domain, 1 + mesh_api_ceil_log2(g));
    *out = mesh_native_scalar_metadata(NAT, bits);
    size_t ops = sym_add(4, sym_mul(g, sym_add(4, colors ? sym_mul(2, n) : 2)));
    return sym_bound(bits, ops, sym_mul(12, sym_mul(g, n)),
                     sym_add(out->retained_bytes, colors ? n : 0), bound);
}

/* A fixed coloring has one independent color choice per cycle. A point
 * is fixed exactly when its cycle has length one. */
static MeshApiStatus fixed(MeshContext *ctx, const size_t *p, size_t n, size_t colors,
                           unsigned char *seen, MeshNum *out)
{
    size_t count = 0;
    if (!colors) {
        for (size_t j = 0; j < n; ++j)
            count += p[j] == j;
        return mesh_discrete_product_count(ctx, 1, NULL, count, out);
    }
    if (n)
        memset(seen, 0, n);
    for (size_t j = 0; j < n; ++j) {
        if (seen[j])
            continue;
        ++count;
        for (size_t k = j; !seen[k]; k = p[k])
            seen[k] = 1;
    }
    return mesh_discrete_product_count(ctx, count, NULL, colors, out);
}

/* Burnside's lemma counts orbits by averaging the fixed counts over the
 * validated group. The sum is divisible by the group order. */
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
    size_t n = input->layout[0], g = input->layout[1], colors = input->layout[2];
    const size_t *rows = inputs[0]->data.native.payload;
    void *seen = NULL;
    if (colors && n)
        s = mesh_api_alloc(ctx, n, &seen);
    MeshNum total = {0}, divisor = {0}, average = {0};
    for (size_t i = 0; s == MESH_OK && i < g; ++i) {
        MeshNum term = {0}, next = {0};
        s = fixed(ctx, rows + i * n, n, colors, seen, &term);
        if (s == MESH_OK)
            s = mesh_num_add(ctx, NAT, &total, &term, &next);
        mesh_num_clear(ctx, &term);
        mesh_num_clear(ctx, &total);
        total = next;
    }
    mesh_api_free(ctx, seen, n);
    if (s == MESH_OK)
        s = mesh_num_u64(ctx, NAT, g, &divisor);
    if (s == MESH_OK)
        s = mesh_num_div(ctx, MESH_DOMAIN_Q, &total, &divisor, &average);
    if (s == MESH_OK && average.denominator.sign)
        s = MESH_INVALID;
    if (s == MESH_OK)
        s = mesh_native_number(ctx, NAT, &average, out);
    mesh_num_clear(ctx, &average);
    mesh_num_clear(ctx, &divisor);
    mesh_num_clear(ctx, &total);
    mesh_api_end_kernel(ctx);
    return s;
}

const MeshNativeModule mesh_orbits_module = {
    .routes = routes, .route_count = 1, .import = import_action, .probe = probe, .run = run
};
