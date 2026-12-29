/* S88. Verify a rational KKT witness for min x'Hx/2 + c'x, Ax <= b.
 * The model packs H, c, then one [A_i, b_i] row per inequality. The
 * witness packs x then lambda. A PSD H makes the KKT conditions sufficient. */
#include "specialists/linear/dense_q.h"
#include <string.h>

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S88", "S88.quadratic.optimality.v1", "quadratic.optimality", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT, &mesh_quadratic_module, false}
};

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    const MeshAttr *variables = mesh_native_attr(req, "variables", MESH_ATTR_U64);
    if (!variables || req->attr_count != 1 || !variables->as.u64 || variables->as.u64 > SIZE_MAX)
        return MESH_INVALID;
    if (inputs[0]->info.domain != Q || inputs[1]->info.domain != Q)
        return MESH_UNSUPPORTED;
    const size_t n = (size_t)variables->as.u64, length = inputs[0]->layout[MESH_VECTOR_LENGTH];
    const size_t count = inputs[1]->layout[MESH_VECTOR_LENGTH];
    if (count < n || !length || length % count || length / count - 1 != n)
        return MESH_INVALID;

    /* Multiply every minor by the product of H's denominators. Each
     * term uses at most one numerator or denominator per entry. Schur
     * entries and elimination multipliers are ratios of these minors.
     * A multiplier times a Schur entry needs two minor widths. */
    const size_t w = inputs[0]->info.coefficient_bits_upper;
    size_t cells, minor, extra, bits, steps, linear;
    if (!mesh_api_mul_size(n, n, &cells) ||
        !mesh_api_mul_size(cells, w, &minor) ||
        !mesh_api_mul_size(n, mesh_api_ceil_log2(n), &extra) ||
        !mesh_api_add_size(minor, extra, &minor) ||
        !mesh_api_add_size(minor, 1, &minor) ||
        !mesh_api_mul_size(minor, 2, &minor) ||
        /* KKT and twice the objective use at most count products and
         * one constant. Allow another bit for division by two. */
        !mesh_api_add_size(w, inputs[1]->info.coefficient_bits_upper, &bits) ||
        !mesh_api_mul_size(bits, count + 1, &bits) ||
        !mesh_api_add_size(bits, mesh_api_ceil_log2(count + 1) + 2, &bits) ||
        !mesh_api_mul_size(cells, n, &steps) ||
        !mesh_api_mul_size(steps, 3, &steps) ||
        !mesh_api_mul_size(length, 8, &linear) ||
        !mesh_api_add_size(steps, linear, &steps) ||
        !mesh_api_add_size(steps, 16, &steps))
        return MESH_RANGE;
    *out = mesh_native_scalar_metadata(Q, bits);
    return dense_bound(out, minor > bits ? minor : bits, steps, cells, bound);
}

static MeshApiStatus eliminate(MeshContext *ctx, MeshNum *a, size_t n)
{
    for (size_t k = 0; k < n; ++k) {
        const MeshNum *pivot = a + k * n + k;
        if (pivot->numerator.sign < 0)
            return MESH_GUARANTEE;
        /* A zero diagonal in a PSD matrix forces the remaining column
         * to vanish by the 2-by-2 principal minors. Skip exactly then. */
        for (size_t i = k + 1; i < n; ++i) {
            if (mesh_num_is_zero(Q, a + i * n + k))
                continue;
            if (mesh_num_is_zero(Q, pivot))
                return MESH_GUARANTEE;
            MeshNum scale = {0};
            MeshApiStatus s = mesh_num_div(ctx, Q, a + i * n + k, pivot, &scale);
            for (size_t j = k + 1; s == MESH_OK && j <= i; ++j) {
                MeshNum *cell = a + i * n + j, product = {0}, next = {0};
                s = mesh_num_mul(ctx, Q, &scale, a + j * n + k, &product);
                if (s == MESH_OK)
                    s = mesh_num_sub(ctx, Q, cell, &product, &next);
                mesh_num_clear(ctx, &product);
                if (s == MESH_OK) {
                    mesh_num_clear(ctx, cell);
                    *cell = next;
                }
            }
            mesh_num_clear(ctx, &scale);
            if (s != MESH_OK)
                return s;
        }
    }
    return MESH_OK;
}

static MeshApiStatus check_psd(MeshContext *ctx, const MeshNum *h, size_t n)
{
    void *storage = NULL;
    MeshApiStatus s = mesh_api_alloc(ctx, n * n * sizeof(MeshNum), &storage);
    if (s != MESH_OK)
        return s;
    MeshNum *a = storage;
    memset(a, 0, n * n * sizeof *a);
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        for (size_t j = 0; s == MESH_OK && j <= i; ++j) {
            if (i != j)
                s = dense_check(ctx, h + i * n + j, h + j * n + i);
            if (s == MESH_OK)
                s = mesh_num_copy(ctx, h + i * n + j, a + i * n + j);
        }
    if (s == MESH_OK)
        s = eliminate(ctx, a, n);
    dense_clear(ctx, a, n * n);
    mesh_api_free(ctx, a, n * n * sizeof *a);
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
    const size_t n = (size_t)req->attrs[0].as.u64, m = in[1]->layout[MESH_VECTOR_LENGTH] - n;
    const MeshNum *h = NULL, *x = NULL;
    s = mesh_api_charge(ctx, in[0]->layout[MESH_VECTOR_LENGTH] + n + m);
    if (s == MESH_OK)
        s = dense_entries(inputs[0], &h);
    if (s == MESH_OK)
        s = dense_entries(inputs[1], &x);
    if (s == MESH_OK)
        s = check_psd(ctx, h, n);
    if (s != MESH_OK)
        return s;

    const MeshNum *c = h + n * n, *a = c + n, *lambda = x + n;
    for (size_t i = 0; s == MESH_OK && i < m; ++i) {
        const MeshNum *row = a + i * (n + 1);
        MeshNum lhs = {0};
        int cmp = 0;
        s = dense_dot(ctx, n, row, 1, x, 1, &lhs);
        if (s == MESH_OK)
            s = mesh_num_compare(ctx, Q, &lhs, row + n, &cmp);
        if (s == MESH_OK && (cmp > 0 || lambda[i].numerator.sign < 0 ||
                             (cmp < 0 && !mesh_num_is_zero(Q, lambda + i))))
            s = MESH_GUARANTEE;
        mesh_num_clear(ctx, &lhs);
    }
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        MeshNum gradient = {0};
        s = mesh_num_copy(ctx, c + i, &gradient);
        if (s == MESH_OK)
            s = dense_dot(ctx, n, h + i * n, 1, x, 1, &gradient);
        if (s == MESH_OK && m)
            s = dense_dot(ctx, m, a + i, n + 1, lambda, 1, &gradient);
        if (s == MESH_OK && !mesh_num_is_zero(Q, &gradient))
            s = MESH_GUARANTEE;
        mesh_num_clear(ctx, &gradient);
    }
    /* Dot stationarity with x and use complementary slackness:
     * x'Hx + 2c'x = c'x - b'lambda. */
    MeshNum cx = {0}, bl = {0}, diff = {0}, two = {0}, value = {0};
    if (s == MESH_OK)
        s = dense_dot(ctx, n, c, 1, x, 1, &cx);
    if (s == MESH_OK && m)
        s = dense_dot(ctx, m, a + n, n + 1, lambda, 1, &bl);
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, &cx, &bl, &diff);
    if (s == MESH_OK)
        s = mesh_num_i64(ctx, Q, 2, &two);
    if (s == MESH_OK)
        s = mesh_num_div(ctx, Q, &diff, &two, &value);
    if (s == MESH_OK)
        s = mesh_native_number(ctx, Q, &value, out);
    mesh_num_clear(ctx, &cx);
    mesh_num_clear(ctx, &bl);
    mesh_num_clear(ctx, &diff);
    mesh_num_clear(ctx, &two);
    mesh_num_clear(ctx, &value);
    return s;
}

const MeshNativeModule mesh_quadratic_module = {routes, 1, NULL, probe, run, NULL, NULL, NULL, NULL};
