/* S68. Sparse left-looking QR. Each front assembles one pivot column
 * against previously factored columns. Keep the latter sparse and stream
 * them through the panel, so even the workspace requires no dense matrix. */
#include "specialists/linear/qr.h"

#define Q MESH_DOMAIN_Q

enum { ROWS, COLS, FILL, AREA };

/* The packed schedule lists columns in pivot order. Each front has sorted
 * row indices and references only earlier fronts in its prior list. */
typedef struct {
    size_t *order, *row_offsets, *rows, *prior_offsets, *prior;
} Schedule;

static Schedule view(size_t *data, size_t n, size_t fill)
{
    size_t *ro = data + n, *row = ro + n + 1, *po = row + fill;
    return (Schedule){data, ro, row, po, po + n + 1};
}

static bool sorted(const size_t *index, size_t start, size_t end, size_t count, size_t limit)
{
    if (start > end || end > count)
        return false;
    for (size_t k = start; k < end; ++k)
        if (index[k] >= limit || (k > start && index[k - 1] >= index[k]))
            return false;
    return true;
}

MeshApiStatus mesh_qr_import(MeshContext *ctx, const void *raw, size_t size, MeshValue **out)
{
    if (!raw || size != sizeof(MeshQrScheduleInput))
        return MESH_INVALID;
    const MeshQrScheduleInput *p = raw;
    const size_t n = p->columns, u = p->row_count, r = p->prior_count;
    if (!n || n > p->rows || !p->order || !p->row_offsets || !p->prior_offsets ||
        (u && !p->row_indices) || (r && !p->prior_indices))
        return MESH_INVALID;
    size_t terms, bytes, work;
    if (!mesh_api_add_size(u, r, &terms) || !mesh_api_add_size(terms, n, &terms) ||
        !mesh_api_add_size(terms, 2, &bytes) || !mesh_matrix_matrix_add_work(n, 2, &bytes) ||
        !mesh_api_mul_size(bytes, sizeof(size_t), &bytes) || !mesh_api_mul_size(bytes, 8, &work))
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_charge(ctx, work);
    if (s != MESH_OK)
        return s;
    if (p->row_offsets[0] || p->prior_offsets[0] || p->row_offsets[n] != u || p->prior_offsets[n] != r)
        return MESH_INVALID;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_QR_SCHEDULE, bytes, 0, 0);
    m.layout[ROWS] = p->rows;
    m.layout[COLS] = n;
    m.layout[FILL] = u;
    m.info.terms_upper = terms;
    m.info.domain = MESH_DOMAIN_NAT;
    m.info.coefficient_bits_upper = 0;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &m, bytes, &v);
    if (s != MESH_OK)
        return s;
    Schedule f = view(v->data.native.payload, n, u);
    /* Use the zeroed order area as permutation marks before copying. */
    for (size_t j = 0; j < n; ++j) {
        size_t col = p->order[j], a = p->row_offsets[j], b = p->row_offsets[j + 1];
        size_t c = p->prior_offsets[j], d = p->prior_offsets[j + 1];
        if (col >= n || f.order[col] || !sorted(p->row_indices, a, b, u, p->rows) ||
            !sorted(p->prior_indices, c, d, r, j)) {
            mesh_value_release(v);
            return MESH_INVALID;
        }
        f.order[col] = 1;
        if (!mesh_matrix_matrix_add_work(b - a, d - c + 1, &v->meta.layout[AREA])) {
            mesh_value_release(v);
            return MESH_BUDGET;
        }
    }
    memcpy(f.order, p->order, n * sizeof(size_t));
    memcpy(f.row_offsets, p->row_offsets, (n + 1) * sizeof(size_t));
    memcpy(f.prior_offsets, p->prior_offsets, (n + 1) * sizeof(size_t));
    if (u)
        memcpy(f.rows, p->row_indices, u * sizeof(size_t));
    if (r)
        memcpy(f.prior, p->prior_indices, r * sizeof(size_t));
    *out = v;
    return MESH_OK;
}

void mesh_qr_destroy(MeshValue *v)
{
    if (v->meta.kind == MESH_KIND_QR && v->data.native.payload)
        for (size_t i = 0; i < v->meta.info.terms_upper; ++i)
            mesh_num_clear(v->context, mesh_matrix_cells(v) + i);
}

/* Clear each column by its own denominator product s_j to form integer X.
 * The scaled entries and s_j fit h_j = nnz_j * input_bits bits (plus
 * one for empty columns). A Gram determinant of any prefix uses each
 * column twice, with at most n! m^n terms. D_j = H_{j+1}/(s_j^2 H_j)
 * for leading Gram determinants H. R_ij uses the Gram minor replacing
 * column i by j times s_i/(s_j H_{i+1}). U and each intermediate pivot
 * after projection on a prefix are bordered Gram minors with one last
 * row of X, divided by H_prefix s_j. Thus a single bound covers all
 * these fractions, including numerators and denominators before reduction.
 * Dot products share a denominator across rows and need two widths. */
static MeshApiStatus factor_bound(const MeshMetadata *a, const MeshMetadata *p, MeshMetadata *out,
                                  size_t *workspace, size_t *bits, size_t *ops)
{
    const size_t m = p->layout[ROWS], n = p->layout[COLS], u = p->layout[FILL];
    const size_t nz = a->layout[MESH_CSR_NNZ], terms = p->info.terms_upper;
    if (a->layout[MESH_MATRIX_ROWS] != m || a->layout[MESH_MATRIX_COLUMNS] != n)
        return MESH_INVALID;
    size_t minor = 1, bytes = p->info.stored_bytes, heap;
    if (!mesh_matrix_matrix_add_work(nz, a->info.coefficient_bits_upper, &minor) ||
        !mesh_api_mul_size(minor, 2, &minor) ||
        !mesh_matrix_matrix_add_work(n, mesh_api_ceil_log2(m) + mesh_api_ceil_log2(n), &minor) ||
        !mesh_api_mul_size(minor, 2, bits) || !mesh_api_add_size(*bits, mesh_api_ceil_log2(m), bits) ||
        !mesh_matrix_matrix_add_work(terms, sizeof(MeshNum), &bytes) ||
        !mesh_num_heap_bound(Q, minor, terms, &heap) ||
        !mesh_matrix_matrix_add_work(m, 2 * sizeof(size_t), workspace) ||
        !mesh_matrix_matrix_add_work(n + nz + u, 2 * sizeof(size_t), workspace) ||
        !mesh_matrix_matrix_add_work(p->layout[AREA], 4, ops) ||
        !mesh_api_add_size(*ops, terms, ops))
        return MESH_BUDGET;
    *out = mesh_api_metadata(MESH_KIND_QR, bytes, 0, 0);
    memcpy(out->layout, p->layout, sizeof out->layout);
    out->info.terms_upper = terms;
    out->info.domain = Q;
    out->info.rank_upper = n;
    out->info.coefficient_bits_upper = minor;
    return mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ? MESH_OK : MESH_BUDGET;
}

MeshApiStatus mesh_qr_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                            const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const bool factor = route->output == MESH_KIND_QR;
    const bool norms = !strcmp(route->operation_id, "linear.qr_norms");
    const MeshMetadata *p = in[factor ? 1 : 0];
    const size_t m = p->layout[ROWS], n = p->layout[COLS], u = p->layout[FILL];
    if (req->attr_count)
        return MESH_INVALID;
    if (in[0]->info.domain != Q || (!factor && !norms && in[1]->info.domain != Q))
        return MESH_UNSUPPORTED;
    size_t bits = p->info.coefficient_bits_upper, workspace = 0, ops = 0, work = 1024;
    MeshApiStatus s;
    if (factor) {
        s = factor_bound(in[0], p, out, &workspace, &bits, &ops);
        if (s != MESH_OK)
            return s;
        if (!mesh_matrix_matrix_add_work(p->layout[AREA], 32, &work))
            return MESH_BUDGET;
    } else {
        const bool apply = !strcmp(route->operation_id, "linear.qr_apply");
        const bool solve = !strcmp(route->operation_id, "linear.qr_solve");
        size_t result = bits;
        ops = n;
        if (!norms) {
            if (in[1]->layout[MESH_VECTOR_LENGTH] != (apply ? n : m))
                return MESH_INVALID;
            /* U has one denominator per column. For U^T b clear all
             * RHS denominators. For U x also clear each U denominator.
             * For solves, Cramer on X^T X gives x_j = s_j C_j/(H_n B)
             * for RHS denominator B. Products R_ij x_j cancel s_j,
             * so every partial back update shares H_{i+1} H_n B with
             * the initial projection (U_i^T b)/D_i. */
            size_t rhs = in[1]->info.coefficient_bits_upper;
            if (!mesh_api_mul_size(bits, apply ? n : 1, &result) ||
                !mesh_matrix_matrix_add_work(apply ? n : m, rhs, &result) ||
                !mesh_api_add_size(result, mesh_api_ceil_log2(m), &result) ||
                !mesh_matrix_matrix_add_work(u, 2, &ops))
                return MESH_BUDGET;
            bits = result;
            if (solve && (!mesh_api_add_size(bits, p->info.coefficient_bits_upper, &bits) ||
                          !mesh_api_add_size(bits, mesh_api_ceil_log2(n + 1), &bits) ||
                          !mesh_matrix_matrix_add_work(p->info.terms_upper - n - u, 2, &ops) ||
                          !mesh_num_heap_bound(Q, bits, n, &workspace)))
                return MESH_BUDGET;
        }
        s = mesh_vector_metadata(Q, apply ? m : n, result, out);
        if (s != MESH_OK)
            return s;
    }
    size_t units, scratch, heap;
    if (!mesh_num_bound(Q, bits, &units, &scratch) || !mesh_num_heap_bound(Q, bits, 4, &heap) ||
        !mesh_matrix_matrix_add_work(ops, units, &work) ||
        !mesh_matrix_matrix_add_work(workspace, 8, &work) ||
        !mesh_matrix_matrix_add_work(p->info.terms_upper, 64, &work) ||
        !mesh_matrix_matrix_add_work(m, 16, &work) ||
        !mesh_api_add_size(work, out->info.stored_bytes, &bound->work) ||
        !mesh_api_add_size(workspace, scratch, &workspace) ||
        !mesh_api_add_size(workspace, heap, &workspace) ||
        !mesh_api_add_size(workspace, out->retained_bytes, &bound->live_bytes))
        return MESH_BUDGET;
    return MESH_OK;
}

/* With pivot permutation P, AP = U R and U^T U = diag(d). The off-diagonal
 * entries of the unit upper triangular R use the schedule's prior lists. */
typedef struct {
    Schedule f;
    MeshNum *u, *d, *r;
} Factor;

static Factor factor_view(const MeshValue *v)
{
    size_t n = v->meta.layout[COLS], fill = v->meta.layout[FILL];
    MeshNum *u = mesh_matrix_cells(v);
    size_t *indices = (size_t *)(void *)(u + v->meta.info.terms_upper);
    return (Factor){view(indices, n, fill), u, u + fill, u + fill + n};
}

/* Index original columns by CSR position. During the scatter, inverted
 * row lists identify exactly which earlier structural supports intersect
 * the original column. Each successful lookup corresponds to a distinct
 * (front row, prior) pair. Check support containment too, so all checks
 * together visit at most a constant multiple of the panel areas + nnz. */
static MeshApiStatus assemble(MeshContext *ctx, const MeshValue *a, Factor z, size_t *work)
{
    const size_t m = a->meta.layout[MESH_MATRIX_ROWS], n = a->meta.layout[MESH_MATRIX_COLUMNS];
    const size_t nz = a->meta.layout[MESH_CSR_NNZ];
    const size_t *off = mesh_matrix_rowptr(a), *col = mesh_matrix_colidx(a);
    const Schedule f = z.f;
    size_t *head = work, *stamp = head + n, *next = stamp + n, *row = next + nz;
    size_t *slot = row + nz, *first = slot + m, *link = first + m, *owner = link + f.row_offsets[n];
    for (size_t j = 0; j < n; ++j) {
        head[j] = nz;
        stamp[j] = n;
    }
    for (size_t i = 0; i < m; ++i) {
        slot[i] = SIZE_MAX;
        first[i] = SIZE_MAX;
        for (size_t k = off[i]; k < off[i + 1]; ++k) {
            row[k] = i;
            next[k] = head[col[k]];
            head[col[k]] = k;
        }
    }
    for (size_t j = 0; j < n; ++j) {
        size_t lo = f.row_offsets[j], hi = f.row_offsets[j + 1];
        for (size_t k = lo; k < hi; ++k)
            slot[f.rows[k]] = k;
        for (size_t k = f.prior_offsets[j]; k < f.prior_offsets[j + 1]; ++k) {
            size_t i = f.prior[k];
            stamp[i] = j;
            if (f.row_offsets[i + 1] - f.row_offsets[i] > hi - lo)
                return MESH_INVALID;
            for (size_t q = f.row_offsets[i]; q < f.row_offsets[i + 1]; ++q)
                if (slot[f.rows[q]] < lo || slot[f.rows[q]] >= hi)
                    return MESH_INVALID;
        }
        for (size_t k = head[f.order[j]]; k != nz; k = next[k]) {
            const size_t i = row[k];
            if (slot[i] < lo || slot[i] >= hi)
                return MESH_INVALID;
            for (size_t q = first[i]; q != SIZE_MAX; q = link[q])
                if (stamp[owner[q]] != j)
                    return MESH_INVALID;
            MeshApiStatus s = mesh_num_copy(ctx, mesh_matrix_csrvalues(a) + k, z.u + slot[i]);
            if (s != MESH_OK)
                return s;
        }
        for (size_t k = lo; k < hi; ++k) {
            owner[k] = j;
            link[k] = first[f.rows[k]];
            first[f.rows[k]] = k;
        }
    }
    return MESH_OK;
}

static MeshApiStatus divide(MeshContext *ctx, MeshNum *x, const MeshNum *y)
{
    MeshNum q = {0};
    MeshApiStatus s = mesh_num_div(ctx, Q, x, y, &q);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, x);
        *x = q;
    }
    return s;
}

static MeshApiStatus subtract_product(MeshContext *ctx, MeshNum *x, const MeshNum *a, const MeshNum *b)
{
    MeshNum negative = *a; /* Borrow the magnitude for the duration of the multiply. */
    negative.numerator.sign = -negative.numerator.sign;
    return mesh_matrix_add_product(ctx, Q, x, &negative, b);
}

/* Modified Gram-Schmidt in increasing pivot order. A skipped column
 * has disjoint support from the original pivot. Orthogonality preserves
 * that zero inner product through every earlier projection. */
static MeshApiStatus eliminate(MeshContext *ctx, Factor z, size_t n, size_t *slot)
{
    Schedule f = z.f;
    MeshApiStatus s = MESH_OK;
    for (size_t j = 0; j < n && s == MESH_OK; ++j) {
        for (size_t k = f.row_offsets[j]; k < f.row_offsets[j + 1]; ++k)
            slot[f.rows[k]] = k;
        for (size_t k = f.prior_offsets[j]; k < f.prior_offsets[j + 1] && s == MESH_OK; ++k) {
            size_t i = f.prior[k];
            for (size_t q = f.row_offsets[i]; q < f.row_offsets[i + 1] && s == MESH_OK; ++q)
                s = mesh_matrix_add_product(ctx, Q, z.r + k, z.u + q, z.u + slot[f.rows[q]]);
            if (s == MESH_OK)
                s = divide(ctx, z.r + k, z.d + i);
            for (size_t q = f.row_offsets[i]; q < f.row_offsets[i + 1] && s == MESH_OK; ++q)
                s = subtract_product(ctx, z.u + slot[f.rows[q]], z.u + q, z.r + k);
        }
        for (size_t k = f.row_offsets[j]; k < f.row_offsets[j + 1] && s == MESH_OK; ++k)
            s = mesh_matrix_add_product(ctx, Q, z.d + j, z.u + k, z.u + k);
        if (s == MESH_OK && z.d[j].numerator.sign <= 0)
            return MESH_GUARANTEE;
    }
    return s;
}

static MeshApiStatus factorize(MeshContext *ctx, const MeshValue *a, const MeshValue *schedule,
                               const MeshMetadata *meta, MeshValue **v)
{
    const size_t n = meta->layout[COLS], m = meta->layout[ROWS], nz = a->meta.layout[MESH_CSR_NNZ];
    size_t bytes = 2 * (n + m + nz + meta->layout[FILL]) * sizeof(size_t);
    size_t *work = NULL;
    MeshApiStatus s;
    work = mesh_api_alloc_storage(ctx, bytes, &s);
    if (s == MESH_OK)
        s = mesh_native_new(ctx, meta, meta->info.stored_bytes, v);
    if (s == MESH_OK) {
        Factor z = factor_view(*v);
        memcpy(z.f.order, schedule->data.native.payload, schedule->data.native.bytes);
        s = assemble(ctx, a, z, work);
        if (s == MESH_OK)
            s = eliminate(ctx, z, n, work);
    }
    mesh_api_free(ctx, work, bytes);
    return s;
}

static MeshApiStatus action(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                            const MeshMetadata *meta, MeshValue **v)
{
    Factor z = factor_view(in[0]);
    const Schedule f = z.f;
    const size_t n = in[0]->meta.layout[COLS], length = meta->layout[MESH_VECTOR_LENGTH];
    const bool apply = !strcmp(route->operation_id, "linear.qr_apply");
    const bool solve = !strcmp(route->operation_id, "linear.qr_solve");
    const bool norms = !strcmp(route->operation_id, "linear.qr_norms");
    const MeshNum *b = NULL;
    if (!norms) {
        size_t count;
        const uint64_t *ids;
        MeshApiStatus s = mesh_vector_view(in[1], &count, &ids, &b);
        if (s != MESH_OK)
            return s;
        for (size_t i = 0; i < count; ++i)
            if (ids[i] != i)
                return MESH_INVALID;
    }
    MeshNum *x;
    uint64_t *labels;
    MeshApiStatus s = mesh_vector_new(ctx, meta, v, &labels, &x);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < length; ++i)
        labels[i] = i;
    for (size_t j = 0; j < n && s == MESH_OK; ++j) {
        if (norms) {
            s = mesh_num_copy(ctx, z.d + j, x + j);
            continue;
        }
        size_t dest = solve ? f.order[j] : j;
        for (size_t k = f.row_offsets[j]; k < f.row_offsets[j + 1] && s == MESH_OK; ++k) {
            size_t i = f.rows[k];
            s = mesh_matrix_add_product(ctx, Q, x + (apply ? i : dest), z.u + k, b + (apply ? j : i));
        }
        if (solve && s == MESH_OK)
            s = divide(ctx, x + dest, z.d + j);
    }
    if (solve)
        for (size_t j = n; s == MESH_OK && j-- > 0;)
            for (size_t k = f.prior_offsets[j]; s == MESH_OK && k < f.prior_offsets[j + 1]; ++k)
                s = subtract_product(ctx, x + f.order[f.prior[k]], z.r + k, x + f.order[j]);
    if (s == MESH_OK) {
        (*v)->meta.info.coefficient_bits_upper = 0;
        (*v)->meta.retained_bytes = sizeof **v + (*v)->data.native.bytes;
        for (size_t i = 0; i < length; ++i) {
            size_t bits = mesh_num_bits(Q, x + i);
            if (bits > (*v)->meta.info.coefficient_bits_upper)
                (*v)->meta.info.coefficient_bits_upper = bits;
            if (!mesh_api_add_size((*v)->meta.retained_bytes, mesh_num_heap_bytes(x + i),
                                   &(*v)->meta.retained_bytes))
                return MESH_BUDGET;
        }
    }
    return s;
}

MeshApiStatus mesh_qr_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                          const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, NULL};
    if (strcmp(route->operation_id, "linear.qr_norms"))
        im[1] = &in[1]->meta;
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_qr_probe(route, im, req, &m, &b);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    s = route->output == MESH_KIND_QR ? factorize(ctx, in[0], in[1], &m, &v)
                                      : action(ctx, route, in, &m, &v);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}
