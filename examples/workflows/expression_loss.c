#include <mesh/adapters/learning.h>
#include <mesh/adapters/vector.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A tiny squared-error model: (w0*w1 + w0*w0 - 12)^2.
 * At (2,3), forward=10, loss=4 and gradient=(-28,-8). */
static int check_gradient(void)
{
    const uint32_t two = 2, three = 3, twelve = 12;
    const MeshNumberInput x[] = {{.numerator = {1, 1, &two}}, {.numerator = {1, 1, &three}}};
    const MeshNumericVectorInput point = {MESH_DOMAIN_Q, 2, NULL, x};
    const MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0},
        {.op = MESH_EXPR_INPUT, .slot = 1},
        {.op = MESH_EXPR_MULTIPLY, .left = 0, .right = 1},
        {.op = MESH_EXPR_POWER, .left = 0, .exponent = 2},
        {.op = MESH_EXPR_ADD, .left = 2, .right = 3},
        {.op = MESH_EXPR_CONSTANT, .constant = {.numerator = {1, 1, &twelve}}},
        {.op = MESH_EXPR_SUBTRACT, .left = 4, .right = 5},
        {.op = MESH_EXPR_POWER, .left = 6, .exponent = 2}};
    MeshExpressionInput expr = {MESH_DOMAIN_Q, 2, 8, 4, NULL, nodes};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = 600000000;
    MeshContext *c = NULL;
    MeshValue *p = NULL, *v = NULL, *forward = NULL, *loss = NULL, *grad = NULL;
    MeshBlob entries = {0};
    MeshApiStatus s = mesh_context_create(&cfg, &c);
    int64_t z = 0;
    int ok = 1;
    if (s == MESH_OK)
        s = mesh_learning_expression(c, &expr, &p);
    if (s == MESH_OK)
        s = mesh_vector_dense(c, &point, &v);
    if (s == MESH_OK)
        s = mesh_learning_evaluate(c, p, v, NULL, &forward);
    if (s == MESH_OK)
        s = mesh_value_get_i64(c, forward, &z);
    if (s == MESH_OK && z != 10)
        ok = 0;
    mesh_value_release(p);
    p = NULL;
    expr.root = 7;
    if (s == MESH_OK)
        s = mesh_learning_expression(c, &expr, &p);
    if (s == MESH_OK)
        s = mesh_learning_evaluate(c, p, v, NULL, &loss);
    if (s == MESH_OK)
        s = mesh_value_get_i64(c, loss, &z);
    if (s == MESH_OK && z != 4)
        ok = 0;
    if (s == MESH_OK)
        s = mesh_learning_gradient(c, p, v, NULL, &grad);
    if (s == MESH_OK)
        s = mesh_value_export(c, grad, "array/row-major-i64", NULL, 0, &entries);
    const int64_t expected[] = {-28, -8};
    if (s == MESH_OK && (entries.size != sizeof expected || memcmp(entries.data, expected, sizeof expected)))
        ok = 0;
    if (s != MESH_OK)
        fprintf(stderr, "gradient: %s\n", mesh_status_string(s));
    mesh_blob_release(c, &entries);
    mesh_value_release(grad);
    mesh_value_release(loss);
    mesh_value_release(forward);
    mesh_value_release(v);
    mesh_value_release(p);
    if (c && mesh_context_destroy(c) != MESH_OK)
        ok = 0;
    if (s == MESH_OK && ok)
        puts("forward 10, loss 4, gradient (-28, -8): verified");
    return s == MESH_OK && ok;
}

int main(void)
{
    return check_gradient() ? EXIT_SUCCESS : EXIT_FAILURE;
}
