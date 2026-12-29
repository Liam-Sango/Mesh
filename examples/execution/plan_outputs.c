#include "../common/example.h"
#include <mesh/adapters/fields.h>

static bool has_fusion(const MeshBlob *explanation)
{
    const char marker[] = "fusion=F06";
    const size_t length = sizeof marker - 1;
    const char *text = explanation->data;
    for (size_t i = 0; explanation->size - i >= length; ++i)
        if (!memcmp(text + i, marker, length))
            return true;
    return false;
}

/* Exposing the intermediate prevents the projection and tile from fusing. */
static MeshApiStatus check_plan(MeshContext *ctx, MeshGraph *graph, const MeshValue *const *inputs,
                                const MeshPolicy *policy, size_t output_count)
{
    MeshPlan *plan = NULL;
    MeshValue *entry = NULL;
    MeshValue *outputs[2] = {NULL, NULL};
    MeshBlob explanation = {0}, pixels = {0};
    MeshApiStatus status;
    EX_TRY(mesh_plan_compile(ctx, graph, inputs, 2, policy, &plan));
    EX_TRY(mesh_plan_explain(ctx, plan, &explanation));
    EX_CHECK(has_fusion(&explanation) == (!policy->disable_fusion && output_count == 1));
    EX_TRY(mesh_plan_run(ctx, plan, inputs, 2, outputs, output_count));
    EX_TRY(mesh_value_export(ctx, outputs[0], "array/row-major-i64", NULL, 0, &pixels));
    /* [1,3] times the sum of [3,7] after filtering with zero padding. */
    const int64_t reference[] = {10, 30};
    EX_CHECK(pixels.size == sizeof reference && !memcmp(pixels.data, reference, sizeof reference));
    if (output_count == 2) {
        /* The planner may choose a tensor train or CP representation.
         * Evaluate the two positions without assuming a storage layout. */
        for (uint64_t index = 0; index < 2; ++index) {
            const MeshAttr point = {.key = "indices", .kind = MESH_ATTR_U64_LIST,
                                    .as.u64_list = {&index, 1}};
            EX_TRY(example_call(ctx, "function.evaluate", &point, 1,
                                (const MeshValue *[]){outputs[1]}, 1, &entry));
            EX_TRY(example_expect_text(ctx, entry, index ? "30" : "10"));
            mesh_value_release(entry);
            entry = NULL;
        }
    }
cleanup:
    mesh_value_release(entry);
    mesh_blob_release(ctx, &pixels);
    mesh_blob_release(ctx, &explanation);
    mesh_value_release(outputs[1]);
    mesh_value_release(outputs[0]);
    mesh_plan_release(plan);
    return status;
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = 600000000;
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshGraph *graph = NULL;
    MeshValue *kernel = NULL, *cp = NULL, *field = NULL;
    EX_TRY(mesh_context_create(&cfg, &ctx));
    const uint64_t ids[] = {10, 20}, arities[] = {2, 2};
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput a = {.numerator = {1, 1, &one}}, b = {.numerator = {1, 1, &two}},
                          c = {.numerator = {1, 1, &three}}, d = {.numerator = {1, 1, &four}};
    const MeshNumberInput factors[] = {a, b, c, d}, taps[] = {a, a};
    const int64_t offsets[] = {0, 1};
    const MeshGridKernelAxis axes[] = {
        {ids[0], 2, 2, offsets, taps, a},
        {ids[1], 2, 2, offsets, taps, a},
    };
    const MeshGridKernelInput kernel_data = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, axes};
    const MeshCpInput function = {MESH_DOMAIN_Q, ids, arities, 2, 1, factors, 4};
    EX_TRY(mesh_value_import(ctx, "signal.separable_kernel@1", &kernel_data, sizeof kernel_data, &kernel));
    EX_TRY(mesh_value_import(ctx, "function.cp@1", &function, sizeof function, &cp));
    const MeshSeparableFieldInput field_data = {cp};
    EX_TRY(mesh_value_import(ctx, "field.separable_discrete@1", &field_data, sizeof field_data, &field));
    const MeshValue *inputs[] = {kernel, field};

    EX_TRY(mesh_graph_create(ctx, &graph));
    MeshNodeId input_nodes[2], filtered, projected, tile;
    EX_TRY(mesh_graph_input(graph, 0, &input_nodes[0]));
    EX_TRY(mesh_graph_input(graph, 1, &input_nodes[1]));
    const MeshRequest filter = {.operation_id = "signal.filter"};
    EX_TRY(mesh_graph_add(graph, &filter, input_nodes, 2, &filtered));
    const MeshAttr selected = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ids + 1, 1}};
    const MeshRequest projection = {"field.project", &selected, 1};
    EX_TRY(mesh_graph_add(graph, &projection, &filtered, 1, &projected));
    const uint64_t start = 0, size = 2;
    const MeshAttr window[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&start, 1}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&size, 1}},
    };
    const MeshRequest sampling = {"field.materialize_tile", window, 2};
    EX_TRY(mesh_graph_add(graph, &sampling, &projected, 1, &tile));

    for (size_t i = 0; i < 3; ++i) {
        MeshPolicy policy = mesh_policy_default();
        policy.compact_only = false;
        policy.allow_dense = true;
        policy.disable_fusion = i == 1;
        const MeshNodeId roots[] = {tile, projected};
        const size_t output_count = i == 2 ? 2 : 1;
        EX_TRY(mesh_graph_set_outputs(graph, roots, output_count));
        EX_TRY(check_plan(ctx, graph, inputs, &policy, output_count));
    }
    puts("Fused, unfused and two-output plans produced the same tile.");
cleanup:
    mesh_graph_release(graph);
    mesh_value_release(field);
    mesh_value_release(cp);
    mesh_value_release(kernel);
    return example_finish(ctx, status);
}
