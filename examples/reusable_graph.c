#include <mesh/adapters/vector.h>
#include <stdio.h>
#include <stdlib.h>

static MeshApiStatus run_sum(MeshContext *ctx, MeshPlan *plan, const MeshValue *value, int64_t *answer)
{
    const MeshValue *args[] = {value};
    MeshValue *out = NULL;
    MeshApiStatus status = mesh_plan_run(ctx, plan, args, 1, &out, 1);
    if (status == MESH_OK)
        status = mesh_value_get_i64(ctx, out, answer);
    mesh_value_release(out);
    return status;
}

int main(void)
{
    const uint64_t ids[] = {0}, arities[] = {2};
    const int64_t factors[] = {2, 3}, replacement[] = {3, 3};
    const MeshCpI64Input input = {ids, arities, 1, 1, factors, 2};
    const MeshCpI64Input next = {ids, arities, 1, 1, replacement, 2};
    const MeshRequest request = {.operation_id = "function.sum"};
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, sum;
    int64_t first = 0, second = 0;
    MeshApiStatus s = mesh_context_create(NULL, &ctx);
    if (s == MESH_OK)
        s = mesh_vector_factors(ctx, &input, &v);
    if (s == MESH_OK)
        s = mesh_graph_create(ctx, &graph);
    if (s == MESH_OK)
        s = mesh_graph_input(graph, 0, &slot);
    if (s == MESH_OK)
        s = mesh_graph_add(graph, &request, &slot, 1, &sum);
    if (s == MESH_OK)
        s = mesh_graph_set_outputs(graph, &sum, 1);
    if (s == MESH_OK) {
        const MeshValue *args[] = {v};
        s = mesh_plan_compile(ctx, graph, args, 1, NULL, &plan);
    }
    /* Compilation copies the graph and records the input signature. */
    mesh_graph_release(graph);
    if (s == MESH_OK)
        s = run_sum(ctx, plan, v, &first);
    mesh_value_release(v);
    v = NULL;

    /* Keep the same axes, rank and coefficient width for the second run. */
    if (s == MESH_OK)
        s = mesh_vector_factors(ctx, &next, &v);
    if (s == MESH_OK)
        s = run_sum(ctx, plan, v, &second);
    if (s == MESH_OK)
        printf("sums = %lld, %lld\n", (long long)first, (long long)second);
    else
        fprintf(stderr, "Mesh: %s\n", mesh_status_string(s));
    mesh_plan_release(plan);
    mesh_value_release(v);
    if (ctx && mesh_context_destroy(ctx) != MESH_OK)
        return EXIT_FAILURE;
    return s == MESH_OK && first == 5 && second == 6 ? EXIT_SUCCESS : EXIT_FAILURE;
}
