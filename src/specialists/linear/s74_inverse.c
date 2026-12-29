/* S74. Rational left-inverse verification in the subordinate infinity norm.
 * Form one sparse row of MA-I at a time, preserving cancellations before
 * taking absolute values. No contraction evidence survives across calls. */
#include "specialists/linear/inverse.h"

#define Q MESH_DOMAIN_Q

void mesh_inverse_destroy(MeshValue *v)
{
    MeshInverse *p = v->data.native.payload;
    if (p) {
        mesh_value_release(p->a);
        mesh_value_release(p->m);
    }
}

static MeshApiStatus prepare(MeshContext *ctx, MeshInverse pair, MeshValue **out)
{
    const MeshValue *a = pair.a, *m = pair.m;
    const size_t na = a->meta.layout[MESH_CSR_NNZ], nm = m->meta.layout[MESH_CSR_NNZ];
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_INVERSE, sizeof pair, 0, 0);
    meta.layout[INVERSE_N] = a->meta.layout[MESH_MATRIX_ROWS];
    meta.layout[INVERSE_A_NNZ] = na;
    meta.layout[INVERSE_M_NNZ] = nm;
    meta.info.domain = Q;
    meta.info.coefficient_bits_upper = a->meta.info.coefficient_bits_upper;
    if (m->meta.info.coefficient_bits_upper > meta.info.coefficient_bits_upper)
        meta.info.coefficient_bits_upper = m->meta.info.coefficient_bits_upper;
    size_t work = 512;
    if (!mesh_api_add_size(na, nm, &meta.info.terms_upper) ||
        !mesh_matrix_matrix_add_work(meta.info.terms_upper, 128, &work) ||
        !mesh_api_add_size(meta.retained_bytes, a->meta.retained_bytes, &meta.retained_bytes) ||
        !mesh_api_add_size(meta.retained_bytes, m->meta.retained_bytes, &meta.retained_bytes) ||
        !mesh_api_add_size(meta.info.stored_bytes, a->meta.info.stored_bytes, &meta.info.stored_bytes) ||
        !mesh_api_add_size(meta.info.stored_bytes, m->meta.info.stored_bytes, &meta.info.stored_bytes))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_charge(ctx, work);
    if (s != MESH_OK)
        return s;
    MeshDenominatorBound da = {.lcm = 1}, dm = {.lcm = 1};
    for (size_t k = 0; k < na; ++k)
        mesh_num_denominator_add(&da, mesh_matrix_csrvalues(a) + k);
    for (size_t k = 0; k < nm; ++k) {
        mesh_num_denominator_add(&dm, mesh_matrix_csrvalues(m) + k);
        size_t j = mesh_matrix_colidx(m)[k], *row = mesh_matrix_rowptr(a);
        if (!mesh_api_add_size(meta.layout[INVERSE_PRODUCTS], row[j + 1] - row[j],
                               &meta.layout[INVERSE_PRODUCTS]))
            return MESH_RANGE;
    }
    if (!mesh_api_add_size(mesh_num_denominator_log2(da), mesh_num_denominator_log2(dm),
                           &meta.factor_table_bits_upper))
        return MESH_RANGE;
    s = mesh_native_new(ctx, &meta, sizeof pair, out);
    if (s == MESH_OK)
        *(MeshInverse *)(*out)->data.native.payload = pair;
    return s;
}

MeshApiStatus mesh_inverse_import(MeshContext *ctx, const char *id, const void *input, size_t sz,
                                  MeshValue **out)
{
    if (strcmp(id, "linear.inverse@1"))
        return MESH_UNSUPPORTED;
    if (!input || sz != sizeof(MeshInverseInput))
        return MESH_INVALID;
    const MeshInverseInput *p = input;
    if (!p->a.rows || p->a.rows != p->a.columns || p->m.rows != p->a.rows || p->m.columns != p->a.rows)
        return MESH_INVALID;
    if (p->a.domain != Q || p->m.domain != Q)
        return MESH_UNSUPPORTED;
    MeshInverse pair = {0};
    MeshApiStatus s = mesh_matrix_import_csr(ctx, "linear.csr@1", &p->a, sizeof p->a, &pair.a);
    if (s == MESH_OK)
        s = mesh_matrix_import_csr(ctx, "linear.csr@1", &p->m, sizeof p->m, &pair.m);
    if (s == MESH_OK)
        s = prepare(ctx, pair, out);
    if (s != MESH_OK) {
        mesh_value_release(pair.a);
        mesh_value_release(pair.m);
    }
    return s;
}

typedef struct {
    MeshNum residual, column;
    size_t touched;
    bool used;
} Workspace;

MeshApiStatus mesh_inverse_bound(const MeshMetadata *pair, const MeshMetadata *b, size_t xbits,
                                 MeshMetadata *out, MeshApiBound *bound)
{
    const size_t n = pair->layout[INVERSE_N], products = pair->layout[INVERSE_PRODUCTS];
    if (b->info.domain != Q)
        return MESH_UNSUPPORTED;
    if (b->layout[MESH_VECTOR_LENGTH] != n)
        return MESH_INVALID;
    /* D = D_A D_M prod(den b_i) prod(den x_i) clears every partial sum.
     * Both norms and 1-q are bounded by (n+1)^2 times the maximum
     * triple product magnitude. The final quotient is a ratio of two
     * integers scaled by that same D, so it needs no extra width. */
    size_t bits = pair->factor_table_bits_upper, count, size;
    size_t bbits = b->info.coefficient_bits_upper;
    if (!mesh_matrix_matrix_add_work(n, xbits, &bits) ||
        !mesh_matrix_matrix_add_work(n, bbits, &bits) ||
        !mesh_matrix_matrix_add_work(2, pair->info.coefficient_bits_upper, &bits) ||
        !mesh_api_add_size(bits, xbits > bbits ? xbits : bbits, &bits) ||
        !mesh_api_add_size(n, 3, &count) ||
        !mesh_api_add_size(bits, 2 * mesh_api_ceil_log2(n + 1) + 2, &bits) ||
        !mesh_api_mul_size(n, sizeof(Workspace), &size))
        return MESH_RANGE;
    MeshApiStatus s = mesh_vector_metadata(Q, count, bits, out);
    if (s != MESH_OK)
        return s;
    size_t scalar, scratch, heap, cells = 10, ops = 8, work = 1024;
    /* Two operations per matrix-vector term, three per MA term including
     * a possible row sum, and per-row copies, comparisons and diagonal. */
    if (!mesh_num_bound(Q, bits, &scalar, &scratch) ||
        !mesh_matrix_matrix_add_work(n, 2, &cells) ||
        !mesh_num_heap_bound(Q, bits, cells, &heap) ||
        !mesh_matrix_matrix_add_work(pair->info.terms_upper, 2, &ops) ||
        !mesh_matrix_matrix_add_work(products, 3, &ops) ||
        !mesh_matrix_matrix_add_work(n, 12, &ops) ||
        !mesh_matrix_matrix_add_work(ops, scalar, &work) ||
        !mesh_matrix_matrix_add_work(ops, 64, &work) ||
        !mesh_api_add_size(work, size, &work) ||
        !mesh_api_add_size(work, out->info.stored_bytes, &bound->work) ||
        !mesh_api_add_size(size, heap, &size) || !mesh_api_add_size(size, scratch, &size) ||
        !mesh_api_add_size(size, out->retained_bytes, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_inverse_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                 const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    if (req->attr_count || in[2]->layout[MESH_VECTOR_LENGTH] != in[0]->layout[INVERSE_N])
        return MESH_INVALID;
    if (in[2]->info.domain != Q)
        return MESH_UNSUPPORTED;
    return mesh_inverse_bound(in[0], in[1], in[2]->info.coefficient_bits_upper, out, bound);
}

/* Borrow limbs while changing the sign of a local view. */
static MeshNum magnitude(MeshNum x)
{
    if (x.numerator.sign < 0)
        x.numerator.sign = 1;
    return x;
}

static MeshApiStatus maximize(MeshContext *ctx, MeshNum *best, MeshNum candidate)
{
    candidate = magnitude(candidate);
    int cmp;
    MeshApiStatus s = mesh_num_compare(ctx, Q, best, &candidate, &cmp);
    if (s == MESH_OK && cmp < 0) {
        mesh_num_clear(ctx, best);
        s = mesh_num_copy(ctx, &candidate, best);
    }
    return s;
}

static MeshApiStatus row_norm(MeshContext *ctx, const MeshInverse *p, Workspace *w, size_t i,
                              MeshNum *q, MeshNum *mr)
{
    const MeshValue *a = p->a, *m = p->m;
    MeshNum action = {0}, sum = {0};
    size_t count = 1;
    w[0].touched = i;
    w[i].used = true;
    MeshApiStatus s = mesh_num_i64(ctx, Q, -1, &w[i].column);
    for (size_t k = mesh_matrix_rowptr(m)[i]; s == MESH_OK && k < mesh_matrix_rowptr(m)[i + 1]; ++k) {
        size_t j = mesh_matrix_colidx(m)[k];
        const MeshNum *mij = mesh_matrix_csrvalues(m) + k;
        s = mesh_matrix_add_product(ctx, Q, &action, mij, &w[j].residual);
        for (size_t h = mesh_matrix_rowptr(a)[j]; s == MESH_OK && h < mesh_matrix_rowptr(a)[j + 1]; ++h) {
            size_t col = mesh_matrix_colidx(a)[h];
            if (!w[col].used) {
                w[count++].touched = col;
                w[col].used = true;
            }
            s = mesh_matrix_add_product(ctx, Q, &w[col].column, mij, mesh_matrix_csrvalues(a) + h);
        }
    }
    for (size_t k = 0; s == MESH_OK && k < count; ++k) {
        Workspace *slot = w + w[k].touched;
        MeshNum term = magnitude(slot->column), next = {0};
        s = mesh_num_add(ctx, Q, &sum, &term, &next);
        mesh_num_clear(ctx, &sum);
        sum = next;
        mesh_num_clear(ctx, &slot->column);
        slot->used = false;
    }
    if (s == MESH_OK)
        s = maximize(ctx, q, sum);
    if (s == MESH_OK)
        s = maximize(ctx, mr, action);
    mesh_num_clear(ctx, &action);
    mesh_num_clear(ctx, &sum);
    return s;
}

static MeshApiStatus certify(MeshContext *ctx, const MeshInverse *p, const MeshValue *b,
                             const MeshNum *x, Workspace *w, uint64_t *labels, MeshNum *y)
{
    const MeshValue *a = p->a;
    size_t n;
    const uint64_t *ids;
    const MeshNum *rhs;
    MeshApiStatus s = mesh_vector_view(b, &n, &ids, &rhs);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < n + 3; ++i)
        labels[i] = i;
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        if (ids[i] != i)
            return MESH_INVALID;
        s = mesh_num_copy(ctx, x + i, y + i);
        if (s == MESH_OK)
            s = mesh_num_copy(ctx, rhs + i, &w[i].residual);
        for (size_t k = mesh_matrix_rowptr(a)[i]; s == MESH_OK && k < mesh_matrix_rowptr(a)[i + 1]; ++k) {
            MeshNum negative = mesh_matrix_csrvalues(a)[k];
            negative.numerator.sign *= -1;
            s = mesh_matrix_add_product(ctx, Q, &w[i].residual, &negative, x + mesh_matrix_colidx(a)[k]);
        }
        if (s == MESH_OK)
            s = maximize(ctx, y + n, w[i].residual);
    }
    MeshNum mr = {0}, one = {0}, gap = {0};
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        s = row_norm(ctx, p, w, i, y + n + 1, &mr);
    if (s == MESH_OK)
        s = mesh_num_i64(ctx, Q, 1, &one);
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, &one, y + n + 1, &gap);
    if (s == MESH_OK)
        s = gap.numerator.sign > 0 ? mesh_num_div(ctx, Q, &mr, &gap, y + n + 2) : MESH_GUARANTEE;
    mesh_num_clear(ctx, &mr);
    mesh_num_clear(ctx, &one);
    mesh_num_clear(ctx, &gap);
    return s;
}

MeshApiStatus mesh_inverse_verify(MeshContext *ctx, const MeshValue *pair, const MeshValue *b,
                                  const MeshNum *x, const MeshMetadata *meta, MeshValue **out)
{
    size_t n = pair->meta.layout[INVERSE_N], bytes = n * sizeof(Workspace);
    Workspace *w = NULL;
    MeshApiStatus s;
    w = mesh_api_alloc_storage(ctx, bytes, &s);
    if (s != MESH_OK)
        return s;
    memset(w, 0, bytes);
    MeshValue *v = NULL;
    uint64_t *labels;
    MeshNum *y;
    s = mesh_vector_new(ctx, meta, &v, &labels, &y);
    if (s == MESH_OK)
        s = certify(ctx, pair->data.native.payload, b, x, w, labels, y);
    for (size_t i = 0; i < n; ++i) {
        mesh_num_clear(ctx, &w[i].column);
        mesh_num_clear(ctx, &w[i].residual);
    }
    mesh_api_free(ctx, w, bytes);
    if (s == MESH_OK) {
        v->meta.info.coefficient_bits_upper = 0;
        v->meta.retained_bytes = sizeof *v + v->data.native.bytes;
        for (size_t i = 0; i < n + 3; ++i) {
            size_t bits = mesh_num_bits(Q, y + i);
            if (bits > v->meta.info.coefficient_bits_upper)
                v->meta.info.coefficient_bits_upper = bits;
            if (!mesh_api_add_size(v->meta.retained_bytes, mesh_num_heap_bytes(y + i),
                                   &v->meta.retained_bytes))
                s = MESH_RANGE;
        }
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

MeshApiStatus mesh_inverse_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                               const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, &in[1]->meta, &in[2]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_inverse_probe(route, im, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    size_t n;
    const uint64_t *ids;
    const MeshNum *x;
    s = mesh_vector_view(in[2], &n, &ids, &x);
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        if (ids[i] != i)
            s = MESH_INVALID;
    if (s == MESH_OK)
        s = mesh_inverse_verify(ctx, in[0], in[1], x, &meta, out);
    mesh_api_end_kernel(ctx);
    return s;
}
