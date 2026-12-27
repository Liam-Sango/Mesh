/* S45 — forward automatic differentiation. */
/* Propagate a point and tangent through a scalar expression with arithmetic and signed integer
 * powers. Operands must precede their uses. A divisor or a base raised to a negative power
 * must exclude zero. */
/* Evaluate each active node once. Arithmetic nodes take constant scalar work and power nodes take
 * logarithmic work in the exponent magnitude. */

#include "specialists/algebra/expression_module.h"

/* The forward sweep evaluates each node’s value immediately before its tangent.
 * Each child contributes its directional derivative times the local slope. */
MeshApiStatus mesh_expression_propagate_forward(MeshContext *ctx, MeshDomain d, const ExprNode *node,
                                                const MeshNum *values, const MeshNum *direction, size_t i,
                                                MeshNum *tangents)
{
    if (node->op == MESH_EXPR_INPUT)
        return mesh_num_copy(ctx, &direction[node->first], &tangents[i]);
    if (!mesh_expression_has_child(node->op))
        return MESH_OK;
    MeshNum a = {0}, b = {0};
    MeshApiStatus status = mesh_expression_slopes(ctx, d, node, values, i, &a, &b);
    if (status == MESH_OK)
        status = mesh_num_mul(ctx, d, &a, &tangents[node->first], &tangents[i]);
    if (status == MESH_OK && mesh_expression_is_binary(node->op))
        status = mesh_expression_accumulate_product(ctx, d, &tangents[i], &b, &tangents[node->second]);
    mesh_num_clear(ctx, &a);
    mesh_num_clear(ctx, &b);
    return status;
}

MeshApiStatus mesh_expression_make_dual(MeshContext *ctx, MeshDomain d, const MeshNum *value,
                                        const MeshNum *tangent, MeshValue **out)
{
    MeshValue *parts[2] = {0};
    MeshApiStatus status = mesh_native_number(ctx, d, value, &parts[0]);
    if (status == MESH_OK)
        status = mesh_native_number(ctx, d, tangent, &parts[1]);
    if (status == MESH_OK)
        status = mesh_native_tuple(ctx, parts, 2, out);
    if (status == MESH_OK) {
        (*out)->meta.info.domain = d;
        (*out)->meta.info.guarantee = parts[0]->meta.info.guarantee;
    }
    mesh_value_release(parts[0]);
    mesh_value_release(parts[1]);
    return status;
}
