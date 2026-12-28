/* Certify a proposed column space without materializing its projector.
 * Orthogonality makes the energy difference exact even for tiny residuals. */
#include "specialists/linear/dense_q.h"
#include <string.h>

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S83", "S83.projection.residual.v1", "projection.residual", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT, &mesh_projection_module, false},
    {"S83", "S83.projection.apply.v1", "projection.apply", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_projection_module, false}
};

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshAttr *rows = mesh_native_attr(req, "rows", MESH_ATTR_U64);
    if (!rows || req->attr_count != 1 || !rows->as.u64 || rows->as.u64 > SIZE_MAX)
        return MESH_INVALID;
    if (inputs[0]->info.domain != Q || inputs[1]->info.domain != Q)
        return MESH_UNSUPPORTED;
    const size_t n = (size_t)rows->as.u64, q = inputs[0]->layout[MESH_VECTOR_LENGTH];
    const size_t a = inputs[1]->layout[MESH_VECTOR_LENGTH], r = q / n;
    if (!q || !a || q % n || a % n || r > n)
        return MESH_INVALID;

    const bool integral = inputs[0]->integer_entries && inputs[1]->integer_entries;
    const size_t basis_bits = inputs[0]->info.coefficient_bits_upper;
    const size_t input_bits = inputs[1]->info.coefficient_bits_upper;
    const size_t logn = mesh_api_ceil_log2(n), logr = mesh_api_ceil_log2(r);
    const size_t m = a / n;
    size_t gram_bits, dot_bits, result_bits, kernel_bits;
    if (!mesh_api_mul_size(integral ? 1 : n, basis_bits, &gram_bits) ||
        !mesh_api_mul_size(gram_bits, 2, &gram_bits) ||
        !mesh_api_add_size(gram_bits, logn, &gram_bits) ||
        !mesh_api_add_size(basis_bits, input_bits, &dot_bits) ||
        !mesh_api_mul_size(integral ? 1 : n, dot_bits, &dot_bits) ||
        !mesh_api_add_size(dot_bits, logn, &dot_bits))
        return MESH_RANGE;

    const bool residual = route->output == MESH_KIND_NUM_Q;
    if (residual) {
        /* The squared global denominator clears the whole energy
         * difference, including each partially accumulated column. */
        size_t lifted_basis, lifted_input;
        if (!mesh_api_mul_size(integral ? 1 : q, basis_bits, &lifted_basis) ||
            !mesh_api_mul_size(integral ? 1 : a, input_bits, &lifted_input) ||
            !mesh_api_add_size(lifted_basis, lifted_input, &result_bits) ||
            !mesh_api_mul_size(result_bits, 2, &result_bits) ||
            !mesh_api_add_size(result_bits, 2 * logn + logr + mesh_api_ceil_log2(m) + 1,
                               &result_bits))
            return MESH_RANGE;
    } else {
        /* One projected entry uses a column of A and every basis entry,
         * with the requested row of the basis appearing a second time. */
        size_t basis_count, lifted_basis, lifted_input;
        if (!mesh_api_add_size(q, r, &basis_count) ||
            !mesh_api_mul_size(integral ? 2 : basis_count, basis_bits, &lifted_basis) ||
            !mesh_api_mul_size(integral ? 1 : n, input_bits, &lifted_input) ||
            !mesh_api_add_size(lifted_basis, lifted_input, &result_bits) ||
            !mesh_api_add_size(result_bits, logn + logr, &result_bits))
            return MESH_RANGE;
    }

    const MeshDomain arithmetic = integral ? MESH_DOMAIN_Z : Q;
    size_t work, gram_steps, dot_steps, result_steps;
    if (!mesh_api_add_size(q, a, &work) ||
        !mesh_api_mul_size(r + 1, q, &gram_steps) ||
        !mesh_api_add_size(gram_steps, gram_steps / n, &gram_steps) ||
        !mesh_api_mul_size(a, r, &dot_steps) ||
        !mesh_api_mul_size(dot_steps, 2, &dot_steps))
        return MESH_RANGE;
    if (residual) {
        /* Two ops per term in the input norm and captured column
         * energies, followed by subtraction and a scalar copy. */
        if (!mesh_api_mul_size(m, r, &result_steps) ||
            !mesh_api_add_size(result_steps, a, &result_steps) ||
            !mesh_api_mul_size(result_steps, 2, &result_steps) ||
            !mesh_api_add_size(result_steps, 2, &result_steps))
            return MESH_RANGE;
        *out = mesh_native_scalar_metadata(Q, result_bits);
    } else {
        result_steps = dot_steps;
        MeshApiStatus status = mesh_vector_metadata(Q, a, result_bits, out);
        if (status != MESH_OK)
            return status;
        out->integer_entries = integral;
    }
    kernel_bits = gram_bits > dot_bits ? gram_bits : dot_bits;
    if (result_bits > kernel_bits)
        kernel_bits = result_bits;
    if (!dense_cost_add(arithmetic, gram_bits, gram_steps, &work) ||
        !dense_cost_add(arithmetic, dot_bits, dot_steps, &work) ||
        !dense_cost_add(arithmetic, result_bits, result_steps, &work))
        return MESH_RANGE;
    return dense_bound_with_work(out, kernel_bits, work, r, bound);
}

static MeshApiStatus orthogonal(MeshContext *ctx, const MeshNum *q, size_t n, size_t r)
{
    for (size_t i = 0; i < r; ++i) {
        MeshApiStatus s = dense_visit(ctx, 1);
        if (s != MESH_OK)
            return s;
        for (size_t j = 0; j <= i; ++j) {
            MeshNum dot = {0}, expected = {0};
            s = dense_visit(ctx, 1);
            if (s == MESH_OK)
                s = dense_dot(ctx, n, q + i, r, q + j, r, &dot);
            if (s == MESH_OK)
                s = mesh_num_i64(ctx, Q, i == j, &expected);
            if (s == MESH_OK)
                s = dense_check(ctx, &dot, &expected);
            mesh_num_clear(ctx, &expected);
            mesh_num_clear(ctx, &dot);
            if (s != MESH_OK)
                return s;
        }
    }
    return MESH_OK;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *in[] = {&inputs[0]->meta, &inputs[1]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = probe(route, in, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit_phase(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    const size_t n = (size_t)req->attrs[0].as.u64, length = in[1]->layout[MESH_VECTOR_LENGTH];
    const size_t r = in[0]->layout[MESH_VECTOR_LENGTH] / n, m = length / n;
    const MeshNum *q, *a;
    mesh_api_work_stage(ctx, "projection input validation");
    s = mesh_api_v2(ctx) ? MESH_OK : mesh_api_charge(ctx, n * r + length);
    if (s == MESH_OK)
        s = dense_entries(inputs[0], &q);
    if (s == MESH_OK)
        s = dense_entries(inputs[1], &a);
    if (s == MESH_OK) {
        mesh_api_work_stage(ctx, "projection orthogonality");
        s = orthogonal(ctx, q, n, r);
    }
    if (s != MESH_OK)
        return s;

    mesh_api_work_stage(ctx, "projection accumulation");
    MeshValue *result = NULL;
    MeshNum norm = {0}, captured = {0}, loss = {0}, *projected = NULL;
    uint64_t *ids;
    if (meta.kind == MESH_KIND_NUM_Q)
        s = dense_dot(ctx, length, a, 1, a, 1, &norm);
    else {
        s = mesh_vector_new(ctx, &meta, &result, &ids, &projected);
#ifdef MESH_BENCH_RECOUNT
        if (s == MESH_OK && mesh_api_v2(ctx))
            mesh_recount_expected(result->meta.layout[MESH_VECTOR_LENGTH]);
#endif
        if (s == MESH_OK)
            s = dense_visit(ctx, length);
        if (s == MESH_OK)
            for (size_t i = 0; i < length; ++i)
                ids[i] = i;
    }
    void *storage = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, r * sizeof(MeshNum), &storage);
    MeshNum *column = storage;
    if (column) {
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(ctx)) {
            const size_t bytes = sizeof *column * (in[0]->layout[MESH_VECTOR_LENGTH] / n);
            mesh_recount_expected(bytes / 4 + (bytes % 4 != 0));
        }
#endif
        s = dense_visit(ctx, mesh_api_byte_work(r * sizeof *column));
        if (s == MESH_OK)
            memset(column, 0, r * sizeof *column);
    }
    for (size_t j = 0; s == MESH_OK && j < m; ++j) {
        /* Prepay clearing every column slot, including an interrupted column. */
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(ctx))
            mesh_recount_expected(in[0]->layout[MESH_VECTOR_LENGTH] / n + 1);
#endif
        s = dense_visit(ctx, 1 + r);
        if (s != MESH_OK)
            break;
        for (size_t k = 0; s == MESH_OK && k < r; ++k) {
            s = dense_visit(ctx, 1);
            if (s == MESH_OK)
                s = dense_dot(ctx, n, q + k, r, a + j, m, column + k);
        }
        if (projected) {
            for (size_t i = 0; s == MESH_OK && i < n; ++i) {
                s = dense_visit(ctx, 1);
                if (s == MESH_OK)
                    s = dense_dot(ctx, r, q + i * r, 1, column, 1, projected + i * m + j);
            }
        } else if (s == MESH_OK)
            s = dense_dot(ctx, r, column, 1, column, 1, &captured);
        dense_clear(ctx, column, r);
    }
    mesh_api_free(ctx, storage, r * sizeof(MeshNum));
    if (s == MESH_OK && !projected) {
        s = mesh_num_sub(ctx, Q, &norm, &captured, &loss);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, Q, &loss, &result);
    }
    mesh_num_clear(ctx, &norm);
    mesh_num_clear(ctx, &captured);
    mesh_num_clear(ctx, &loss);
#ifdef MESH_BENCH_RECOUNT
    if (s == MESH_OK && projected && mesh_api_v2(ctx))
        mesh_recount_expected(n * m + n * m);
#endif
    if (s == MESH_OK && projected)
        s = dense_visit(ctx, 2 * length);
    if (s == MESH_OK && projected)
        dense_measure(result, projected, length);
    if (s != MESH_OK)
        mesh_value_release(result);
    else
        *out = result;
    return s;
}

const MeshNativeModule mesh_projection_module = {routes, 2, NULL, probe, run, NULL, NULL, NULL, NULL};
