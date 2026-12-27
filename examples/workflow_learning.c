#include <mesh/adapters/learning.h>
#include <mesh/adapters/vector.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int check_gradient(void);
static int check_large_operator(void);
int main(void)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput u[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &two}}};
    const MeshNumberInput v[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &one}}};
    const MeshRidgeDesignInput model = {MESH_DOMAIN_Q, 2, 2, 1, u, v, u, {.numerator = {1, 1, &one}}};
    MeshContext *c = NULL;
    MeshValue *d = NULL, *weights = NULL, *loss = NULL;
    MeshBlob text = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshApiStatus s = mesh_context_create(&config, &c);
    if (s == MESH_OK)
        s = mesh_learning_ridge(c, &model, &d);
    if (s == MESH_OK)
        s = mesh_learning_solve(c, d, NULL, &weights);
    if (s == MESH_OK)
        s = mesh_learning_loss(c, d, weights, NULL, &loss);
    if (s == MESH_OK)
        s = mesh_value_export(c, loss, "text/canonical", NULL, 0, &text);
    /* Direct minimization of (w1+w2-1)^2*5 + w1^2+w2^2 gives 5/11. */
    int ok = s == MESH_OK && strcmp(text.data, "5/11") == 0;
    if (ok)
        printf("ridge loss = %s\n", (const char *)text.data);
    else
        fprintf(stderr, "learning failed: %s\n", mesh_status_string(s));
    mesh_blob_release(c, &text);
    mesh_value_release(loss);
    mesh_value_release(weights);
    mesh_value_release(d);
    if (c && mesh_context_destroy(c) != MESH_OK)
        ok = 0;
    return ok && check_gradient() && check_large_operator() ? EXIT_SUCCESS : EXIT_FAILURE;
}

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
    cfg.budget.work_units = SIZE_MAX;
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

static int check_rank_one(MeshContext *ctx, const MeshNumberInput *factors, size_t n, int64_t expected)
{
    const MeshLowRankInput matrix = {MESH_DOMAIN_Z, n, n, 1, factors, factors, n, n};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Z, n, NULL, factors};
    MeshValue *op = NULL, *vector = NULL, *result = NULL;
    MeshBlob entries = {0};
    MeshApiStatus s = mesh_learning_low_rank(ctx, &matrix, &op);
    if (s == MESH_OK)
        s = mesh_vector_dense(ctx, &input, &vector);
    if (s == MESH_OK)
        s = mesh_learning_apply(ctx, op, vector, NULL, &result);
    if (s == MESH_OK)
        s = mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &entries);
    int ok = s == MESH_OK && entries.size == n * sizeof(int64_t);
    const int64_t *values = entries.data;
    for (size_t i = 0; i < n && ok; ++i)
        ok = values[i] == expected;
    if (s != MESH_OK)
        fprintf(stderr, "low-rank apply: %s\n", mesh_status_string(s));
    mesh_blob_release(ctx, &entries);
    mesh_value_release(result);
    mesh_value_release(vector);
    mesh_value_release(op);
    return ok;
}

/* A 1024 by 1024 all-ones matrix is held as two rank-one factors.
 * A dense array of 64-bit elements would be 8 MiB, above this 4 MiB budget. */
static int check_large_operator(void)
{
    const size_t n = 1024;
    const uint32_t one = 1;
    MeshNumberInput *f = malloc(n * sizeof *f);
    if (!f)
        return 0;
    for (size_t i = 0; i < n; i++)
        f[i] = (MeshNumberInput){.numerator = {1, 1, &one}};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.live_bytes = 4 * 1024 * 1024;
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *c = NULL;
    MeshApiStatus s = mesh_context_create(&cfg, &c);
    /* The same U(V^T x) computation by a conventional low-rank loop. */
    int64_t conventional_dot = 0;
    for (size_t i = 0; i < n; i++)
        conventional_dot += 1 * 1;
    int64_t conventional_first = 1 * conventional_dot;
    /* A feasible dense 4 by 4 case has four equal rows and a unit input. */
    const int64_t dense_row[] = {1, 1, 1, 1}, small_input[] = {1, 1, 1, 1};
    int64_t dense_first = 0;
    for (size_t j = 0; j < 4; j++)
        dense_first += dense_row[j] * small_input[j];
    int ok = s == MESH_OK && check_rank_one(c, f, n, conventional_first) && check_rank_one(c, f, 4, dense_first);
    if (c && mesh_context_destroy(c) != MESH_OK)
        ok = 0;
    free(f);
    if (ok)
        puts(
            "1024x1024 low-rank apply: agrees with conventional low-rank loop (8 MiB dense, 4 MiB budget)");
    return ok;
}
