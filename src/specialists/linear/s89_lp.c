/* S89. A finite box makes every nonempty feasible set compact. Some
 * maximizing vertex has d independent active normals, including when the
 * feasible set has empty interior. Enumerate bases, never a grid. */
#include "specialists/linear/lp.h"

#include <limits.h>
#include <string.h>

#define Q MESH_DOMAIN_Q
/* The smaller Euclidean argument halves every two remainders. Allow
 * two native words' worth of iterations and the binomial update. */
#define BASIS_COUNT_STEP_WORK (6 * sizeof(size_t) * CHAR_BIT + 12)

static const MeshBuiltinRoute routes[] = {
    {"S89", "S89.lp.maximize.v1", "lp.maximize", 2, {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_lp_module, false},
    {"S89", "S89.lp.value.v1", "lp.value", 2, {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_Q, MESH_PRECISION_EXACT, &mesh_lp_module, false}
};

static MeshApiStatus lp_plan(MeshContext *ctx, const MeshMetadata *problem,
                             const MeshMetadata *direction, MeshLpPlan *plan)
{
    const size_t d = direction->layout[MESH_VECTOR_LENGTH], n = problem->layout[MESH_VECTOR_LENGTH];
    if (problem->info.domain != Q || direction->info.domain != Q)
        return MESH_UNSUPPORTED;
    if (!d || d > n / 2 || (n - 2 * d) % (d + 1))
        return MESH_INVALID;
    /* A pure box separates by coordinate. The active face for each
     * coordinate follows from the sign of its objective coefficient. */
    if (n == 2 * d) {
        size_t width, steps;
        if (!mesh_api_add_size(problem->info.coefficient_bits_upper,
                               direction->info.coefficient_bits_upper, &width) ||
            !mesh_api_mul_size(width, d, &width) ||
            !mesh_api_add_size(width, mesh_api_ceil_log2(d) + 2, &width) ||
            !mesh_api_mul_size(d, 12, &steps))
            return MESH_RANGE;
        *plan = (MeshLpPlan){d, n, d, width, steps};
        return MESH_OK;
    }
    /* Even the box alone has at least 2^d distinct choices of rows. */
    if (d >= sizeof(size_t) * CHAR_BIT)
        return MESH_RANGE;
    const size_t m = (n - 2 * d) / (d + 1), rows = m + 2 * d;
    size_t bases = 1;
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx)) {
        const size_t binomial_update = 12;
        const size_t euclid_iteration = 3;
        mesh_recount_expected(d * (binomial_update + euclid_iteration * 2 * sizeof(size_t) * CHAR_BIT));
    }
#endif
    MeshApiStatus status = dense_visit(ctx, d * BASIS_COUNT_STEP_WORK);
    if (status != MESH_OK)
        return status;
    for (size_t i = 1; i <= d; ++i) {
        const size_t numerator = rows - d + i;
        const size_t common = (size_t)mesh_num_gcd_u64(numerator, i);
        if (!mesh_api_mul_size(bases / (i / common), numerator / common, &bases))
            return MESH_RANGE;
    }

    /* Gauss-Jordan entries are ratios of augmented minors. Clear each
     * basis denominator once in both minors. The determinant expansion
     * has at most d! terms. Allow a product of two ratios before each
     * subtraction. Vertex coordinates share the basis determinant, so
     * a feasibility or objective dot needs just one more row of factors. */
    size_t bits = problem->info.coefficient_bits_upper, row_bits, steps, per;
    if (bits < direction->info.coefficient_bits_upper)
        bits = direction->info.coefficient_bits_upper;
    if (mesh_api_v2(ctx)) {
        /* Clear each box row with its single endpoint denominator and each
         * general row with at most d+1 denominators. At most min(m,d) general
         * rows participate in any minor. Hadamard is unnecessary: at most d!
         * terms give the d*ceil(log2(d)) allowance in minor_bits. */
        const size_t general = m < d ? m : d;
        size_t minor_bits, reduction_bits, dot_bits;
        if (!mesh_api_mul_size(d + general * d, bits, &minor_bits) ||
            !mesh_api_add_size(minor_bits, d * mesh_api_ceil_log2(d), &minor_bits) ||
            !mesh_api_mul_size(d + 1, bits, &row_bits) ||
            !mesh_api_mul_size(2, minor_bits, &reduction_bits) ||
            !mesh_api_add_size(reduction_bits, row_bits, &reduction_bits) ||
            !mesh_api_add_size(reduction_bits, 1, &reduction_bits) ||
            !mesh_api_mul_size(d, bits, &dot_bits) ||
            !mesh_api_add_size(dot_bits, minor_bits, &dot_bits) ||
            !mesh_api_add_size(dot_bits, mesh_api_ceil_log2(d), &dot_bits))
            return MESH_RANGE;
        /* Pivoted entries of the trailing block use a common pivot minor
         * as denominator. Unpivoted entries additionally divide by their
         * own original row scale. A reduction product uses at most two
         * minors and one such scale. Dot products share the full basis
         * determinant and introduce at most d input denominators. */
        bits = reduction_bits > dot_bits ? reduction_bits : dot_bits;
    } else if (!mesh_api_add_size(bits, 1, &bits) ||
               !mesh_api_mul_size(bits, d + 1, &row_bits) ||
               !mesh_api_add_size(row_bits, mesh_api_ceil_log2(d), &bits) ||
               !mesh_api_mul_size(bits, 2 * d, &bits) ||
               !mesh_api_add_size(bits, 2, &bits)) {
        return MESH_RANGE;
    }
    if (!mesh_api_mul_size(rows, 2 * d + 2, &per) ||
        !mesh_api_add_size(per, 2 * d * d * d + 4 * d * d + 6 * d + 4, &per) ||
        !mesh_api_mul_size(per, bases, &steps) ||
        !mesh_api_add_size(steps, n, &steps))
        return MESH_RANGE;
    /* The index array fits into d extra cells in the live bound. */
    *plan = (MeshLpPlan){d, rows, d * (d + 3), bits, steps};
    return MESH_OK;
}

MeshApiStatus mesh_lp_plan(const MeshMetadata *problem, const MeshMetadata *direction, MeshLpPlan *plan)
{
    return lp_plan(NULL, problem, direction, plan);
}

static bool advance(size_t *basis, size_t d, size_t rows)
{
    for (size_t i = d; i-- > 0;)
        if (basis[i] < rows - d + i) {
            ++basis[i];
            for (size_t j = i + 1; j < d; ++j)
                basis[j] = basis[j - 1] + 1;
            return true;
        }
    return false;
}

/* Box faces use the equality x_i = endpoint irrespective of which
 * inequality is active. The feasibility pass checks both orientations. */
static MeshApiStatus load_basis(MeshContext *ctx, const MeshNum *data, size_t d,
                                const size_t *basis, MeshNum *matrix)
{
    for (size_t i = 0; i < d; ++i) {
        MeshNum *row = matrix + i * (d + 1);
        size_t k = basis[i];
        if (k < 2 * d) {
            MeshApiStatus s = mesh_num_i64(ctx, Q, 1, row + k % d);
            if (s == MESH_OK)
                s = mesh_num_copy(ctx, data + k, row + d);
            if (s != MESH_OK)
                return s;
        } else {
            const MeshNum *src = data + 2 * d + (k - 2 * d) * (d + 1);
            for (size_t j = 0; j <= d; ++j) {
                MeshApiStatus s = mesh_num_copy(ctx, src + j, row + j);
                if (s != MESH_OK)
                    return s;
            }
        }
    }
    return MESH_OK;
}

static MeshApiStatus reduce_basis(MeshContext *ctx, MeshNum *matrix, size_t d, bool *full)
{
    *full = false;
    const size_t stride = d + 1;
    for (size_t k = 0; k < d; ++k) {
        size_t p = k;
        while (p < d && mesh_num_is_zero(Q, matrix + p * stride + k))
            ++p;
        if (p == d)
            return MESH_OK;
        MeshNum *pivot = matrix + k * stride;
        if (p != k)
            for (size_t j = k; j <= d; ++j) {
                MeshNum old = pivot[j];
                pivot[j] = matrix[p * stride + j];
                matrix[p * stride + j] = old;
            }
        /* Only the trailing block and RHS are read after this column. */
        for (size_t j = k + 1; j <= d; ++j) {
            MeshNum x = {0};
            MeshApiStatus s = mesh_num_div(ctx, Q, pivot + j, pivot + k, &x);
            if (s != MESH_OK)
                return s;
            mesh_num_clear(ctx, pivot + j);
            pivot[j] = x;
        }
        for (size_t i = 0; i < d; ++i) {
            MeshNum *row = matrix + i * stride;
            if (i == k || mesh_num_is_zero(Q, row + k))
                continue;
            for (size_t j = k + 1; j <= d; ++j) {
                MeshNum term = {0}, x = {0};
                MeshApiStatus s = mesh_num_mul(ctx, Q, row + k, pivot + j, &term);
                if (s == MESH_OK)
                    s = mesh_num_sub(ctx, Q, row + j, &term, &x);
                mesh_num_clear(ctx, &term);
                if (s != MESH_OK)
                    return s;
                mesh_num_clear(ctx, row + j);
                row[j] = x;
            }
        }
    }
    *full = true;
    return MESH_OK;
}

static MeshApiStatus feasible(MeshContext *ctx, const MeshLpPlan *plan, const MeshNum *data,
                              const MeshNum *x, bool *ok)
{
    const size_t d = plan->dimension;
    *ok = false;
    for (size_t i = 0; i < plan->rows; ++i) {
        int cmp;
        MeshApiStatus s;
        if (i < 2 * d) {
            const MeshNum *coordinate = x + (i % d) * (d + 1);
            s = i < d ? mesh_num_compare(ctx, Q, data + i, coordinate, &cmp)
                      : mesh_num_compare(ctx, Q, coordinate, data + i, &cmp);
        } else {
            const MeshNum *row = data + 2 * d + (i - 2 * d) * (d + 1);
            MeshNum lhs = {0};
            s = dense_dot(ctx, d, row, 1, x, d + 1, &lhs);
            if (s == MESH_OK)
                s = mesh_num_compare(ctx, Q, &lhs, row + d, &cmp);
            mesh_num_clear(ctx, &lhs);
        }
        if (s != MESH_OK || cmp > 0)
            return s;
    }
    *ok = true;
    return MESH_OK;
}

MeshApiStatus mesh_lp_solve(MeshContext *ctx, const MeshLpPlan *plan, const MeshValue *problem,
                            const MeshNum *direction, MeshNum *value, MeshNum *vertex)
{
    const size_t d = plan->dimension;
    const MeshNum *data;
#ifdef MESH_BENCH_RECOUNT
    const size_t data_cells = problem->meta.layout[MESH_VECTOR_LENGTH];
    size_t expected;
    if (data_cells == 2 * d) {
        expected = 6 * data_cells;
    } else {
        const size_t general = (data_cells - 2 * d) / (d + 1);
        const size_t rows = general + d + d;
        size_t combinations = 1;
        for (size_t i = 1; i <= d; ++i) {
            const size_t divisor = (size_t)mesh_num_gcd_u64(combinations, i);
            combinations = (combinations / divisor) * ((rows - d + i) / (i / divisor));
        }
        const size_t augmented = d * (d + 1);
        const size_t per_basis = 2 * (rows * (d + 1) + augmented * (d + 1) + d + d + 2);
        expected = data_cells + combinations * per_basis;
    }
    mesh_recount_expected(expected);
#endif
    MeshApiStatus s = mesh_api_charge(ctx, plan->steps);
    if (s == MESH_OK)
        s = dense_entries(problem, &data);
    for (size_t i = 0; s == MESH_OK && i < d; ++i) {
        int cmp;
        s = mesh_num_compare(ctx, Q, data + i, data + d + i, &cmp);
        if (s == MESH_OK && cmp > 0)
            s = MESH_INVALID;
    }
    if (plan->rows == 2 * d) {
        for (size_t i = 0; s == MESH_OK && i < d; ++i) {
            const MeshNum *x = data + i + (direction[i].numerator.sign > 0 ? d : 0);
            s = dense_dot(ctx, 1, direction + i, 1, x, 1, value);
            if (s == MESH_OK && vertex)
                s = mesh_num_copy(ctx, x, vertex + i);
        }
        return s;
    }
    const size_t cells = d * (d + 1);
    void *storage = NULL;
    const size_t bytes = cells * sizeof(MeshNum) + d * sizeof(size_t);
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, bytes, &storage);
    if (s != MESH_OK)
        return s;
    memset(storage, 0, bytes);
    MeshNum *matrix = storage;
    size_t *basis = (size_t *)(void *)(matrix + cells);
    for (size_t i = 0; i < d; ++i)
        basis[i] = i;
    bool found = false;
    do {
        bool ok = false;
        s = load_basis(ctx, data, d, basis, matrix);
        if (s == MESH_OK)
            s = reduce_basis(ctx, matrix, d, &ok);
        if (s == MESH_OK && ok)
            s = feasible(ctx, plan, data, matrix + d, &ok);
        if (s == MESH_OK && ok) {
            MeshNum score = {0};
            int cmp = 1;
            s = dense_dot(ctx, d, direction, 1, matrix + d, d + 1, &score);
            if (s == MESH_OK && found)
                s = mesh_num_compare(ctx, Q, &score, value, &cmp);
            if (s == MESH_OK && cmp > 0) {
                mesh_num_clear(ctx, value);
                *value = score;
                score = (MeshNum){0};
                found = true;
                if (vertex)
                    for (size_t i = 0; i < d; ++i) {
                        MeshNum *x = matrix + i * (d + 1) + d;
                        mesh_num_clear(ctx, vertex + i);
                        vertex[i] = *x;
                        *x = (MeshNum){0};
                    }
            }
            mesh_num_clear(ctx, &score);
        }
        dense_clear(ctx, matrix, cells);
    } while (s == MESH_OK && advance(basis, d, plan->rows));
    mesh_api_free(ctx, storage, bytes);
    return s == MESH_OK && !found ? MESH_GUARANTEE : s;
}

static MeshApiStatus lp_probe(MeshContext *ctx, const MeshBuiltinRoute *route,
                              const MeshMetadata *const *inputs, const MeshRequest *req,
                              MeshMetadata *out, MeshApiBound *bound, MeshLpPlan *plan)
{
    if (req->attr_count)
        return MESH_INVALID;
    MeshApiStatus s = lp_plan(ctx, inputs[0], inputs[1], plan);
    if (s != MESH_OK)
        return s;
    if (route->output == MESH_KIND_NUM_Q)
        *out = mesh_native_scalar_metadata(Q, plan->bits);
    else
        s = mesh_vector_metadata(Q, plan->dimension, plan->bits, out);
    return s == MESH_OK ? dense_bound(out, plan->bits, plan->steps, plan->cells, bound) : s;
}

static MeshApiStatus probe_metered(MeshContext *ctx, const MeshBuiltinRoute *route,
                                   const MeshMetadata *const *inputs, const MeshRequest *req,
                                   MeshMetadata *out, MeshApiBound *bound)
{
    MeshLpPlan plan;
    MeshApiStatus s = lp_probe(ctx, route, inputs, req, out, bound, &plan);
    /* The executable plan reprobes, then run builds its own plan. */
    if (s == MESH_OK && mesh_api_v2(ctx) && plan.rows > 2 * plan.dimension &&
        !mesh_api_add_size(bound->work, 2 * plan.dimension * BASIS_COUNT_STEP_WORK, &bound->work))
        return MESH_RANGE;
    return s;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    return probe_metered(NULL, route, inputs, req, out, bound);
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    MeshLpPlan plan;
    MeshMetadata meta;
    MeshApiBound bound;
    const MeshMetadata *in[] = {&inputs[0]->meta, &inputs[1]->meta};
    MeshApiStatus s = lp_probe(ctx, route, in, req, &meta, &bound, &plan);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    const MeshNum *direction;
    if (s == MESH_OK)
        s = dense_entries(inputs[1], &direction);
    MeshValue *result = NULL;
    MeshNum score = {0}, *vertex = NULL;
    uint64_t *ids;
    if (s == MESH_OK && meta.kind == MESH_KIND_NUM_VECTOR)
        s = mesh_vector_new(ctx, &meta, &result, &ids, &vertex);
    if (s == MESH_OK)
        s = mesh_lp_solve(ctx, &plan, inputs[0], direction, &score, vertex);
    if (s == MESH_OK && vertex) {
        for (size_t i = 0; i < plan.dimension; ++i)
            ids[i] = i;
        dense_measure(result, vertex, plan.dimension);
    } else if (s == MESH_OK)
        s = mesh_native_number(ctx, Q, &score, &result);
    mesh_num_clear(ctx, &score);
    if (s == MESH_OK)
        *out = result;
    else
        mesh_value_release(result);
    return s;
}

const MeshNativeModule mesh_lp_module = {routes, 2, NULL, probe, run, NULL, NULL, NULL, probe_metered};
