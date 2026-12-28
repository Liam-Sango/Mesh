/* S86. Forward differentiation of the reverse adjoints of an exact scalar DAG. */
#include "specialists/algebra/expression_module.h"

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S86", "S86.expression.hvp.v1", "calculus.hvp", 3,
     {MESH_KIND_EXPRESSION, MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_hvp_module, false},
};

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *request, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    const size_t n = in[0]->layout[MESH_EXPR_NODES], slots = in[0]->layout[MESH_EXPR_INPUTS];
    if (request->attr_count || in[1]->layout[MESH_VECTOR_LENGTH] != slots ||
        in[2]->layout[MESH_VECTOR_LENGTH] != slots)
        return MESH_INVALID;
    size_t width = 1;
    for (size_t i = 0; i < 3; ++i) {
        if (in[i]->info.domain != Q)
            return MESH_UNSUPPORTED;
        if (width < in[i]->info.coefficient_bits_upper)
            width = in[i]->info.coefficient_bits_upper;
    }
    size_t multiplier = in[0]->layout[MESH_EXPR_DERIVATIVE_WIDTH];
    if (multiplier < in[0]->factor_table_bits_upper)
        multiplier = in[0]->factor_table_bits_upper;
    size_t bits, ops;
    if (in[0]->exponent_upper && in[1]->info.coefficient_bits_upper <= 1) {
        /* A single power at 0 or +/-1 needs only e(e-1) and the seed. */
        if (!mesh_api_add_size(width, 130, &bits) || !mesh_api_mul_size(n, 24, &ops))
            return MESH_BUDGET;
        size_t general;
        if (mesh_api_mul_size(width, multiplier, &general) && general < bits)
            bits = general;
    } else if (!mesh_api_mul_size(width, multiplier, &bits) ||
               !mesh_api_mul_size((size_t)in[0]->axis_count_high, 4, &ops)) {
        return MESH_BUDGET;
    }
    MeshApiStatus status = mesh_vector_metadata(Q, slots, bits, out);
    if (status != MESH_OK)
        return status;
    /* Four tapes, output, and temporary scalars for two edge updates. */
    size_t work, temp, cells, heap, bytes;
    if (!mesh_api_mul_size(n, 4, &cells) || !mesh_api_mul_size(cells, sizeof(MeshNum), &bytes) ||
        !mesh_num_heap_bound(Q, bits, cells, &heap) || !mesh_api_add_size(bytes, heap, &bytes) ||
        !mesh_api_add_size(bytes, out->retained_bytes, &bytes) ||
        !mesh_num_bound(Q, bits, &work, &temp) || !mesh_api_mul_size(temp, 20, &temp) ||
        !mesh_api_add_size(temp, bytes, &temp) || !mesh_api_add_size(ops, slots, &ops) ||
        !mesh_api_add_size(ops, 8, &ops) || !mesh_api_mul_size(work, ops, &work) ||
        !mesh_api_add_size(work, bytes, &work) || !mesh_api_add_size(work, 1024, &work))
        return MESH_BUDGET;
    *bound = (MeshApiBound){work, temp};
    return MESH_OK;
}

/* Differentiate x^e without division at x=0 for nonnegative e.
 * Form e-1 in Q so the INT64_MIN case is defined. */
static MeshApiStatus power_change(MeshContext *ctx, int64_t e, const MeshNum *base,
                                  const MeshNum *dx, const MeshNum *slope, MeshNum *change)
{
    if (e == 0 || e == 1)
        return MESH_OK;
    MeshNum exponent = {0}, one = {0}, prev = {0}, power = {0}, scaled = {0}, curvature = {0};
    MeshApiStatus status = mesh_num_i64(ctx, Q, e, &exponent);
    if (status == MESH_OK)
        status = mesh_num_i64(ctx, Q, 1, &one);
    if (status == MESH_OK)
        status = mesh_num_sub(ctx, Q, &exponent, &one, &prev);
    if (status == MESH_OK && e > 1)
        status = mesh_num_pow(ctx, Q, base, (uint64_t)(e - 2), &power);
    if (status == MESH_OK)
        status = e > 1 ? mesh_num_mul(ctx, Q, &exponent, &power, &scaled)
                       : mesh_num_div(ctx, Q, slope, base, &scaled);
    if (status == MESH_OK)
        status = mesh_num_mul(ctx, Q, &scaled, &prev, &curvature);
    if (status == MESH_OK)
        status = mesh_num_mul(ctx, Q, &curvature, dx, change);
    mesh_num_clear(ctx, &curvature);
    mesh_num_clear(ctx, &scaled);
    mesh_num_clear(ctx, &power);
    mesh_num_clear(ctx, &prev);
    mesh_num_clear(ctx, &one);
    mesh_num_clear(ctx, &exponent);
    return status;
}

/* q=a/b, r=1/b, s=-q/b. Thus dr=-r db/b and ds=-(dq+s db)/b. */
static MeshApiStatus quotient_change(MeshContext *ctx, const MeshNum *b, const MeshNum *db,
                                     const MeshNum *dq, const MeshNum *slope, MeshNum *change)
{
    for (size_t j = 0; j < 2; ++j) {
        MeshNum product = {0}, ratio = {0};
        MeshApiStatus status = mesh_num_mul(ctx, Q, &slope[j], db, &product);
        if (status == MESH_OK && j)
            status = mesh_expression_accumulate(ctx, Q, &product, dq);
        if (status == MESH_OK)
            status = mesh_num_div(ctx, Q, &product, b, &ratio);
        if (status == MESH_OK)
            status = mesh_num_neg(ctx, Q, &ratio, &change[j]);
        mesh_num_clear(ctx, &ratio);
        mesh_num_clear(ctx, &product);
        if (status != MESH_OK)
            return status;
    }
    return MESH_OK;
}

static MeshApiStatus reverse(MeshContext *ctx, const Expression *code, size_t n,
                             const MeshNum *x, const MeshNum *dx, MeshNum *adj, MeshNum *dadj,
                             MeshNum *output)
{
    MeshApiStatus status = mesh_num_i64(ctx, Q, 1, &adj[code->root]);
    for (size_t i = n; status == MESH_OK && i-- > 0;) {
        const ExprNode *node = &code->nodes[i];
        if (!node->used)
            continue;
        const size_t a = node->first, b = node->second;
        if (node->op == MESH_EXPR_INPUT)
            status = mesh_expression_accumulate(ctx, Q, &output[a], &dadj[i]);
        if (!mesh_expression_has_child(node->op))
            continue;
        MeshNum slope[2] = {0}, change[2] = {0};
        status = mesh_expression_slopes(ctx, Q, node, x, i, slope, slope + 1);
        if (status == MESH_OK && node->op == MESH_EXPR_POWER)
            status = power_change(ctx, node->exponent, &x[a], &dx[a], slope, change);
        if (status == MESH_OK && node->op == MESH_EXPR_DIVIDE)
            status = quotient_change(ctx, &x[b], &dx[b], &dx[i], slope, change);
        /* A zero adjoint may still have a nonzero tangent. Process both
         * edges even when a and b denote the same node. */
        const size_t edges = mesh_expression_is_binary(node->op) ? 2 : 1;
        for (size_t j = 0; status == MESH_OK && j < edges; ++j) {
            const size_t k = j ? b : a;
            const MeshNum *ds = node->op == MESH_EXPR_MULTIPLY ? &dx[j ? a : b] : &change[j];
            status = mesh_expression_accumulate_product(ctx, Q, &adj[k], &adj[i], &slope[j]);
            if (status == MESH_OK)
                status = mesh_expression_accumulate_product(ctx, Q, &dadj[k], &dadj[i], &slope[j]);
            if (status == MESH_OK)
                status = mesh_expression_accumulate_product(ctx, Q, &dadj[k], &adj[i], ds);
        }
        for (size_t j = 0; j < 2; ++j) {
            mesh_num_clear(ctx, &slope[j]);
            mesh_num_clear(ctx, &change[j]);
        }
    }
    return status;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *request, MeshValue **out)
{
    const MeshMetadata *inputs[] = {&in[0]->meta, &in[1]->meta, &in[2]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus status = probe(route, inputs, request, &meta, &bound);
    if (status == MESH_OK)
        status = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (status == MESH_OK)
        status = mesh_api_begin_kernel(ctx, bound.work);
    if (status != MESH_OK)
        return status;
    const Expression *code = in[0]->data.native.payload;
    const size_t n = inputs[0]->layout[MESH_EXPR_NODES], slots = inputs[0]->layout[MESH_EXPR_INPUTS];
    const MeshNum *point = NULL, *direction = NULL;
    status = mesh_expression_labelled(in[1], code, &point);
    if (status == MESH_OK)
        status = mesh_expression_labelled(in[2], code, &direction);
    const size_t bytes = 4 * n * sizeof(MeshNum);
    void *storage = NULL;
#ifdef MESH_BENCH_RECOUNT
    if (status == MESH_OK && mesh_api_v2(ctx))
        mesh_recount_expected(sizeof(MeshNum[4]) * in[0]->meta.info.terms_upper);
#endif
    if (status == MESH_OK)
        status = mesh_api_charge(ctx, bytes);
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, bytes, &storage);
    if (status == MESH_OK) {
        MeshNum *x = memset(storage, 0, bytes), *dx = x + n;
        for (size_t i = 0; status == MESH_OK && i < n; ++i) {
            const ExprNode *node = &code->nodes[i];
            if (!node->used)
                continue;
            status = mesh_expression_primal(ctx, Q, node, point, x, &x[i]);
            if (status == MESH_OK)
                status = mesh_expression_propagate_forward(ctx, Q, node, x, direction, i, dx);
        }
        MeshValue *result = NULL;
        uint64_t *labels;
        MeshNum *output;
        if (status == MESH_OK)
            status = mesh_vector_new(ctx, &meta, &result, &labels, &output);
        if (status == MESH_OK && slots)
            memcpy(labels, code->labels, slots * sizeof *labels);
        if (status == MESH_OK)
            status = reverse(ctx, code, n, x, dx, x + 2 * n, x + 3 * n, output);
        if (status == MESH_OK)
            *out = result;
        else
            mesh_value_release(result);
        for (size_t i = 0; i < 4 * n; ++i)
            mesh_num_clear(ctx, &x[i]);
        mesh_api_free(ctx, storage, bytes);
    }
    mesh_api_end_kernel(ctx);
    return status;
}

const MeshNativeModule mesh_hvp_module = {
    .routes = routes, .route_count = 1, .probe = probe, .run = run,
};
