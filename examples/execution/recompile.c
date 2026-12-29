/* Hold on to the graph when future inputs can change shape. */
#include "../common/example.h"
#include <mesh/adapters/vector.h>

int main(void)
{
    const uint64_t axis = 4, lengths[] = {2, 3};
    const int64_t factors[] = {2, 3, 4};
    const MeshCpI64Input short_row = {&axis, lengths, 1, 1, factors, 2};
    const MeshCpI64Input long_row = {&axis, lengths + 1, 1, 1, factors, 3};
    const MeshRequest request = {.operation_id = "function.sum"};
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshValue *a = NULL, *b = NULL, *output = NULL;
    MeshNodeId input, sum;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_vector_factors(ctx, &short_row, &a));
    EX_TRY(mesh_vector_factors(ctx, &long_row, &b));
    EX_TRY(mesh_graph_create(ctx, &graph));
    EX_TRY(mesh_graph_input(graph, 0, &input));
    EX_TRY(mesh_graph_add(graph, &request, &input, 1, &sum));
    EX_TRY(mesh_graph_set_outputs(graph, &sum, 1));
    const MeshValue *args[] = {a};
    EX_TRY(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan));
    args[0] = b;
    status = mesh_plan_run(ctx, plan, args, 1, &output, 1);
    EX_CHECK(status == MESH_STALE_PLAN && !output);
    mesh_plan_release(plan);
    plan = NULL;
    EX_TRY(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan));
    EX_TRY(mesh_plan_run(ctx, plan, args, 1, &output, 1));
    MeshValueInfo info;
    EX_TRY(mesh_value_describe(output, &info));
    EX_CHECK(info.guarantee == MESH_PRECISION_EXACT);
    int64_t answer;
    EX_TRY(mesh_value_get_i64(ctx, output, &answer));
    EX_CHECK(answer == 9);
    printf("New length 3: %s result %" PRId64 "\n", info.format_id, answer);
cleanup:
    mesh_value_release(output);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(b);
    mesh_value_release(a);
    return example_finish(ctx, status);
}
