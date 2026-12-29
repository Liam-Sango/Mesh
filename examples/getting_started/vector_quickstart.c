#include <mesh/adapters/vector.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    const uint64_t ids[] = {0, 1}, arities[] = {2, 2};
    /* One rank-one term per vector. Each axis consumes two consecutive entries. */
    const int64_t a[] = {1, 2, 3, 4}, b[] = {1, 1, 1, 1};
    const MeshCpI64Input x = {ids, arities, 2, 1, a, 4};
    const MeshCpI64Input y = {ids, arities, 2, 1, b, 4};
    MeshContext *ctx = NULL;
    MeshValue *vx = NULL, *vy = NULL, *result = NULL;
    int64_t dot = 0;
    MeshApiStatus s = mesh_context_create(NULL, &ctx);
    if (s == MESH_OK)
        s = mesh_vector_factors(ctx, &x, &vx);
    if (s == MESH_OK)
        s = mesh_vector_factors(ctx, &y, &vy);
    if (s == MESH_OK)
        s = mesh_vector_dot(ctx, vx, vy, NULL, &result);
    if (s == MESH_OK)
        s = mesh_value_get_i64(ctx, result, &dot);
    if (s == MESH_OK)
        printf("dot = %lld\n", (long long)dot);
    else
        fprintf(stderr, "Mesh: %s\n", mesh_status_string(s));
    mesh_value_release(result);
    mesh_value_release(vy);
    mesh_value_release(vx);
    if (ctx && mesh_context_destroy(ctx) != MESH_OK)
        return EXIT_FAILURE;
    /* The second vector is all ones. The two axis sums give (1+2)*(3+4). */
    return s == MESH_OK && dot == 21 ? EXIT_SUCCESS : EXIT_FAILURE;
}
