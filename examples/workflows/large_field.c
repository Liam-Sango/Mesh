#include "../common/example.h"
#include <mesh/adapters/fields.h>

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = 600000000;
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *field = NULL, *kernel = NULL, *pixel = NULL, *result = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNumberInput *factors = NULL;
    EX_TRY(mesh_context_create(&cfg, &ctx));

    const uint64_t ids[] = {10, 20, 30}, lengths[] = {8192, 8192, 2048};
    const uint64_t logical_cells = lengths[0] * lengths[1] * lengths[2];
    const size_t stored = (size_t)(lengths[0] + lengths[1] + lengths[2]);
    const MeshNumberInput unit = {.interval = {1, 1}};
    factors = malloc(stored * sizeof *factors);
    EX_CHECK(factors);
    for (size_t i = 0; i < stored; ++i)
        factors[i] = unit;
    const MeshCpInput function = {MESH_DOMAIN_INTERVAL, ids, lengths, 3, 1, factors, stored};
    EX_TRY(mesh_value_import(ctx, "function.cp@1", &function, sizeof function, &field));
    free(factors);
    factors = NULL;

    const int64_t offsets[] = {0, 1};
    const MeshNumberInput taps[] = {unit, unit};
    const MeshGridKernelAxis axes[] = {
        {ids[0], lengths[0], 2, offsets, taps, unit},
        {ids[1], lengths[1], 2, offsets, taps, unit},
        {ids[2], lengths[2], 2, offsets, taps, unit},
    };
    const MeshGridKernelInput filter = {MESH_DOMAIN_INTERVAL, MESH_BOUNDARY_ZERO, 3, axes};
    EX_TRY(mesh_value_import(ctx, "signal.separable_kernel@1", &filter, sizeof filter, &kernel));
    const MeshValue *inputs[] = {kernel, field};

    MeshNodeId source[2], filtered, projected, tile;
    EX_TRY(mesh_graph_create(ctx, &graph));
    EX_TRY(mesh_graph_input(graph, 0, &source[0]));
    EX_TRY(mesh_graph_input(graph, 1, &source[1]));
    const MeshRequest convolution = {.operation_id = "signal.filter"};
    EX_TRY(mesh_graph_add(graph, &convolution, source, 2, &filtered));
    const MeshAttr selected = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ids + 2, 1}};
    const MeshRequest projection = {"field.project", &selected, 1};
    EX_TRY(mesh_graph_add(graph, &projection, &filtered, 1, &projected));
    const uint64_t starts[] = {0, 1}, sizes[] = {2, 2};
    const MeshAttr window[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, 2}},
    };
    const MeshRequest sampling = {"field.materialize_tile", window, 2};
    EX_TRY(mesh_graph_add(graph, &sampling, &projected, 1, &tile));
    EX_TRY(mesh_graph_set_outputs(graph, &tile, 1));

    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.compact_only = false;
    policy.allow_dense = true;
    EX_TRY(mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan));
    EX_TRY(mesh_plan_run(ctx, plan, inputs, 2, &result, 1));
    /* Convolution maps each unit factor to [1,2,2,...], with depth sum 4095. */
    const MeshAccounting usage = mesh_context_usage(ctx);
    const double reference[] = {8190, 8190, 16380, 16380};
    for (uint64_t i = 0; i < 4; ++i) {
        const MeshAttr at = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        const MeshRequest get = {"vector.entry", &at, 1};
        const MeshValue *tile_input[] = {result};
        EX_TRY(mesh_call(ctx, &get, tile_input, 1, &policy, &pixel));
        MeshInterval enclosure;
        EX_TRY(mesh_value_get_interval(ctx, pixel, &enclosure));
        EX_CHECK(enclosure.lower <= reference[i] && reference[i] <= enclosure.upper);
        EX_CHECK(enclosure.upper - enclosure.lower < 1e-6);
        mesh_value_release(pixel);
        pixel = NULL;
    }
    EX_CHECK(logical_cells * sizeof(int64_t) == (UINT64_C(1) << 40));
    EX_CHECK(usage.peak_bytes < cfg.budget.live_bytes);
    printf("Logical 1 TiB field: %zu coefficients, %zu work, %zu peak bytes, 4 output cells.\n", stored,
           usage.charged_work, usage.peak_bytes);

cleanup:
    free(factors);
    mesh_value_release(pixel);
    mesh_value_release(result);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(kernel);
    mesh_value_release(field);
    return example_finish(ctx, status);
}
