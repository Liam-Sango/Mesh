/* S64. Import certifies VU = I and the entire off-block complement of
 * VAU. Keep U, V and both the original and factored diagonal blocks. */
#include "specialists/linear/bareiss.h"
#include "specialists/linear/matrix_module.h"

static MeshApiStatus dot(MeshContext *ctx, size_t n, const MeshNum *row, const MeshNum *column,
                         size_t stride, MeshNum *sum)
{
    MeshApiStatus s = MESH_OK;
    for (size_t k = 0; s == MESH_OK && k < n; ++k)
        s = mesh_matrix_add_product(ctx, MESH_DOMAIN_Q, sum, row + k, column + k * stride);
    return s;
}

/* Sum widths after lifting to a single positive denominator for this transform. */
static MeshApiStatus transform(MeshValue *value, const MeshNumberInput *src, MeshNum *dst)
{
    size_t n = value->meta.layout[EXACT_N], bits = 0, total = mesh_api_ceil_log2(n);
    for (size_t i = 0; i < n * n; ++i) {
        MeshApiStatus s = mesh_num_import(value->context, MESH_DOMAIN_Q, src + i, dst + i);
        if (s != MESH_OK)
            return s;
        size_t b = mesh_num_bits(MESH_DOMAIN_Q, dst + i);
        if (b > bits)
            bits = b;
        if (dst[i].denominator.sign && !mesh_api_add_size(total, b, &total))
            return MESH_BUDGET;
    }
    size_t *bound = &value->meta.factor_table_bits_upper;
    return mesh_api_add_size(total, bits, &total) && mesh_api_add_size(*bound, total, bound)
               ? MESH_OK : MESH_BUDGET;
}

static MeshApiStatus certify(MeshValue *value, const MeshNum *a, MeshNum *au)
{
    MeshContext *ctx = value->context;
    MeshExactView view = mesh_exact_view(value);
    size_t n = value->meta.layout[EXACT_N];
    MeshNum one = {0}, zero = {0};
    MeshApiStatus s = mesh_num_i64(ctx, MESH_DOMAIN_Q, 1, &one);
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        for (size_t j = 0; s == MESH_OK && j < n; ++j) {
            MeshNum x = {0};
            int cmp = 0;
            s = dot(ctx, n, view.v + i * n, view.u + j, n, &x);
            if (s == MESH_OK)
                s = mesh_num_compare(ctx, MESH_DOMAIN_Q, &x, i == j ? &one : &zero, &cmp);
            if (s == MESH_OK && cmp)
                s = MESH_GUARANTEE;
            mesh_num_clear(ctx, &x);
            if (s == MESH_OK)
                s = dot(ctx, n, a + i * n, view.u + j, n, au + i * n + j);
        }
    mesh_num_clear(ctx, &one);
    size_t pos = 0;
    for (size_t b = 0; s == MESH_OK && view.offsets[b] < n; ++b) {
        size_t lo = view.offsets[b], hi = view.offsets[b + 1], start = pos;
        for (size_t i = lo; s == MESH_OK && i < hi; ++i)
            for (size_t j = 0; s == MESH_OK && j < n; ++j) {
                MeshNum x = {0};
                s = dot(ctx, n, view.v + i * n, au + j, n, &x);
                if (s == MESH_OK && (j < lo || j >= hi)) {
                    if (x.numerator.sign)
                        s = MESH_GUARANTEE;
                } else if (s == MESH_OK) {
                    if (i == j) {
                        MeshNum next = {0};
                        s = mesh_num_add(ctx, MESH_DOMAIN_Q, view.trace, &x, &next);
                        if (s == MESH_OK) {
                            mesh_num_clear(ctx, view.trace);
                            *view.trace = next;
                        }
                    }
                    if (s == MESH_OK)
                        s = mesh_num_copy(ctx, &x, view.factors + pos);
                    view.blocks[pos++] = x;
                    x = (MeshNum){0};
                }
                mesh_num_clear(ctx, &x);
            }
        if (s == MESH_OK)
            s = mesh_exact_prepare(value, lo, hi - lo, start);
    }
    return s;
}

MeshApiStatus mesh_blocks_import(MeshContext *ctx, const char *id, const void *raw, size_t size,
                                 MeshValue **out)
{
    if (strcmp(id, "linear.blocks@1"))
        return MESH_UNSUPPORTED;
    if (!raw || size != sizeof(MeshBlocksInput))
        return MESH_INVALID;
    const MeshBlocksInput *p = raw;
    size_t n = p->dimension, count = p->offset_count, square, bytes;
    if (!mesh_api_mul_size(n, n, &square) || !mesh_api_mul_size(square, 2 * sizeof(MeshNum), &bytes))
        return MESH_BUDGET;
    if (!n || !p->a || !p->u || !p->v || p->matrix_count != square ||
        !p->offsets || count < 2 || count > n + 1)
        return MESH_INVALID;
    MeshApiStatus s = mesh_api_charge(ctx, count);
    if (s != MESH_OK)
        return s;
    if (p->offsets[0] || p->offsets[count - 1] != n)
        return MESH_INVALID;
    size_t packed = 0;
    for (size_t i = 1; i < count; ++i) {
        if (p->offsets[i] <= p->offsets[i - 1] || p->offsets[i] > n)
            return MESH_INVALID;
        size_t width = p->offsets[i] - p->offsets[i - 1];
        packed += width * width; /* disjoint squares within n*n */
    }
    MeshValue *value;
    s = mesh_exact_new(ctx, n, packed, count, &value);
    if (s != MESH_OK)
        return s;
    MeshExactView view = mesh_exact_view(value);
    memcpy(view.offsets, p->offsets, count * sizeof(size_t));
    MeshNum *tmp = NULL;
    s = mesh_api_charge(ctx, bytes);
    if (s == MESH_OK)
        tmp = mesh_api_alloc_storage(ctx, bytes, &s);
    if (s == MESH_OK) {
        memset(tmp, 0, bytes);
        s = transform(value, p->u, view.u);
        if (s == MESH_OK)
            s = transform(value, p->v, view.v);
        for (size_t i = 0; s == MESH_OK && i < square; ++i)
            s = mesh_num_import(ctx, MESH_DOMAIN_Q, p->a + i, tmp + i);
        if (s == MESH_OK)
            s = certify(value, tmp, tmp + square);
        for (size_t i = 0; i < 2 * square; ++i)
            mesh_num_clear(ctx, tmp + i);
        mesh_api_free(ctx, tmp, bytes);
    }
    return mesh_exact_publish(value, s, out);
}

MeshApiStatus mesh_blocks_vector(MeshContext *ctx, const MeshValue *value, bool solve,
                                 const MeshNum *rhs, MeshNum *result)
{
    MeshExactView view = mesh_exact_view(value);
    size_t n = value->meta.layout[EXACT_N], bytes = 2 * n * sizeof(MeshNum);
    MeshNum *tmp;
    MeshApiStatus s;
    tmp = mesh_api_alloc_storage(ctx, bytes, &s);
    if (s != MESH_OK)
        return s;
    memset(tmp, 0, bytes);
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        s = dot(ctx, n, view.v + i * n, rhs, 1, tmp + i);
    size_t pos = 0;
    MeshNum *y = solve ? tmp : tmp + n;
    for (size_t b = 0; s == MESH_OK && view.offsets[b] < n; ++b) {
        size_t lo = view.offsets[b], width = view.offsets[b + 1] - lo;
        if (solve)
            s = mesh_bareiss_solve(ctx, width, view.factors + pos, view.scales + lo,
                                   view.pivots + lo, tmp + lo);
        else
            for (size_t i = 0; s == MESH_OK && i < width; ++i)
                s = dot(ctx, width, view.blocks + pos + i * width, tmp + lo, 1, y + lo + i);
        pos += width * width;
    }
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        s = dot(ctx, n, view.u + i * n, y, 1, result + i);
    for (size_t i = 0; i < 2 * n; ++i)
        mesh_num_clear(ctx, tmp + i);
    mesh_api_free(ctx, tmp, bytes);
    return s;
}

void mesh_blocks_destroy(MeshValue *v)
{
    mesh_bareiss_destroy(v);
}

MeshApiStatus mesh_blocks_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    return mesh_bareiss_probe(route, in, req, out, bound);
}

MeshApiStatus mesh_blocks_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                              const MeshRequest *req, MeshValue **out)
{
    return mesh_bareiss_run(ctx, route, in, req, out);
}
