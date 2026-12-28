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

    /* The square of the product of all input denominators clears both
     * energies. Each projected entry sums n*r triple products. */
    size_t bits, steps, entries, width = inputs[0]->info.coefficient_bits_upper;
    if (width < inputs[1]->info.coefficient_bits_upper)
        width = inputs[1]->info.coefficient_bits_upper;
    if (!mesh_api_add_size(q, a, &entries) ||
        !mesh_api_add_size(width, 2, &width) ||
        !mesh_api_mul_size(entries, width, &bits) ||
        !mesh_api_mul_size(bits, 2, &bits) ||
        !mesh_api_mul_size(entries, r, &steps) ||
        !mesh_api_mul_size(steps, 12, &steps))
        return MESH_RANGE;
    if (route->output == MESH_KIND_NUM_Q)
        *out = mesh_native_scalar_metadata(Q, bits);
    else {
        MeshApiStatus s = mesh_vector_metadata(Q, a, bits, out);
        if (s != MESH_OK)
            return s;
    }
    return dense_bound(out, bits, steps, r, bound);
}

static MeshApiStatus orthogonal(MeshContext *ctx, const MeshNum *q, size_t n, size_t r)
{
    for (size_t i = 0; i < r; ++i)
        for (size_t j = 0; j <= i; ++j) {
            MeshNum dot = {0}, expected = {0};
            MeshApiStatus s = dense_dot(ctx, n, q + i, r, q + j, r, &dot);
            if (s == MESH_OK)
                s = mesh_num_i64(ctx, Q, i == j, &expected);
            if (s == MESH_OK)
                s = dense_check(ctx, &dot, &expected);
            mesh_num_clear(ctx, &expected);
            mesh_num_clear(ctx, &dot);
            if (s != MESH_OK)
                return s;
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
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    const size_t n = (size_t)req->attrs[0].as.u64, length = in[1]->layout[MESH_VECTOR_LENGTH];
    const size_t r = in[0]->layout[MESH_VECTOR_LENGTH] / n, m = length / n;
    const MeshNum *q, *a;
    s = mesh_api_charge(ctx, n * r + length);
    if (s == MESH_OK)
        s = dense_entries(inputs[0], &q);
    if (s == MESH_OK)
        s = dense_entries(inputs[1], &a);
    if (s == MESH_OK)
        s = orthogonal(ctx, q, n, r);
    if (s != MESH_OK)
        return s;

    MeshValue *result = NULL;
    MeshNum norm = {0}, captured = {0}, loss = {0}, *projected = NULL;
    uint64_t *ids;
    if (meta.kind == MESH_KIND_NUM_Q)
        s = dense_dot(ctx, length, a, 1, a, 1, &norm);
    else {
        s = mesh_vector_new(ctx, &meta, &result, &ids, &projected);
        if (s == MESH_OK)
            for (size_t i = 0; i < length; ++i)
                ids[i] = i;
    }
    void *storage = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, r * sizeof(MeshNum), &storage);
    MeshNum *column = storage;
    if (column)
        memset(column, 0, r * sizeof *column);
    for (size_t j = 0; s == MESH_OK && j < m; ++j) {
        for (size_t k = 0; s == MESH_OK && k < r; ++k)
            s = dense_dot(ctx, n, q + k, r, a + j, m, column + k);
        if (projected) {
            for (size_t i = 0; s == MESH_OK && i < n; ++i)
                s = dense_dot(ctx, r, q + i * r, 1, column, 1, projected + i * m + j);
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
    if (s == MESH_OK && projected)
        dense_measure(result, projected, length);
    if (s != MESH_OK)
        mesh_value_release(result);
    else
        *out = result;
    return s;
}

const MeshNativeModule mesh_projection_module = {routes, 2, NULL, probe, run, NULL, NULL, NULL};
