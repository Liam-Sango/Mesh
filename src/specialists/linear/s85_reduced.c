/* S85. The model owns kappa, V, D = AV - V Ar and Ar, in that order.
 * The CSR inputs are needed only during construction. */
#include "specialists/linear/matrix_module.h"

#define Q MESH_DOMAIN_Q
#define QUERY(NAME, OUT) \
    {"S85", "S85.reduced." #NAME ".v1", "reduced." #NAME, 3, \
     {MESH_KIND_REDUCED, MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, \
     MESH_KIND_##OUT, MESH_PRECISION_EXACT, &mesh_reduced_module, false}

static const MeshBuiltinRoute routes[] = {
    {"S85", "S85.reduced.build.v1", "reduced.build", 3,
     {MESH_KIND_CSR, MESH_KIND_CSR, MESH_KIND_CSR}, MESH_KIND_REDUCED,
     MESH_PRECISION_EXACT, &mesh_reduced_module, false},
    QUERY(state, NUM_VECTOR),
    QUERY(lift, NUM_VECTOR),
    QUERY(error, NUM_Q)
};
#undef QUERY

enum { FULL, REDUCED, DEN_BITS };

static void destroy(MeshValue *v)
{
    MeshNum *cells = v->data.native.payload;
    if (cells)
        for (size_t i = 0; i < v->meta.info.terms_upper; ++i)
            mesh_num_clear(v->context, cells + i);
}

static MeshApiStatus model_meta(const MeshMetadata *const *in, MeshMetadata *out, size_t *visits)
{
    size_t n = in[0]->layout[MESH_MATRIX_ROWS], r = in[1]->layout[MESH_MATRIX_COLUMNS];
    if (!r || r > n || in[0]->layout[MESH_MATRIX_COLUMNS] != n ||
        in[1]->layout[MESH_MATRIX_ROWS] != n || in[2]->layout[MESH_MATRIX_ROWS] != n ||
        in[2]->layout[MESH_MATRIX_COLUMNS] != r)
        return MESH_INVALID;
    size_t count = 1, bytes, heap;
    if (!mesh_matrix_matrix_add_work(n, r, &count) || !mesh_matrix_matrix_add_work(n, r, &count) ||
        !mesh_matrix_matrix_add_work(r, r, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &bytes))
        return MESH_RANGE;
    /* D_A D_V^2 D_W clears every denominator, including partial sums.
     * A defect entry is a sum of at most n + r*n^2 monomials. */
    size_t den = 0, bits = 3 * mesh_api_ceil_log2(n) + 2;
    *visits = count;
    for (size_t j = 0; j < 3; ++j) {
        size_t nnz = in[j]->layout[MESH_CSR_NNZ], width = in[j]->info.coefficient_bits_upper;
        if (!mesh_matrix_matrix_add_work(nnz, r, visits) ||
            (j == 2 && !mesh_matrix_matrix_add_work(nnz, r, visits)) ||
            !mesh_api_mul_size(width, j == 1 ? 2 : 1, &width) ||
            !mesh_matrix_matrix_add_work(nnz, width, &den) || !mesh_api_add_size(bits, width, &bits))
            return MESH_RANGE;
    }
    if (!mesh_api_add_size(bits, den, &bits) || !mesh_num_heap_bound(Q, bits, count, &heap))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_REDUCED, bytes, 0, 0);
    out->layout[FULL] = n;
    out->layout[REDUCED] = r;
    out->layout[DEN_BITS] = den;
    out->info.domain = Q;
    out->info.rank_upper = r;
    out->info.terms_upper = count;
    out->info.coefficient_bits_upper = bits;
    return mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ? MESH_OK : MESH_RANGE;
}

static MeshApiStatus plan(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                          const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound,
                          size_t *traversal)
{
    for (size_t i = 0; i < 3; ++i)
        if (in[i]->info.domain != Q)
            return MESH_UNSUPPORTED;
    size_t visits, temps = 8, buffer = 0;
    if (route->output == MESH_KIND_REDUCED) {
        if (req->attr_count)
            return MESH_INVALID;
        MeshApiStatus s = model_meta(in, out, &visits);
        if (s != MESH_OK)
            return s;
    } else {
        const MeshAttr *attr = mesh_native_attr(req, "steps", MESH_ATTR_U64);
        size_t n = in[0]->layout[FULL], r = in[0]->layout[REDUCED];
        if (!attr || req->attr_count != 1 || in[1]->layout[MESH_VECTOR_LENGTH] != n ||
            in[2]->layout[MESH_VECTOR_LENGTH] != r)
            return MESH_INVALID;
        /* Initial vector denominators times D_model^(t+1) suffice. Magnitudes
         * grow by at most (r+2)*2^model_bits per level, including E and lifts. */
        bool lift = !strcmp(route->operation_id, "reduced.lift");
        size_t levels, bits = 1, growth = mesh_api_ceil_log2(r) + 2, nr, rr;
        if (attr->as.u64 >= SIZE_MAX || !mesh_api_add_size((size_t)attr->as.u64, 1, &levels) ||
            !mesh_api_add_size(growth, in[0]->info.coefficient_bits_upper, &growth) ||
            !mesh_api_add_size(growth, in[0]->layout[DEN_BITS], &growth) ||
            !mesh_matrix_matrix_add_work(levels, growth, &bits) ||
            !mesh_matrix_matrix_add_work(n + 1, in[1]->info.coefficient_bits_upper, &bits) ||
            !mesh_matrix_matrix_add_work(r + 1, in[2]->info.coefficient_bits_upper, &bits) ||
            !mesh_api_mul_size(n, r, &nr) || !mesh_api_mul_size(r, r, &rr) ||
            !mesh_api_add_size(n, r, &visits) ||
            !mesh_matrix_matrix_add_work(levels - 1, rr, &visits) ||
            !mesh_matrix_matrix_add_work(route->output == MESH_KIND_NUM_Q ? levels : lift, nr, &visits) ||
            !mesh_api_mul_size(r, 2 * sizeof(MeshNum), &buffer) ||
            !mesh_matrix_matrix_add_work(r, 2, &temps))
            return MESH_RANGE;
        if (route->output == MESH_KIND_NUM_Q)
            *out = mesh_native_scalar_metadata(Q, bits);
        else {
            MeshApiStatus s = mesh_vector_metadata(Q, lift ? n : r, bits, out);
            if (s != MESH_OK)
                return s;
        }
    }
    size_t width = out->info.coefficient_bits_upper, unit, scratch, heap;
    if (!out->info.bounds_known || !mesh_num_bound(Q, width, &unit, &scratch) ||
        !mesh_api_mul_size(visits, 32, traversal) ||
        !mesh_api_add_size(*traversal, buffer, traversal) ||
        !mesh_api_mul_size(visits, 8, &bound->work) ||
        !mesh_api_mul_size(bound->work, unit, &bound->work) ||
        !mesh_api_add_size(bound->work, *traversal, &bound->work) ||
        !mesh_api_add_size(bound->work, out->info.stored_bytes, &bound->work) ||
        !mesh_num_heap_bound(Q, width, temps, &heap) ||
        !mesh_matrix_matrix_add_work(temps, sizeof(MeshNum), &scratch) ||
        !mesh_api_add_size(heap, scratch, &scratch) ||
        !mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    size_t traversal;
    return plan(route, in, req, out, bound, &traversal);
}

static MeshApiStatus take_max(MeshContext *ctx, MeshNum *best, MeshNum *term)
{
    if (term->numerator.sign < 0)
        term->numerator.sign = 1;
    int cmp;
    MeshApiStatus s = mesh_num_compare(ctx, Q, term, best, &cmp);
    if (s == MESH_OK && cmp > 0) {
        mesh_num_clear(ctx, best);
        *best = *term;
        *term = (MeshNum){0};
    }
    mesh_num_clear(ctx, term);
    return s;
}

/* Multiply a CSR matrix (optionally transposed or negated) by a dense
 * matrix with r columns, adding into the destination. */
static MeshApiStatus accumulate(MeshContext *ctx, const MeshValue *m, const MeshNum *right,
                                size_t r, bool transpose, bool negate, MeshNum *dst)
{
    const size_t *rows = mesh_matrix_rowptr(m), *cols = mesh_matrix_colidx(m);
    for (size_t i = 0; i < m->meta.layout[MESH_MATRIX_ROWS]; ++i)
        for (size_t k = rows[i]; k < rows[i + 1]; ++k) {
            MeshNum a = mesh_matrix_csrvalues(m)[k];
            if (negate)
                a.numerator.sign = -a.numerator.sign;
            size_t row = transpose ? cols[k] : i, column = transpose ? i : cols[k];
            for (size_t j = 0; j < r; ++j) {
                MeshApiStatus s = mesh_matrix_add_product(ctx, Q, dst + row * r + j, &a,
                                                          right + column * r + j);
                if (s != MESH_OK)
                    return s;
            }
        }
    return MESH_OK;
}

static MeshApiStatus build(MeshContext *ctx, const MeshValue *const *in, MeshValue *model)
{
    size_t n = model->meta.layout[FULL], r = model->meta.layout[REDUCED];
    MeshNum *kappa = model->data.native.payload, *v = kappa + 1, *d = v + n * r, *ar = d + n * r;
    const size_t *rows = mesh_matrix_rowptr(in[1]);
    MeshApiStatus s = MESH_OK;
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        for (size_t k = rows[i]; s == MESH_OK && k < rows[i + 1]; ++k)
            s = mesh_num_copy(ctx, mesh_matrix_csrvalues(in[1]) + k,
                              v + i * r + mesh_matrix_colidx(in[1])[k]);
    if (s == MESH_OK)
        s = accumulate(ctx, in[2], v, r, true, false, ar);
    for (size_t i = 0; s == MESH_OK && i < r * r; ++i) {
        int64_t entry;
        if (mesh_num_get_i64(Q, ar + i, &entry) != MESH_OK || entry != (i / r == i % r))
            return MESH_INVALID;
        mesh_num_clear(ctx, ar + i);
    }
    rows = mesh_matrix_rowptr(in[0]);
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        MeshNum sum = {0};
        for (size_t k = rows[i]; s == MESH_OK && k < rows[i + 1]; ++k) {
            MeshNum a = mesh_matrix_csrvalues(in[0])[k], next = {0};
            a.numerator.sign = 1;
            s = mesh_num_add(ctx, Q, &sum, &a, &next);
            mesh_num_clear(ctx, &sum);
            sum = next;
        }
        if (s == MESH_OK)
            s = take_max(ctx, kappa, &sum);
        else
            mesh_num_clear(ctx, &sum);
    }
    if (s == MESH_OK)
        s = accumulate(ctx, in[0], v, r, false, false, d);
    if (s == MESH_OK)
        s = accumulate(ctx, in[2], d, r, true, false, ar);
    if (s == MESH_OK)
        s = accumulate(ctx, in[1], ar, r, false, true, d);
    if (s == MESH_OK) {
        MeshDenominatorBound den = {.lcm = 1};
        size_t bits = 1;
        for (size_t i = 0; i < model->meta.info.terms_upper; ++i) {
            mesh_num_denominator_add(&den, kappa + i);
            size_t b = mesh_num_bits(Q, kappa + i);
            if (b > bits)
                bits = b;
        }
        model->meta.info.coefficient_bits_upper = bits;
        if (mesh_num_denominator_log2(den) < model->meta.layout[DEN_BITS])
            model->meta.layout[DEN_BITS] = mesh_num_denominator_log2(den);
    }
    return s;
}

static MeshApiStatus dot(MeshContext *ctx, const MeshNum *row, const MeshNum *z, size_t r,
                         MeshNum *out)
{
    for (size_t j = 0; j < r; ++j) {
        MeshApiStatus s = mesh_matrix_add_product(ctx, Q, out, row + j, z + j);
        if (s != MESH_OK)
            return s;
    }
    return MESH_OK;
}

/* ||M z - x||_infinity, with a null x denoting the zero vector. */
static MeshApiStatus residual(MeshContext *ctx, size_t n, size_t r, const MeshNum *m,
                              const MeshNum *z, const MeshNum *x, MeshNum *norm)
{
    for (size_t i = 0; i < n; ++i) {
        MeshNum term = {0};
        MeshApiStatus s = x ? mesh_num_neg(ctx, Q, x + i, &term) : MESH_OK;
        if (s == MESH_OK)
            s = dot(ctx, m + i * r, z, r, &term);
        if (s != MESH_OK) {
            mesh_num_clear(ctx, &term);
            return s;
        }
        s = take_max(ctx, norm, &term);
        if (s != MESH_OK)
            return s;
    }
    return MESH_OK;
}

static MeshApiStatus coordinates(const MeshValue *value, const MeshNum **data)
{
    size_t n;
    const uint64_t *labels;
    MeshApiStatus s = mesh_vector_view(value, &n, &labels, data);
    if (s == MESH_OK)
        for (size_t i = 0; i < n; ++i)
            if (labels[i] != i)
                return MESH_INVALID;
    return s;
}

static MeshApiStatus evolve(MeshContext *ctx, const MeshValue *const *in, size_t steps,
                            const MeshMetadata *meta, bool lift, MeshValue **out)
{
    size_t n = in[0]->meta.layout[FULL], r = in[0]->meta.layout[REDUCED];
    const MeshNum *kappa = in[0]->data.native.payload, *v = kappa + 1, *d = v + n * r;
    const MeshNum *ar = d + n * r, *x, *z;
    MeshApiStatus s = coordinates(in[1], &x);
    if (s == MESH_OK)
        s = coordinates(in[2], &z);
    size_t bytes = 2 * r * sizeof(MeshNum);
    MeshNum *buf = NULL, error = {0};
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, bytes, (void **)&buf);
    if (s != MESH_OK)
        return s;
    memset(buf, 0, bytes);
    bool certify = meta->kind == MESH_KIND_NUM_Q;
    if (certify)
        s = residual(ctx, n, r, v, z, x, &error);
    for (size_t t = 0; s == MESH_OK && t < steps; ++t) {
        MeshNum *next = buf + (t % 2) * r;
        if (certify) {
            MeshNum delta = {0};
            s = residual(ctx, n, r, d, z, NULL, &delta);
            if (s == MESH_OK)
                s = mesh_matrix_add_product(ctx, Q, &delta, kappa, &error);
            mesh_num_clear(ctx, &error);
            error = delta;
        }
        for (size_t i = 0; s == MESH_OK && i < r; ++i) {
            mesh_num_clear(ctx, next + i);
            s = dot(ctx, ar + i * r, z, r, next + i);
        }
        z = next;
    }
    if (s == MESH_OK && certify)
        s = mesh_native_number(ctx, Q, &error, out);
    else if (s == MESH_OK) {
        uint64_t *labels;
        MeshNum *entries;
        s = mesh_vector_new(ctx, meta, out, &labels, &entries);
        for (size_t i = 0; s == MESH_OK && i < meta->layout[MESH_VECTOR_LENGTH]; ++i) {
            labels[i] = i;
            s = lift ? dot(ctx, v + i * r, z, r, entries + i)
                     : mesh_num_copy(ctx, z + i, entries + i);
        }
    }
    mesh_num_clear(ctx, &error);
    for (size_t i = 0; i < 2 * r; ++i)
        mesh_num_clear(ctx, buf + i);
    mesh_api_free(ctx, buf, bytes);
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    MeshMetadata meta;
    MeshApiBound bound;
    const MeshMetadata *inputs[] = {&in[0]->meta, &in[1]->meta, &in[2]->meta};
    size_t traversal;
    MeshApiStatus s = plan(route, inputs, req, &meta, &bound, &traversal);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
#ifdef MESH_BENCH_RECOUNT
    if (s == MESH_OK) {
        size_t expected;
        if (meta.kind == MESH_KIND_REDUCED) {
            const size_t r = in[1]->meta.layout[MESH_MATRIX_COLUMNS];
            const size_t stored = meta.info.stored_bytes / sizeof(MeshNum);
            const size_t a = in[0]->meta.layout[MESH_CSR_NNZ];
            const size_t v = in[1]->meta.layout[MESH_CSR_NNZ];
            const size_t w = in[2]->meta.layout[MESH_CSR_NNZ];
            expected = 32 * (stored + r * (a + v + w + w));
        } else {
            const size_t n = in[1]->meta.layout[MESH_VECTOR_LENGTH];
            const size_t r = in[2]->meta.layout[MESH_VECTOR_LENGTH];
            const size_t steps = (size_t)mesh_native_attr(req, "steps", MESH_ATTR_U64)->as.u64;
            const size_t lifts = meta.kind == MESH_KIND_NUM_Q ? steps + 1
                                : !strcmp(route->operation_id, "reduced.lift");
            const size_t passes = n + r * (1 + steps * r + lifts * n);
            expected = 32 * passes + r * sizeof(MeshNum) + r * sizeof(MeshNum);
        }
        mesh_recount_expected(expected);
    }
#endif
    if (s == MESH_OK)
        s = mesh_api_charge(ctx, traversal);
    if (s != MESH_OK)
        return s;
    MeshValue *result = NULL;
    if (meta.kind == MESH_KIND_REDUCED) {
        s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &result);
        if (s == MESH_OK)
            s = build(ctx, in, result);
    } else {
        size_t steps = (size_t)mesh_native_attr(req, "steps", MESH_ATTR_U64)->as.u64;
        bool lift = !strcmp(route->operation_id, "reduced.lift");
        s = evolve(ctx, in, steps, &meta, lift, &result);
    }
    if (s != MESH_OK) {
        mesh_value_release(result);
        return s;
    }
    *out = result;
    return MESH_OK;
}

const MeshNativeModule mesh_reduced_module = {
    routes, sizeof routes / sizeof routes[0], NULL, probe, run, NULL, NULL, destroy, NULL};

#undef Q
