/* S71. Row-scaled, pivoted Bareiss elimination. The strict lower triangle
 * stores the multipliers in elimination order, including across later swaps. */
#include "specialists/linear/bareiss.h"

static void exchange(MeshNum *x, MeshNum *y)
{
    MeshNum tmp = *x;
    *x = *y;
    *y = tmp;
}

static MeshApiStatus replace(MeshContext *ctx, MeshNum *x, MeshNum *next, MeshApiStatus s, bool integer)
{
    if (s == MESH_OK && integer && next->denominator.sign)
        s = MESH_GUARANTEE;
    if (s == MESH_OK)
        exchange(x, next);
    mesh_num_clear(ctx, next);
    return s;
}

static MeshApiStatus scale_by(MeshContext *ctx, MeshNum *x, const MeshNum *factor)
{
    MeshNum next = {0};
    MeshApiStatus s = mesh_num_mul(ctx, MESH_DOMAIN_Q, x, factor, &next);
    return replace(ctx, x, &next, s, true);
}

static MeshApiStatus quotient(MeshContext *ctx, MeshNum *x, const MeshNum *d, bool integer)
{
    if (!d->numerator.sign)
        return MESH_GUARANTEE;
    MeshNum next = {0};
    MeshApiStatus s = mesh_num_div(ctx, MESH_DOMAIN_Q, x, d, &next);
    return replace(ctx, x, &next, s, integer);
}

static MeshApiStatus clear_denominators(MeshContext *ctx, MeshNum *x, size_t n, MeshNum *scale)
{
    MeshApiStatus s = mesh_num_i64(ctx, MESH_DOMAIN_Q, 1, scale);
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        if (x[i].denominator.sign) {
            const MeshNum d = {.numerator = x[i].denominator};
            s = scale_by(ctx, scale, &d);
        }
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        s = scale_by(ctx, x + i, scale);
    return s;
}

/* Sylvester's determinant identity gives (pivot*x - lower*y)/previous.
 * A nonintegral quotient invalidates the promised minor invariant. */
static MeshApiStatus eliminate(MeshContext *ctx, MeshNum *x, const MeshNum *pivot,
                               const MeshNum *lower, const MeshNum *y, const MeshNum *previous)
{
    MeshNum product = {0}, next = {0};
    MeshApiStatus s = pivot ? scale_by(ctx, x, pivot) : MESH_OK;
    if (s == MESH_OK)
        s = mesh_num_mul(ctx, MESH_DOMAIN_Z, lower, y, &product);
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, MESH_DOMAIN_Z, x, &product, &next);
    mesh_num_clear(ctx, &product);
    s = replace(ctx, x, &next, s, true);
    return s == MESH_OK && previous ? quotient(ctx, x, previous, true) : s;
}

MeshApiStatus mesh_bareiss_factor(MeshContext *ctx, size_t n, MeshNum *a, MeshNum *scales,
                                  size_t *pivots, MeshNum *det)
{
    MeshNum divisor = {0};
    MeshApiStatus s = mesh_num_i64(ctx, MESH_DOMAIN_Q, 1, &divisor);
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        s = clear_denominators(ctx, a + i * n, n, scales + i);
        if (s == MESH_OK)
            s = scale_by(ctx, &divisor, scales + i);
    }
    for (size_t k = 0; s == MESH_OK && k < n; ++k) {
        size_t p = k;
        while (p < n && !a[p * n + k].numerator.sign)
            ++p;
        if (p == n) {
            mesh_num_clear(ctx, &divisor);
            return MESH_OK;
        }
        pivots[k] = p;
        if (p != k) {
            for (size_t j = k; j < n; ++j)
                exchange(a + p * n + j, a + k * n + j);
            divisor.numerator.sign *= -1;
        }
        for (size_t i = k + 1; s == MESH_OK && i < n; ++i)
            for (size_t j = k + 1; s == MESH_OK && j < n; ++j)
                s = eliminate(ctx, a + i * n + j, a + k * n + k, a + i * n + k, a + k * n + j,
                              k ? a + (k - 1) * (n + 1) : NULL);
    }
    if (s == MESH_OK)
        s = mesh_num_div(ctx, MESH_DOMAIN_Q, a + n * n - 1, &divisor, det);
    mesh_num_clear(ctx, &divisor);
    return s;
}

MeshApiStatus mesh_bareiss_solve(MeshContext *ctx, size_t n, const MeshNum *a,
                                 const MeshNum *scales, const size_t *pivots, MeshNum *rhs)
{
    MeshNum divisor = {0};
    const MeshNum *last = a + n * n - 1;
    MeshApiStatus s = clear_denominators(ctx, rhs, n, &divisor);
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        s = scale_by(ctx, rhs + i, scales + i);
    for (size_t k = 0; s == MESH_OK && k < n; ++k) {
        exchange(rhs + k, rhs + pivots[k]);
        for (size_t i = k + 1; s == MESH_OK && i < n; ++i)
            s = eliminate(ctx, rhs + i, a + k * n + k, a + i * n + k, rhs + k,
                          k ? a + (k - 1) * (n + 1) : NULL);
    }
    /* Recover integer Cramer numerators first, then undo the common
     * determinant and RHS scale in one rational division per coordinate. */
    for (size_t i = n; s == MESH_OK && i-- > 0;) {
        s = scale_by(ctx, rhs + i, last);
        for (size_t j = i + 1; s == MESH_OK && j < n; ++j)
            s = eliminate(ctx, rhs + i, NULL, a + i * n + j, rhs + j, NULL);
        if (s == MESH_OK)
            s = quotient(ctx, rhs + i, a + i * n + i, true);
    }
    if (s == MESH_OK)
        s = scale_by(ctx, &divisor, last);
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        s = quotient(ctx, rhs + i, &divisor, false);
    mesh_num_clear(ctx, &divisor);
    return s;
}

/* The cleared entries and row scales each need <= nB bits (B for Z).
 * Bound every minor by n! times its largest product, including the
 * replaced column where each RHS entry also carries its row scale.
 * A back-substitution partial sum contains at most n such products. */
bool mesh_bareiss_bounds(size_t n, size_t matrix_bits, bool matrix_integral, size_t rhs_bits,
                          bool rhs_integral, size_t *factor_bits, size_t *result_bits, size_t *kernel_bits)
{
    size_t row, rhs, lg = mesh_api_ceil_log2(n);
    return n && mesh_api_mul_size(matrix_integral ? 1 : n, matrix_bits ? matrix_bits : 1, &row) &&
           mesh_api_add_size(row, lg, &row) && mesh_api_mul_size(n, row, factor_bits) &&
           mesh_api_mul_size(rhs_integral ? 1 : n, rhs_bits, &rhs) &&
           mesh_api_add_size(*factor_bits, rhs, result_bits) &&
           mesh_api_add_size(*factor_bits, *result_bits, kernel_bits) &&
           mesh_api_add_size(*kernel_bits, lg + 1, kernel_bits);
}

MeshExactView mesh_exact_view(const MeshValue *value)
{
    const size_t *layout = value->meta.layout;
    size_t n = layout[EXACT_N], m = layout[EXACT_PACKED];
    MeshNum *p = value->data.native.payload, *a = p + 2 + n;
    size_t *pivots = (void *)(p + layout[EXACT_CELLS]);
    MeshExactView view = {p, p + 1, p + 2, a, NULL, NULL, NULL, pivots, pivots + n};
    if (value->meta.kind == MESH_KIND_BLOCKS) {
        view.blocks = a + m;
        view.u = view.blocks + m;
        view.v = view.u + n * n;
    }
    return view;
}

MeshApiStatus mesh_exact_new(MeshContext *ctx, size_t n, size_t packed, size_t offsets, MeshValue **out)
{
    size_t cells, bytes, indices, square;
    if (!mesh_api_add_size(n, 2, &cells) || !mesh_api_add_size(cells, packed, &cells) ||
        (offsets && (!mesh_api_mul_size(n, n, &square) || !mesh_api_add_size(cells, packed, &cells) ||
                     !mesh_api_add_size(cells, square, &cells) || !mesh_api_add_size(cells, square, &cells))) ||
        !mesh_api_mul_size(cells, sizeof(MeshNum), &bytes) || !mesh_api_add_size(n, offsets, &indices) ||
        !mesh_api_mul_size(indices, sizeof(size_t), &indices) || !mesh_api_add_size(bytes, indices, &bytes))
        return MESH_BUDGET;
    MeshMetadata meta = mesh_api_metadata(offsets ? MESH_KIND_BLOCKS : MESH_KIND_BAREISS, bytes, 0, 0);
    meta.info.terms_upper = cells;
    meta.layout[EXACT_N] = n;
    meta.layout[EXACT_PACKED] = packed;
    meta.layout[EXACT_CELLS] = cells;
    meta.info.domain = MESH_DOMAIN_Q;
    meta.info.coefficient_bits_upper = 0;
    meta.info.guarantee = MESH_PRECISION_EXACT;
    return mesh_native_new(ctx, &meta, bytes, out);
}

void mesh_bareiss_destroy(MeshValue *value)
{
    MeshNum *p = value->data.native.payload;
    for (size_t i = 0; p && i < value->meta.layout[EXACT_CELLS]; ++i)
        mesh_num_clear(value->context, p + i);
}

MeshApiStatus mesh_exact_publish(MeshValue *value, MeshApiStatus s, MeshValue **out)
{
    MeshMetadata *meta = &value->meta;
    MeshNum *p = value->data.native.payload;
    for (size_t i = 0; s == MESH_OK && i < meta->layout[EXACT_CELLS]; ++i) {
        size_t bits = mesh_num_bits(MESH_DOMAIN_Q, p + i);
        if (bits > meta->info.coefficient_bits_upper)
            meta->info.coefficient_bits_upper = bits;
        if (!mesh_api_add_size(meta->retained_bytes, mesh_num_heap_bytes(p + i), &meta->retained_bytes))
            s = MESH_BUDGET;
    }
    if (s == MESH_OK)
        s = mesh_api_check_metadata(value->context, meta);
    if (s == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return s;
}

MeshApiStatus mesh_exact_prepare(MeshValue *value, size_t start, size_t width, size_t pos)
{
    MeshExactView view = mesh_exact_view(value);
    MeshContext *ctx = value->context;
    MeshNum *a = view.factors + pos, det = {0};
    size_t bits = 0, minor, result, kernel;
    bool integral = true;
    for (size_t i = 0; i < width * width; ++i) {
        size_t b = mesh_num_bits(MESH_DOMAIN_Q, a + i);
        if (b > bits)
            bits = b;
        integral &= !a[i].denominator.sign;
    }
    size_t *total = &value->meta.layout[EXACT_MINOR];
    if (!mesh_bareiss_bounds(width, bits, integral, 0, true, &minor, &result, &kernel) ||
        !mesh_api_add_size(*total, minor, total))
        return MESH_BUDGET;
    MeshApiStatus s = mesh_bareiss_factor(ctx, width, a, view.scales + start, view.pivots + start, &det);
    if (s == MESH_OK && !start)
        exchange(&det, view.det);
    else if (s == MESH_OK) {
        MeshNum next = {0};
        s = mesh_num_mul(ctx, MESH_DOMAIN_Q, view.det, &det, &next);
        s = replace(ctx, view.det, &next, s, false);
    }
    mesh_num_clear(ctx, &det);
    return s;
}

MeshApiStatus mesh_bareiss_import(MeshContext *ctx, const char *id, const void *raw, size_t size,
                                  MeshValue **out)
{
    if (strcmp(id, "linear.bareiss@1"))
        return MESH_UNSUPPORTED;
    if (!raw || size != sizeof(MeshBareissInput))
        return MESH_INVALID;
    const MeshBareissInput *p = raw;
    size_t n = p->dimension, square;
    if (!mesh_api_mul_size(n, n, &square))
        return MESH_BUDGET;
    if (!n || !p->a || square != p->matrix_count)
        return MESH_INVALID;
    MeshValue *v;
    MeshApiStatus s = mesh_exact_new(ctx, n, square, 0, &v);
    if (s != MESH_OK)
        return s;
    MeshNum *a = mesh_exact_view(v).factors;
    for (size_t i = 0; s == MESH_OK && i < square; ++i)
        s = mesh_num_import(ctx, MESH_DOMAIN_Q, p->a + i, a + i);
    if (s == MESH_OK)
        s = mesh_exact_prepare(v, 0, n, 0);
    return mesh_exact_publish(v, s, out);
}

/* Each transformed input uses one common denominator. The product of
 * the block determinants clears every block solution simultaneously.
 * The kernel also clears the transformed RHS separately for each block. */
MeshApiStatus mesh_bareiss_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                 const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    size_t n = in[0]->layout[EXACT_N], minor = in[0]->layout[EXACT_MINOR];
    size_t bits = in[0]->info.coefficient_bits_upper, steps = 2, temp = 12, work, scratch, heap, bytes;
    if (route->input_count == 1) {
        *out = mesh_native_scalar_metadata(MESH_DOMAIN_Q, bits);
    } else {
        if (in[1]->info.domain != MESH_DOMAIN_Q || in[1]->layout[MESH_VECTOR_LENGTH] != n)
            return MESH_INVALID;
        bool blocks = in[0]->kind == MESH_KIND_BLOCKS;
        size_t rhs, result, square, transforms = in[0]->factor_table_bits_upper;
        if (!mesh_api_mul_size(n, in[1]->info.coefficient_bits_upper, &rhs) ||
            !mesh_api_add_size(rhs, transforms, &rhs) || !mesh_api_add_size(rhs, minor, &result) ||
            !mesh_api_add_size(result, mesh_api_ceil_log2(n), &result) ||
            !mesh_api_mul_size(blocks ? n : 1, rhs, &rhs) ||
            !mesh_api_add_size(rhs, result, &bits) || !mesh_api_add_size(bits, minor, &bits) ||
            !mesh_api_add_size(bits, 1, &bits) ||
            !mesh_api_mul_size(n, n, &square) || !mesh_api_add_size(square, n, &square) ||
            !mesh_api_mul_size(square, blocks ? 14 : 8, &steps) ||
            !mesh_api_add_size(temp, n, &temp) || !mesh_api_add_size(temp, n, &temp))
            return MESH_BUDGET;
        MeshApiStatus s = mesh_vector_metadata(MESH_DOMAIN_Q, n, result, out);
        if (s != MESH_OK)
            return s;
    }
    if (!out->info.bounds_known || !mesh_num_bound(MESH_DOMAIN_Q, bits, &work, &scratch) ||
        !mesh_api_mul_size(steps, work, &bound->work) ||
        !mesh_num_heap_bound(MESH_DOMAIN_Q, bits, temp, &heap) ||
        !mesh_api_mul_size(temp, sizeof(MeshNum), &bytes) || !mesh_api_add_size(bytes, heap, &bytes) ||
        !mesh_api_add_size(bytes, scratch, &bytes) ||
        !mesh_api_add_size(bytes, out->retained_bytes, &bound->live_bytes))
        return MESH_BUDGET;
    return MESH_OK;
}

MeshApiStatus mesh_bareiss_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                               const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *inputs[] = {&in[0]->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_bareiss_probe(route, inputs, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    MeshExactView view = mesh_exact_view(in[0]);
    if (route->input_count == 1) {
        const MeshNum *x = !strcmp(route->operation_id, "linear.determinant") ? view.det : view.trace;
        s = mesh_native_number(ctx, MESH_DOMAIN_Q, x, out);
    } else {
        bool solve = !strcmp(route->operation_id, "linear.solve");
        size_t n;
        const uint64_t *ids;
        const MeshNum *rhs;
        s = mesh_vector_view(in[1], &n, &ids, &rhs);
        for (size_t i = 0; s == MESH_OK && i < n; ++i)
            if (ids[i] != i)
                s = MESH_INVALID;
        if (s == MESH_OK && solve && !view.det->numerator.sign)
            s = MESH_GUARANTEE;
        MeshValue *v = NULL;
        uint64_t *labels = NULL;
        MeshNum *x = NULL;
        if (s == MESH_OK)
            s = mesh_vector_new(ctx, &meta, &v, &labels, &x);
        if (s == MESH_OK) {
            memcpy(labels, ids, n * sizeof *ids);
            if (in[0]->meta.kind == MESH_KIND_BLOCKS)
                s = mesh_blocks_vector(ctx, in[0], solve, rhs, x);
            else {
                for (size_t i = 0; s == MESH_OK && i < n; ++i)
                    s = mesh_num_copy(ctx, rhs + i, x + i);
                if (s == MESH_OK)
                    s = mesh_bareiss_solve(ctx, n, view.factors, view.scales, view.pivots, x);
            }
        }
        if (v) {
            v->meta.retained_bytes = sizeof *v + v->data.native.bytes;
            v->meta.info.coefficient_bits_upper = 0;
            for (size_t i = 0; s == MESH_OK && i < n; ++i) {
                size_t b = mesh_num_bits(MESH_DOMAIN_Q, x + i);
                if (b > v->meta.info.coefficient_bits_upper)
                    v->meta.info.coefficient_bits_upper = b;
                if (!mesh_api_add_size(v->meta.retained_bytes, mesh_num_heap_bytes(x + i),
                                       &v->meta.retained_bytes))
                    s = MESH_BUDGET;
            }
            if (s == MESH_OK)
                *out = v;
            else
                mesh_value_release(v);
        }
    }
    mesh_api_end_kernel(ctx);
    return s;
}
