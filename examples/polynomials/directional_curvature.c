#include "../common/example.h"
#include <mesh/formats/expression.h>

int main(void)
{
    /* f(x,y)=x*y has mixed curvature: its Hessian exchanges the
     * components of a direction. */
    const MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0},
        {.op = MESH_EXPR_INPUT, .slot = 1},
        {.op = MESH_EXPR_MULTIPLY, .left = 0, .right = 1}
    };
    const MeshExpressionInput expression = {MESH_DOMAIN_Q, 2, 3, 2, NULL, nodes};
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput point_values[] = {EX_NUMBER(one), {.numerator = {-1, 1, &one}}};
    const MeshNumberInput direction_values[] = {EX_NUMBER(three), EX_NUMBER(two)};
    const MeshNumericVectorInput point_input = {MESH_DOMAIN_Q, 2, NULL, point_values};
    const MeshNumericVectorInput direction_input = {MESH_DOMAIN_Q, 2, NULL, direction_values};
    MeshContext *ctx = NULL;
    MeshValue *dag = NULL, *point = NULL, *direction = NULL, *gradient = NULL;
    MeshValue *curvature = NULL, *observation = NULL, *value = NULL, *tangent = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "expression.dag@1", &expression, sizeof expression, &dag));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &point_input, sizeof point_input, &point));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &direction_input, sizeof direction_input, &direction));
    EX_TRY(example_call(ctx, "calculus.gradient", NULL, 0, (const MeshValue *[]){dag, point}, 2, &gradient));
    EX_TRY(example_call(ctx, "calculus.hvp", NULL, 0,
                        (const MeshValue *[]){dag, point, direction}, 3, &curvature));

    /* Analytically, grad f = (-1,1) at (1,-1), and H=[[0,1],[1,0]]. */
    EX_TRY(example_expect_entry(ctx, gradient, 0, "-1"));
    EX_TRY(example_expect_entry(ctx, gradient, 1, "1"));
    EX_TRY(example_expect_entry(ctx, curvature, 0, "2"));
    EX_TRY(example_expect_entry(ctx, curvature, 1, "3"));

    /* Use H*v as a new direction for a forward-mode query on the same DAG. */
    EX_TRY(example_call(ctx, "calculus.directional_derivative", NULL, 0,
                        (const MeshValue *[]){dag, point, curvature}, 3, &observation));
    EX_TRY(mesh_tuple_get(ctx, observation, 0, &value));
    EX_TRY(mesh_tuple_get(ctx, observation, 1, &tangent));
    EX_TRY(example_expect_text(ctx, value, "-1"));
    EX_TRY(example_expect_text(ctx, tangent, "1"));
    puts("H*(3,2) = (2,3). The first derivative in that new direction is 1.");

cleanup:
    mesh_value_release(tangent);
    mesh_value_release(value);
    mesh_value_release(observation);
    mesh_value_release(curvature);
    mesh_value_release(gradient);
    mesh_value_release(direction);
    mesh_value_release(point);
    mesh_value_release(dag);
    return example_finish(ctx, status);
}
