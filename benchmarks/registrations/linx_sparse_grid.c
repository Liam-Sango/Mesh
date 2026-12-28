/* Dense oracles for sparse elimination, factorizations, and residual certificates. */
#include <mesh/formats/inverse.h>
#include <mesh/formats/qr.h>
#include "linx.h"

enum { LIMIT = 8, CELLS = LIMIT * LIMIT, REPORT = 5 + 3 * LIMIT + CELLS };
enum { PATTERN, DESCRIBE, LDLT, LDL_SOLVE, QR, QR_APPLY, QR_TRANSPOSE, QR_SOLVE, QR_NORMS, CG, GMRES, CERTIFY };

static const LxRoute routes[] = {
    {"S66.pattern.analyze.v1", "linear.elimination_pattern", "dense_graph_clique_completion"},
    {"S66.pattern.describe.v1", "linear.describe_pattern", "dense_symbolic_report_serialization"},
    {"S67.ldlt.factor.v1", "linear.ldlt", "dense_cholesky_factorization"},
    {"S67.ldlt.solve.v1", "linear.solve", "dense_cholesky_triangular_solve"},
    {"S68.qr.factor.v1", "linear.qr_factor", "dense_givens_qr"},
    {"S68.qr.apply.v1", "linear.qr_apply", "dense_orthogonal_column_product"},
    {"S68.qr.transpose.v1", "linear.qr_transpose", "dense_orthogonal_transpose_product"},
    {"S68.qr.solve.v1", "linear.qr_solve", "dense_givens_triangular_solve"},
    {"S68.qr.norms.v1", "linear.qr_norms", "dense_squared_column_norms"},
    {"S69.cg.solve.v1", "linear.cg", "dense_quadratic_line_minimization"},
    {"S70.gmres.solve.v1", "linear.gmres", "dense_two_direction_least_squares"},
    {"S74.inverse.certify.v1", "linear.certify_inverse", "dense_infinity_norm_certificate"},
};

typedef struct {
    size_t width, fill, work, entries;
    size_t offsets[LIMIT + 1], columns[CELLS];
} DensePattern;

typedef struct {
    size_t n, rows;
    uint64_t order[LIMIT];
    double a[CELLS], b[LIMIT], m[CELLS], guess[LIMIT];
    double prepared[2 * CELLS];
    DensePattern symbolic;
} SparseData;

static void dense_pattern(const SparseData *d, DensePattern *pattern)
{
    const size_t n = d->n;
    bool graph[CELLS];
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j)
            graph[i * n + j] = i != j && d->a[d->order[i] * n + d->order[j]] != 0;

    pattern->width = pattern->fill = pattern->work = pattern->entries = 0;
    pattern->offsets[0] = 0;
    for (size_t i = 0; i < n; ++i) {
        size_t children = 0;
        for (size_t j = i + 1; j < n; ++j) {
            if (!graph[i * n + j])
                continue;
            ++children;
            pattern->columns[pattern->entries++] = j;
            for (size_t k = j + 1; k < n; ++k)
                if (graph[i * n + k] && !graph[j * n + k]) {
                    graph[j * n + k] = graph[k * n + j] = true;
                    ++pattern->fill;
                }
        }
        pattern->offsets[i + 1] = pattern->entries;
        if (children > pattern->width)
            pattern->width = children;
        pattern->work += children * children;
    }
}

static void pattern_report(const SparseData *d, const DensePattern *pattern, double *out)
{
    const size_t n = d->n;
    out[0] = (double)n;
    out[1] = (double)pattern->entries;
    out[2] = (double)pattern->fill;
    out[3] = (double)pattern->width;
    out[4] = (double)pattern->work;
    for (size_t i = 0; i < n; ++i) {
        const size_t start = pattern->offsets[i], end = pattern->offsets[i + 1];
        out[5 + 3 * i] = (double)d->order[i];
        out[6 + 3 * i] = (double)(end == start ? n : pattern->columns[start]);
        out[7 + 3 * i] = (double)(end - start);
    }
    for (size_t i = 0; i < pattern->entries; ++i)
        out[5 + 3 * n + i] = (double)pattern->columns[i];
}

static void cholesky(const double *a, size_t n, double *l)
{
    memset(l, 0, n * n * sizeof *l);
    for (size_t j = 0; j < n; ++j)
        for (size_t i = j; i < n; ++i) {
            const double pivot = a[i * n + j] - lx_dot(l + i * n, l + j * n, j);
            l[i * n + j] = i == j ? sqrt(pivot) : pivot / l[j * n + j];
        }
}

static void cholesky_solve(const double *l, const double *b, size_t n, double *out)
{
    for (size_t i = 0; i < n; ++i)
        out[i] = (b[i] - lx_dot(l + i * n, out, i)) / l[i * n + i];
    for (size_t i = n; i-- > 0;) {
        for (size_t j = i + 1; j < n; ++j)
            out[i] -= l[j * n + i] * out[j];
        out[i] /= l[i * n + i];
    }
}

static void givens_qr(const SparseData *d, double *out)
{
    const size_t n = d->n, m = d->rows;
    double q[CELLS], r[CELLS];
    for (size_t i = 0; i < m; ++i) {
        for (size_t j = 0; j < n; ++j)
            r[i * n + j] = d->a[i * n + d->order[j]];
        for (size_t j = 0; j < m; ++j)
            q[i * m + j] = i == j;
    }
    for (size_t j = 0; j < n; ++j)
        for (size_t i = j + 1; i < m; ++i) {
            const double h = hypot(r[j * n + j], r[i * n + j]);
            if (h == 0)
                continue;
            const double c = r[j * n + j] / h, s = r[i * n + j] / h;
            for (size_t k = j; k < n; ++k) {
                const double u = r[j * n + k], v = r[i * n + k];
                r[j * n + k] = c * u + s * v;
                r[i * n + k] = -s * u + c * v;
            }
            for (size_t k = 0; k < m; ++k) {
                const double u = q[k * m + j], v = q[k * m + i];
                q[k * m + j] = c * u + s * v;
                q[k * m + i] = -s * u + c * v;
            }
        }
    for (size_t i = 0; i < m; ++i)
        for (size_t j = 0; j < n; ++j)
            out[i * n + j] = q[i * m + j] * r[j * n + j];
    for (size_t i = 0; i < n; ++i) {
        double *row = out + m * n + i * n;
        for (size_t j = 0; j < n; ++j)
            row[j] = j < i ? 0 : r[i * n + j] / r[i * n + i];
    }
}

static double inf(const double *x, size_t n)
{
    double result = 0;
    for (size_t i = 0; i < n; ++i)
        result = fmax(result, fabs(x[i]));
    return result;
}

static void inverse_report(const SparseData *d, double *out)
{
    const size_t n = d->n;
    double residual[LIMIT], corrected[LIMIT], product[CELLS];
    lx_product(d->m, d->a, product, n, n, n);
    double q = 0;
    for (size_t i = 0; i < n; ++i) {
        double row = 0;
        for (size_t j = 0; j < n; ++j)
            row += fabs((double)(i == j) - product[i * n + j]);
        q = fmax(q, row);
    }
    lx_matvec(d->a, out, residual, n, n);
    for (size_t i = 0; i < n; ++i)
        residual[i] = d->b[i] - residual[i];
    lx_matvec(d->m, residual, corrected, n, n);
    out[n] = inf(residual, n);
    out[n + 1] = q;
    out[n + 2] = inf(corrected, n) / (1 - q);
}

static void sparse_reference(const void *input, size_t op, double *out)
{
    const SparseData *d = input;
    const size_t n = d->n, rows = d->rows;
    const double *u = d->prepared;
    switch (op) {
    case PATTERN: {
        DensePattern pattern;
        dense_pattern(d, &pattern);
        pattern_report(d, &pattern, out);
        break;
    }
    case DESCRIBE:
        pattern_report(d, &d->symbolic, out);
        break;
    case LDLT:
        cholesky(d->a, n, out);
        break;
    case LDL_SOLVE:
        cholesky_solve(d->prepared, d->b, n, out);
        break;
    case QR:
        givens_qr(d, out);
        break;
    case QR_APPLY:
        lx_matvec(u, d->b, out, rows, n);
        break;
    case QR_TRANSPOSE: case QR_NORMS: case QR_SOLVE:
        for (size_t j = 0; j < n; ++j) {
            double total = 0;
            for (size_t i = 0; i < rows; ++i)
                total += u[i * n + j] * (op == QR_NORMS ? u[i * n + j] : d->b[i]);
            out[j] = total;
        }
        if (op == QR_SOLVE) {
            const double *r = u + n * rows;
            double norms[LIMIT], solved[LIMIT];
            sparse_reference(input, QR_NORMS, norms);
            for (size_t i = n; i-- > 0;) {
                out[i] /= norms[i];
                for (size_t j = i + 1; j < n; ++j)
                    out[i] -= r[i * n + j] * out[j];
                solved[d->order[i]] = out[i];
            }
            memcpy(out, solved, n * sizeof *out);
        }
        break;
    case CG: {
        double image[LIMIT];
        lx_matvec(d->a, d->b, image, n, n);
        const double alpha = lx_dot(d->b, d->b, n) / lx_dot(d->b, image, n);
        for (size_t i = 0; i < n; ++i)
            out[i] = alpha * d->b[i];
        lx_matvec(d->a, out, image, n, n);
        double margin = INFINITY;
        for (size_t i = 0; i < n; ++i) {
            image[i] = d->b[i] - image[i];
            double row = d->a[i * n + i];
            for (size_t j = 0; j < n; ++j)
                if (j != i)
                    row -= fabs(d->a[i * n + j]);
            margin = fmin(margin, row);
        }
        out[n] = inf(image, n);
        out[n + 1] = margin;
        out[n + 2] = out[n] / margin;
        break;
    }
    case GMRES: {
        /* At zero, a two-direction restart minimizes ||b-Ax|| on span(b, Ab). */
        double ab[LIMIT], aab[LIMIT];
        lx_matvec(d->a, d->b, ab, n, n);
        lx_matvec(d->a, ab, aab, n, n);
        const double uu = lx_dot(ab, ab, n), uv = lx_dot(ab, aab, n), vv = lx_dot(aab, aab, n);
        const double ub = lx_dot(ab, d->b, n), vb = lx_dot(aab, d->b, n), det = uu * vv - uv * uv;
        const double alpha = (ub * vv - vb * uv) / det, beta = (vb * uu - ub * uv) / det;
        for (size_t i = 0; i < n; ++i)
            out[i] = alpha * d->b[i] + beta * ab[i];
        inverse_report(d, out);
        break;
    }
    case CERTIFY:
        memcpy(out, d->guess, n * sizeof *out);
        inverse_report(d, out);
        break;
    }
}

static MeshValue *inverse_pair(MeshContext *ctx, const SparseData *d)
{
    const size_t n = d->n;
    size_t offsets[2][LIMIT + 1], columns[2][CELLS];
    MeshNumberInput numbers[2][CELLS];
    uint32_t limbs[2][2 * CELLS];
    const MeshInverseInput spec = {
        lx_csr_input(d->a, n, n, offsets[0], columns[0], numbers[0], limbs[0]),
        lx_csr_input(d->m, n, n, offsets[1], columns[1], numbers[1], limbs[1])
    };
    return lx_import(ctx, "linear.inverse@1", &spec, sizeof spec);
}

static MeshValue *qr_schedule(MeshContext *ctx, const SparseData *d)
{
    const size_t n = d->n, m = d->rows;
    size_t order[LIMIT], row_offsets[LIMIT + 1] = {0}, prior_offsets[LIMIT + 1] = {0};
    size_t row_index[CELLS], prior_index[CELLS], row_count = 0, prior_count = 0;
    for (size_t j = 0; j < n; ++j) {
        order[j] = (size_t)d->order[j];
        for (size_t i = 0; i < m; ++i)
            row_index[row_count++] = i;
        row_offsets[j + 1] = row_count;
        for (size_t i = 0; i < j; ++i)
            prior_index[prior_count++] = i;
        prior_offsets[j + 1] = prior_count;
    }
    const MeshQrScheduleInput schedule = {m, n, order, row_offsets, row_index,
                                          prior_offsets, prior_index, row_count, prior_count};
    return lx_import(ctx, "linear.qr_schedule@1", &schedule, sizeof schedule);
}

static void check_factor(MeshContext *ctx, const SparseData *d, const MeshValue *value,
                         const double *factor, bool qr)
{
    const size_t n = d->n, rows = qr ? d->rows : n;
    for (size_t j = 0; j < n; ++j) {
        double rhs[LIMIT] = {0}, wanted[LIMIT], unit[LIMIT] = {0};
        unit[j] = 1;
        if (qr) {
            for (size_t i = 0; i < rows; ++i)
                wanted[i] = factor[i * n + j];
            MeshValue *basis = lx_vector(ctx, MESH_DOMAIN_Q, unit, n);
            MeshValue *observed = lx_call(ctx, NULL, "linear.qr_apply", NULL, 0, value, basis, NULL);
            lx_check_vector(ctx, observed, wanted, rows);
            mesh_value_release(observed);
            mesh_value_release(basis);
            for (size_t i = 0; i < rows; ++i)
                rhs[i] = d->a[i * n + j];
            memcpy(wanted, unit, n * sizeof *unit);
        } else {
            rhs[j] = 1;
            cholesky_solve(factor, rhs, n, wanted);
        }
        MeshValue *b = lx_vector(ctx, MESH_DOMAIN_Q, rhs, rows);
        MeshValue *observed = lx_call(ctx, NULL, qr ? "linear.qr_solve" : "linear.solve", NULL, 0, value, b, NULL);
        lx_check_vector(ctx, observed, wanted, n);
        mesh_value_release(observed);
        mesh_value_release(b);
    }
}

static void run(size_t op, size_t scale)
{
    const size_t n = 3 + scale, rows = n + 2, n2 = n * n;
    SparseData data = {.n = n, .rows = rows};
    for (size_t i = 0; i < rows; ++i) {
        data.b[i] = (double)((i + 3) % 5) - 1;
        data.guess[i] = (double)((i + 1) % 3) - 1;
    }

    MeshContext *ctx = lx_context();
    MeshValue *a = NULL, *b = NULL, *c = NULL;
    MeshAttr attrs[3];
    size_t attr_count = 0, cells = n, scratch = 0;
    size_t index_bytes = 0;
    const char *scope = "decoded dense operands to mathematical result";
    if (op <= LDL_SOLVE) {
        for (size_t i = 0; i < n; ++i) {
            data.order[i] = (i + 1) % n;
            data.a[i * n + i] = (double)(n + i + 1);
            if (i)
                data.a[i] = data.a[i * n] = -1;
            if (i + 2 < n)
                data.a[i * n + i + 2] = data.a[(i + 2) * n + i] = 1;
        }
        a = lx_csr(ctx, data.a, n, n);
        const MeshAttr order = LX_LIST("order", data.order, n);
        if (op <= DESCRIBE) {
            dense_pattern(&data, &data.symbolic);
            cells = 5 + 3 * n + data.symbolic.entries;
        }
        if (op == PATTERN) {
            attrs[attr_count++] = order;
            index_bytes = (n + 5 + data.symbolic.entries) * sizeof(size_t) + n2 * sizeof(bool);
        } else {
            MeshValue *pattern = lx_call(ctx, NULL, "linear.elimination_pattern", &order, 1, a, NULL, NULL);
            if (op == LDLT) {
                b = pattern;
                cells = n2;
            } else {
                MeshValue *prepared = op == DESCRIBE ? pattern
                    : lx_call(ctx, NULL, "linear.ldlt", NULL, 0, a, pattern, NULL);
                mesh_value_release(a);
                a = prepared;
                if (op == DESCRIBE) {
                    scope = "independently prepared symbolic structure to exported report";
                } else {
                    mesh_value_release(pattern);
                    cholesky(data.a, n, data.prepared);
                    b = lx_vector(ctx, MESH_DOMAIN_Q, data.b, n);
                    scope = "prepared dense Cholesky factor and right-hand side to solution";
                }
            }
        }
    } else if (op <= QR_NORMS) {
        for (size_t j = 0; j < n; ++j) {
            data.order[j] = n - 1 - j;
            data.a[j * n + j] = (double)(1 + j % 2);
            data.a[(j + 1) * n + j] = 1;
            data.a[(rows - 1) * n + j] = j % 2 ? -1 : 1;
        }
        a = lx_csr(ctx, data.a, rows, n);
        MeshValue *schedule = qr_schedule(ctx, &data);
        if (op == QR) {
            b = schedule;
            cells = rows * n + n2;
            scratch = rows * n + rows * rows;
        } else {
            MeshValue *factor = lx_call(ctx, NULL, "linear.qr_factor", NULL, 0, a, schedule, NULL);
            mesh_value_release(a);
            mesh_value_release(schedule);
            a = factor;
            givens_qr(&data, data.prepared);
            if (op != QR_NORMS)
                b = lx_vector(ctx, MESH_DOMAIN_Q, data.b, op == QR_APPLY ? n : rows);
            cells = op == QR_APPLY ? rows : n;
            if (op == QR_SOLVE)
                scratch = 2 * n;
            scope = "prepared dense orthogonal columns and needed right-hand side to result";
        }
    } else {
        for (size_t i = 0; i < n; ++i) {
            data.a[i * n + i] = 4 + (double)(i % 3);
            data.m[i * n + i] = 0.25;
            if (i + 1 < n) {
                data.a[i * n + i + 1] = 1;
                if (op == CG)
                    data.a[(i + 1) * n + i] = 1;
            }
        }
        b = lx_vector(ctx, MESH_DOMAIN_Q, data.b, n);
        cells = n + 3;
        if (op == CG) {
            a = lx_csr(ctx, data.a, n, n);
            attrs[attr_count++] = LX_U64("iterations", 1);
            attrs[attr_count++] = LX_U64("jacobi", 0);
            scratch = n;
        } else {
            a = inverse_pair(ctx, &data);
            scratch = n2 + 2 * n;
            if (op == GMRES) {
                attrs[attr_count++] = LX_U64("restart", 2);
                attrs[attr_count++] = LX_U64("cycles", 1);
                attrs[attr_count++] = LX_U64("reorthogonalize", 0);
                scratch += 2 * n;
            } else {
                c = lx_vector(ctx, MESH_DOMAIN_Q, data.guess, n);
            }
        }
    }

    double expected[2 * CELLS + REPORT];
    sparse_reference(&data, op, expected);
    lx_variant(scale);
    MeshValue *result = lx_call(ctx, routes[op].pin, routes[op].operation, attrs, attr_count, a, b, c);
    size_t checks = cells;
    if (op == PATTERN) {
        MeshValue *description = lx_call(ctx, NULL, "linear.describe_pattern", NULL, 0, result, NULL, NULL);
        lx_check_vector(ctx, description, expected, cells);
        mesh_value_release(description);
    } else if (op == LDLT || op == QR) {
        check_factor(ctx, &data, result, expected, op == QR);
        checks = n2 + (op == QR ? n * rows : 0);
    } else {
        lx_check_vector(ctx, result, expected, cells);
    }
    lx_report(&routes[op], scale, "matrix_columns", n, scope, (scratch + cells) * sizeof *expected + index_bytes,
              checks, sparse_reference, &data, op, expected, cells);
    mesh_value_release(result);
    mesh_value_release(c);
    mesh_value_release(b);
    mesh_value_release(a);
    lx_ok(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t op = 0; op < LX_COUNT(routes); ++op)
        for (size_t scale = 0; scale < LX_COUNT(lx_scales); ++scale)
            run(op, scale);
    return 0;
}
