/* S46 — reverse automatic differentiation. */
/* Accumulate adjoints backward from one scalar output to form the gradient or a scaled gradient.
 * Use matching input labels and a scalar seed for the vector-Jacobian product. Divisors and
 * negative-power bases must exclude zero. */
/* Storage scales with nodes plus inputs. Reverse propagation visits active uses and accumulates
 * contributions, including repeated uses of one slot. */

#include "specialists/algebra/expression_module.h"

MeshApiStatus mesh_expression_propagate_reverse(MeshContext *ctx, MeshDomain d, const Expression *code,
                                                size_t n, const MeshNum *values, const MeshNum *seed,
                                                MeshNum *adjoints, MeshNum *gradient)
{
    MeshApiStatus status = seed ? mesh_num_copy(ctx, seed, &adjoints[code->root])
                                : mesh_num_i64(ctx, d, 1, &adjoints[code->root]);
    /* Node indices increase along dependencies. Walking backwards accumulates every parent
     * contribution before a shared child propagates its adjoint. */
    for (size_t i = n; status == MESH_OK && i-- > 0;) {
        const ExprNode *node = &code->nodes[i];
        if (!node->used || mesh_num_is_zero(d, &adjoints[i]))
            continue;
        if (node->op == MESH_EXPR_INPUT) {
            status = mesh_expression_accumulate(ctx, d, &gradient[node->first], &adjoints[i]);
        } else if (mesh_expression_has_child(node->op)) {
            MeshNum a = {0}, b = {0};
            status = mesh_expression_slopes(ctx, d, node, values, i, &a, &b);
            if (status == MESH_OK)
                status = mesh_expression_accumulate_product(ctx, d, &adjoints[node->first], &a, &adjoints[i]);
            if (status == MESH_OK && mesh_expression_is_binary(node->op))
                status =
                    mesh_expression_accumulate_product(ctx, d, &adjoints[node->second], &b, &adjoints[i]);
            mesh_num_clear(ctx, &a);
            mesh_num_clear(ctx, &b);
        }
    }
    return status;
}
