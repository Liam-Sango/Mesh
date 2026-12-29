/* S87. Certify a polynomial zero and differentiate its regular local branch. */
#include "specialists/algebra/expression_module.h"
#include "specialists/linear/dense_q.h"
#include "specialists/linear/structured_numeric_module.h"

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S87", "S87.implicit.directional.v1", "implicit.directional", 3,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_implicit_module, false}
};

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    const MeshAttr *degree = mesh_native_attr(req, "degree", MESH_ATTR_U64);
    const size_t length = in[0]->layout[MESH_VECTOR_LENGTH], n = in[1]->layout[MESH_VECTOR_LENGTH];
    const size_t pair = in[2]->layout[MESH_VECTOR_LENGTH], p = pair / 2;
    if (!degree || req->attr_count != 1 || !degree->as.u64 || degree->as.u64 > INT64_MAX ||
        degree->as.u64 > SIZE_MAX || !length || !n || !p || pair % 2)
        return MESH_INVALID;
    bool integral = true;
    size_t width = 1;
    for (size_t i = 0; i < 3; ++i) {
        if (in[i]->info.domain != Q)
            return MESH_UNSUPPORTED;
        integral &= in[i]->integer_entries;
        if (width < in[i]->info.coefficient_bits_upper)
            width = in[i]->info.coefficient_bits_upper;
    }
    size_t vars, stride;
    if (!mesh_api_add_size(n, p, &vars) || !mesh_api_add_size(vars, 2, &stride))
        return MESH_RANGE;
    if (length % stride)
        return MESH_INVALID;
    const size_t rows = length / stride, d = (size_t)degree->as.u64;
    const size_t logd = mesh_api_ceil_log2(d) + 1;
    size_t bits, minor, rhs_minor, update;
    if (integral) {
        /* A primal term has one coefficient and at most d coordinates.
         * A derivative replaces one coordinate by a seed and introduces
         * at most d copies of that magnitude. */
        const size_t coordinate = in[1]->info.coefficient_bits_upper > in[2]->info.coefficient_bits_upper
                                      ? in[1]->info.coefficient_bits_upper
                                      : in[2]->info.coefficient_bits_upper;
        if (!mesh_api_mul_size(d, coordinate ? coordinate : 1, &bits) ||
            !mesh_api_add_size(bits, in[0]->info.coefficient_bits_upper, &bits))
            return MESH_RANGE;
    } else {
        /* A common denominator clears all coefficients, each coordinate
         * to degree d, and every direction entry. Each summand consumes
         * those same factors in its numerator and denominator. */
        if (!mesh_api_mul_size(vars, d, &bits) || !mesh_api_add_size(bits, rows, &bits) ||
            !mesh_api_add_size(bits, p, &bits) || !mesh_api_mul_size(bits, width, &bits))
            return MESH_RANGE;
    }
    if (!mesh_api_add_size(bits, mesh_api_ceil_log2(rows) + logd + 1, &bits) ||
        !mesh_structured_numeric_small_system_bounds(n, bits, bits, &minor, &rhs_minor, &update))
        return MESH_RANGE;

    /* Cramer's ratios share the determinant denominator. A residual sum
     * therefore grows by one entry width and the term count, with the
     * augmented Jacobian's common scale needed for fractional inputs. */
    size_t scratch;
    if (!mesh_api_add_size(minor, bits, &scratch) ||
        !mesh_api_add_size(scratch, mesh_api_ceil_log2(n + 1) + 1, &scratch) ||
        (!integral && !mesh_api_add_size(scratch, update, &scratch)))
        return MESH_RANGE;
    if (scratch < update)
        scratch = update;

    size_t square, cells, solve, solve_tail, steps, row_steps, scans, work;
    const size_t factors = d < vars ? d : vars;
    if (!mesh_api_mul_size(n, n, &square) ||
        !mesh_api_add_size(square, n, &cells) ||
        !mesh_api_mul_size(cells, 2, &cells) ||
        !mesh_api_mul_size(cells, sizeof(MeshNum), &work) ||
        !mesh_api_add_size(cells, 16, &cells) ||
        !mesh_api_mul_size(square, n, &solve) ||
        !mesh_api_mul_size(solve, 2, &solve) ||
        !mesh_api_mul_size(cells - 16, 4, &solve_tail) ||
        !mesh_api_add_size(solve, solve_tail, &solve) ||
        !mesh_api_mul_size(factors, 12 + 4 * logd, &row_steps) ||
        !mesh_api_add_size(row_steps, 3, &row_steps) ||
        !mesh_api_mul_size(rows, n + 1, &steps) ||
        !mesh_api_mul_size(steps, row_steps, &steps) ||
        !mesh_api_mul_size(length, n + 2, &scans) ||
        !mesh_api_add_size(scans, n + pair, &scans) ||
        !mesh_api_add_size(work, scans, &work) ||
        !dense_cost_add(integral ? MESH_DOMAIN_Z : Q, bits, steps, &work) ||
        !dense_cost_add(Q, scratch, solve, &work))
        return MESH_RANGE;
    MeshApiStatus s = mesh_vector_metadata(Q, n, minor, out);
    return s == MESH_OK ? dense_bound_with_work(out, scratch, work, cells, bound) : s;
}

/* Stream two S45 nodes per nonconstant factor. Slots 0 and 1 borrow the
 * running product and the next coordinate. Slots 2 and 3 own the new pair. */
static MeshApiStatus multiply_power(MeshContext *ctx, MeshNum *product, MeshNum *change,
                                    const MeshNum *x, const MeshNum *dx, int64_t exponent)
{
    const ExprNode power = {.op = MESH_EXPR_POWER, .first = 1, .exponent = exponent};
    const ExprNode multiply = {.op = MESH_EXPR_MULTIPLY, .first = 0, .second = 2};
    MeshNum values[4] = {*product, *x}, tangent[4] = {*change, *dx};
    MeshApiStatus s = mesh_expression_primal(ctx, Q, &power, NULL, values, values + 2);
    if (s == MESH_OK)
        s = mesh_expression_propagate_forward(ctx, Q, &power, values, NULL, 2, tangent);
    if (s == MESH_OK)
        s = mesh_expression_primal(ctx, Q, &multiply, NULL, values, values + 3);
    if (s == MESH_OK)
        s = mesh_expression_propagate_forward(ctx, Q, &multiply, values, NULL, 3, tangent);
    mesh_num_clear(ctx, values + 2);
    mesh_num_clear(ctx, tangent + 2);
    mesh_num_clear(ctx, product);
    mesh_num_clear(ctx, change);
    *product = values[3];
    *change = tangent[3];
    return s;
}

static MeshApiStatus differentiate(MeshContext *ctx, const MeshNum *rows, size_t length,
                                   size_t degree, const MeshNum *z, size_t n, const MeshNum *theta,
                                   size_t p, MeshNum *jac, MeshNum *rhs, MeshNum *residual)
{
    const size_t vars = n + p, stride = vars + 2;
    MeshNum one = {0}, zero = {0};
    MeshApiStatus s = mesh_num_i64(ctx, Q, 1, &one);
    for (size_t at = 0; s == MESH_OK && at < length; at += stride) {
        s = dense_visit(ctx, 1);
        if (s != MESH_OK)
            break;
        const MeshNum *row = rows + at;
        int64_t index;
        if (mesh_num_get_i64(Q, row, &index) != MESH_OK || index < 0 || (uint64_t)index >= n) {
            s = MESH_INVALID;
            break;
        }
        const size_t i = (size_t)index;
        /* The final seed is (0,v). The others are the state basis. */
        for (size_t k = 0; s == MESH_OK && k <= n; ++k) {
            MeshNum product = {0}, change = {0};
            s = dense_visit(ctx, 1);
            if (s == MESH_OK)
                s = mesh_num_copy(ctx, row + 1, &product);
            size_t left = degree;
            for (size_t j = 0; s == MESH_OK && j < vars; ++j) {
                s = dense_visit(ctx, 1);
                if (s != MESH_OK)
                    break;
                int64_t e;
                if (mesh_num_get_i64(Q, row + 2 + j, &e) != MESH_OK || e < 0 || (uint64_t)e > left) {
                    s = MESH_INVALID;
                    break;
                }
                if (!e)
                    continue;
                left -= (size_t)e;
                const MeshNum *x = j < n ? z + j : theta + (j - n);
                const MeshNum *dx = j < n ? (j == k ? &one : &zero)
                                           : (k == n ? theta + p + (j - n) : &zero);
                s = multiply_power(ctx, &product, &change, x, dx, e);
            }
            if (s == MESH_OK && k == n)
                s = mesh_expression_accumulate(ctx, Q, residual + i, &product);
            if (s == MESH_OK)
                s = mesh_expression_accumulate(ctx, Q, k == n ? rhs + i : jac + i * n + k, &change);
            mesh_num_clear(ctx, &product);
            mesh_num_clear(ctx, &change);
        }
    }
    mesh_num_clear(ctx, &one);
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        s = dense_visit(ctx, 2);
        if (s == MESH_OK && !mesh_num_is_zero(Q, residual + i))
            s = MESH_GUARANTEE;
    }
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *in[] = {&inputs[0]->meta, &inputs[1]->meta, &inputs[2]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = probe(route, in, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit_phase(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    const size_t length = in[0]->layout[MESH_VECTOR_LENGTH], n = in[1]->layout[MESH_VECTOR_LENGTH];
    const size_t p = in[2]->layout[MESH_VECTOR_LENGTH] / 2, cells = 2 * (n * n + n);
    const size_t bytes = cells * sizeof(MeshNum);
    const MeshNum *data[3];
    /* Charge every exponent scan, including skipped zero powers. The probe
     * bounds these products through the step and scratch-cell counts. */
    mesh_api_work_stage(ctx, "implicit input validation");
    s = mesh_api_v2(ctx) ? MESH_OK : mesh_api_charge(ctx, bytes + length * (n + 2) + n + 2 * p);
    for (size_t i = 0; s == MESH_OK && i < 3; ++i)
        s = dense_entries(inputs[i], data + i);
    void *storage = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, bytes, &storage);
    if (s != MESH_OK)
        return s;
    /* The initialized scratch array is cleared on every later exit. */
    s = dense_visit(ctx, mesh_api_byte_work(bytes) + cells);
    if (s != MESH_OK) {
        mesh_api_free(ctx, storage, bytes);
        return s;
    }
    mesh_api_work_stage(ctx, "implicit differentiation");
    MeshNum *jac = memset(storage, 0, bytes), *rhs = jac + n * n;
    MeshNum *matrix = rhs + n, *residual = matrix + n * n;
    s = differentiate(ctx, data[0], length, (size_t)req->attrs[0].as.u64, data[1], n, data[2], p,
                      jac, rhs, residual);
    MeshValue *result = NULL;
    MeshNum *x = NULL;
    uint64_t *ids = NULL;
    if (s == MESH_OK)
        s = mesh_vector_new(ctx, &meta, &result, &ids, &x);
    for (size_t i = 0; s == MESH_OK && i < n * n; ++i) {
        s = dense_visit(ctx, 1);
        if (s == MESH_OK)
            s = mesh_num_copy(ctx, jac + i, matrix + i);
    }
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        s = dense_visit(ctx, 1);
        if (s != MESH_OK)
            break;
        ids[i] = i;
        s = mesh_num_neg(ctx, Q, rhs + i, x + i);
    }
    if (s == MESH_OK) {
        mesh_api_work_stage(ctx, "implicit elimination");
        s = mesh_structured_numeric_small_solve(ctx, Q, matrix, x, n);
    }
    if (s == MESH_OK)
        mesh_api_work_stage(ctx, "implicit residual validation");
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        s = dense_visit(ctx, 1);
        if (s == MESH_OK)
            s = dense_dot(ctx, n, jac + i * n, 1, x, 1, residual + i);
        if (s == MESH_OK)
            s = mesh_expression_accumulate(ctx, Q, residual + i, rhs + i);
        if (s == MESH_OK)
            s = dense_visit(ctx, 1);
        if (s == MESH_OK && !mesh_num_is_zero(Q, residual + i))
            s = MESH_GUARANTEE;
    }
    if (s == MESH_OK)
        s = dense_visit(ctx, 2 * n);
    dense_clear(ctx, jac, cells);
    mesh_api_free(ctx, storage, bytes);
    if (s != MESH_OK)
        mesh_value_release(result);
    else {
        dense_measure(result, x, n);
        *out = result;
    }
    return s;
}

const MeshNativeModule mesh_implicit_module = {routes, 1, NULL, probe, run, NULL, NULL, NULL, NULL};
