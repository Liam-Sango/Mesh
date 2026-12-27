#include <mesh/adapters/fields.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Stop with a diagnostic if an application operation or reference check fails. */
#define CHECK(expr)                                                                                        \
    do {                                                                                                   \
        if (!(expr)) {                                                                                     \
            fprintf(stderr, "field workflow failed at line %d: %s\n", __LINE__, #expr);                    \
            exit(EXIT_FAILURE);                                                                            \
        }                                                                                                  \
    } while (0)

static MeshValue *import(MeshContext *ctx, const char *id, const void *data, size_t size)
{
    MeshValue *value = NULL;
    CHECK(mesh_value_import(ctx, id, data, size, &value) == MESH_OK);
    return value;
}

static void check_output_ceiling(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX / 16;
    cfg.budget.output_bytes = 1;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const uint32_t one = 1;
    const uint64_t id = 0, length = 2, start = 0;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput local[] = {unit, unit};
    const MeshCpInput schema = {MESH_DOMAIN_Q, &id, &length, 1, 1, local, 2};
    MeshValue *cp = import(ctx, "function.cp@1", &schema, sizeof schema);
    const MeshAttr window[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&start, 1}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&length, 1}},
    };
    const MeshRequest request = {"field.materialize_tile", window, 2};
    MeshPolicy policy = mesh_policy_default();
    policy.compact_only = false;
    policy.allow_dense = true;
    const MeshValue *inputs[] = {cp};
    MeshValue *untouched = cp;
    CHECK(mesh_call(ctx, &request, inputs, 1, &policy, &untouched) == MESH_BUDGET);
    CHECK(untouched == cp && mesh_context_usage(ctx).emitted_bytes == 0);
    mesh_value_release(cp);
    CHECK(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_large_field(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = 600000000;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&cfg, &ctx) == MESH_OK);

    const uint64_t ids[] = {10, 20, 30}, lengths[] = {8192, 8192, 2048};
    const uint64_t logical_cells = lengths[0] * lengths[1] * lengths[2];
    const size_t stored = (size_t)(lengths[0] + lengths[1] + lengths[2]);
    const MeshNumberInput unit = {.interval = {1, 1}};
    MeshNumberInput *factors = malloc(stored * sizeof *factors);
    CHECK(factors);
    for (size_t i = 0; i < stored; ++i)
        factors[i] = unit;
    const MeshCpInput function = {MESH_DOMAIN_INTERVAL, ids, lengths, 3, 1, factors, stored};
    MeshValue *field = import(ctx, "function.cp@1", &function, sizeof function);
    free(factors);

    const int64_t offsets[] = {0, 1};
    const MeshNumberInput taps[] = {unit, unit};
    const MeshGridKernelAxis axes[] = {
        {ids[0], lengths[0], 2, offsets, taps, unit},
        {ids[1], lengths[1], 2, offsets, taps, unit},
        {ids[2], lengths[2], 2, offsets, taps, unit},
    };
    const MeshGridKernelInput filter = {MESH_DOMAIN_INTERVAL, MESH_BOUNDARY_ZERO, 3, axes};
    MeshValue *kernel = import(ctx, "signal.separable_kernel@1", &filter, sizeof filter);
    const MeshValue *inputs[] = {kernel, field};

    MeshGraph *graph = NULL;
    MeshNodeId source[2], filtered, projected, tile;
    CHECK(mesh_graph_create(ctx, &graph) == MESH_OK);
    CHECK(mesh_graph_input(graph, 0, &source[0]) == MESH_OK);
    CHECK(mesh_graph_input(graph, 1, &source[1]) == MESH_OK);
    const MeshRequest convolution = {.operation_id = "signal.filter"};
    CHECK(mesh_graph_add(graph, &convolution, source, 2, &filtered) == MESH_OK);
    const MeshAttr selected = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ids + 2, 1}};
    const MeshRequest projection = {"field.project", &selected, 1};
    CHECK(mesh_graph_add(graph, &projection, &filtered, 1, &projected) == MESH_OK);
    const uint64_t starts[] = {0, 1}, sizes[] = {2, 2};
    const MeshAttr window[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, 2}},
    };
    const MeshRequest sampling = {"field.materialize_tile", window, 2};
    CHECK(mesh_graph_add(graph, &sampling, &projected, 1, &tile) == MESH_OK);
    CHECK(mesh_graph_set_outputs(graph, &tile, 1) == MESH_OK);

    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.compact_only = false;
    policy.allow_dense = true;
    MeshPlan *plan = NULL;
    MeshApiStatus status = mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan);
    if (status != MESH_OK)
        fprintf(stderr, "large field compile: %s (%s)\n", mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    CHECK(status == MESH_OK);
    MeshValue *result = NULL;
    status = mesh_plan_run(ctx, plan, inputs, 2, &result, 1);
    if (status != MESH_OK)
        fprintf(stderr, "large field run: %s (%s)\n", mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    CHECK(status == MESH_OK);
    /* Convolution maps each unit factor to [1,2,2,...], with depth sum 4095. */
    const MeshAccounting usage = mesh_context_usage(ctx);
    const double reference[] = {8190, 8190, 16380, 16380};
    for (uint64_t i = 0; i < 4; ++i) {
        const MeshAttr at = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        const MeshRequest get = {"vector.entry", &at, 1};
        const MeshValue *tile_input[] = {result};
        MeshValue *pixel = NULL;
        CHECK(mesh_call(ctx, &get, tile_input, 1, &policy, &pixel) == MESH_OK);
        MeshInterval enclosure;
        CHECK(mesh_value_get_interval(ctx, pixel, &enclosure) == MESH_OK);
        CHECK(enclosure.lower <= reference[i] && reference[i] <= enclosure.upper);
        CHECK(enclosure.upper - enclosure.lower < 1e-6);
        mesh_value_release(pixel);
    }
    CHECK(logical_cells * sizeof(int64_t) == (UINT64_C(1) << 40));
    CHECK(usage.peak_bytes < cfg.budget.live_bytes);
    printf("G4 logical 1 TiB field: %zu factors, %zu work, %zu peak bytes, 4 output cells.\n", stored,
           usage.charged_work, usage.peak_bytes);

    mesh_value_release(result);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(kernel);
    mesh_value_release(field);
    CHECK(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX / 16;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&cfg, &ctx) == MESH_OK);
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
    MeshValue *kernel = import(ctx, "signal.separable_kernel@1", &kernel_data, sizeof kernel_data);
    MeshValue *cp = import(ctx, "function.cp@1", &function, sizeof function);
    const MeshSeparableFieldInput field_data = {cp};
    MeshValue *field = import(ctx, "field.separable_discrete@1", &field_data, sizeof field_data);
    const MeshValue *inputs[] = {kernel, field};

    MeshGraph *graph = NULL;
    CHECK(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId input_nodes[2], filtered, projected, tile;
    CHECK(mesh_graph_input(graph, 0, &input_nodes[0]) == MESH_OK);
    CHECK(mesh_graph_input(graph, 1, &input_nodes[1]) == MESH_OK);
    const MeshRequest filter = {.operation_id = "signal.filter"};
    CHECK(mesh_graph_add(graph, &filter, input_nodes, 2, &filtered) == MESH_OK);
    const MeshAttr selected = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ids + 1, 1}};
    const MeshRequest projection = {"field.project", &selected, 1};
    CHECK(mesh_graph_add(graph, &projection, &filtered, 1, &projected) == MESH_OK);
    const uint64_t start = 0, size = 2;
    const MeshAttr window[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&start, 1}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&size, 1}},
    };
    const MeshRequest sampling = {"field.materialize_tile", window, 2};
    CHECK(mesh_graph_add(graph, &sampling, &projected, 1, &tile) == MESH_OK);

    for (size_t i = 0; i < 3; ++i) {
        MeshPolicy policy = mesh_policy_default();
        policy.compact_only = false;
        policy.allow_dense = true;
        policy.disable_fusion = i == 1;
        const MeshNodeId roots[] = {tile, projected};
        CHECK(mesh_graph_set_outputs(graph, roots, i == 2 ? 2 : 1) == MESH_OK);
        MeshPlan *plan = NULL;
        MeshApiStatus status = mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan);
        if (status != MESH_OK)
            fprintf(stderr, "field compile %zu: %s (%s)\n", i, mesh_status_string(status),
                    mesh_context_diagnostic(ctx).message);
        CHECK(status == MESH_OK);
        MeshBlob explanation = {0};
        CHECK(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
        CHECK((strstr(explanation.data, "fusion=F06") != NULL) == (i == 0));
        mesh_blob_release(ctx, &explanation);
        MeshValue *outputs[2] = {0};
        status = mesh_plan_run(ctx, plan, inputs, 2, outputs, 2);
        if (status != MESH_OK)
            fprintf(stderr, "field run %zu: %s (%s)\n", i, mesh_status_string(status),
                    mesh_context_diagnostic(ctx).message);
        CHECK(status == MESH_OK);
        MeshBlob pixels = {0};
        CHECK(mesh_value_export(ctx, outputs[0], "array/row-major-i64", NULL, 0, &pixels) == MESH_OK);
        const int64_t reference[] = {10, 30};
        CHECK(pixels.size == sizeof reference && !memcmp(pixels.data, reference, sizeof reference));
        mesh_blob_release(ctx, &pixels);
        mesh_value_release(outputs[1]);
        mesh_value_release(outputs[0]);
        mesh_plan_release(plan);
    }
    mesh_graph_release(graph);
    mesh_value_release(field);
    mesh_value_release(cp);
    mesh_value_release(kernel);
    CHECK(mesh_context_destroy(ctx) == MESH_OK);
    check_output_ceiling();
    check_large_field();
    puts("field filter, projection and bounded tile: verified");
}
