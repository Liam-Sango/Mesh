#include <mesh/adapters/learning.h>
#include <mesh/adapters/vector.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    const unsigned char *values = entries.data;
    for (size_t i = 0; i < n && ok; ++i)
        ok = !memcmp(values + i * sizeof expected, &expected, sizeof expected);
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
    cfg.budget.work_units = 600000000;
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

int main(void)
{
    return check_large_operator() ? EXIT_SUCCESS : EXIT_FAILURE;
}
