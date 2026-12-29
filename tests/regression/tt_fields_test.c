#include <mesh/formats/separated.h>
#include <mesh/formats/tensor.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include "../harness/plan_work.h"
#include <string.h>

static MeshValue *call(MeshContext *ctx, const MeshRequest *request, const MeshValue *input)
{
    const MeshValue *args[] = {input};
    MeshValue *out = NULL;
    const MeshApiStatus s = mesh_call(ctx, request, args, 1, NULL, &out);
    if (s != MESH_OK)
        fprintf(stderr, "%s: %s (%s)\n", request->operation_id, mesh_status_string(s),
                mesh_context_diagnostic(ctx).message);
    assert(s == MESH_OK);
    return out;
}

static void check(MeshContext *ctx, const MeshValue *value, const int64_t *expected, size_t count)
{
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, value, "array/row-major-i64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == count * sizeof *expected && !memcmp(blob.data, expected, blob.size));
    mesh_blob_release(ctx, &blob);
}

typedef struct {
    MeshApiStatus status;
    size_t advertised_cap, run_work;
} FieldWorkTrial;

static FieldWorkTrial cp_plan_work(const MeshRequest *request, size_t cap)
{
    const uint64_t axes[] = {3, 17}, shape[] = {2, 2};
    const int64_t factors[] = {1, 2, 3, 4};
    const MeshCpI64Input input = {axes, shape, 2, 1, factors, 4};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap;
    /* Isolate the selected CP route from a budget-dependent conversion. */
    config.budget.max_conversion_depth = 0;
    MeshContext *ctx = NULL;
    MeshValue *cp = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, root;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &cp) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, request, &slot, 1, &root) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
    const MeshValue *in[] = {cp};
    FieldWorkTrial trial = {.status = mesh_plan_compile(ctx, graph, in, 1, NULL, &plan)};
    if (trial.status == MESH_OK) {
        if (cap == SIZE_MAX) {
            const MeshAccounting compiled = mesh_context_usage(ctx);
            MeshBlob explain = {0};
            assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
            assert(((const char *)explain.data)[explain.size] == '\0');
            const char *text = strstr(explain.data, "work_upper=");
            size_t advertised = 0;
            assert(mesh_test_read_work_upper(text, &advertised));
            trial.advertised_cap = compiled.charged_work + advertised;
            mesh_blob_release(ctx, &explain);
        }
        MeshValue *result = cp;
        const MeshAccounting before = mesh_context_usage(ctx);
        trial.status = mesh_plan_run(ctx, plan, in, 1, &result, 1);
        const MeshAccounting after = mesh_context_usage(ctx);
        trial.run_work = after.charged_work - before.charged_work;
        if (trial.status == MESH_OK) {
            if (cap == SIZE_MAX && strcmp(request->operation_id, "field.project")) {
                int64_t expected = 8;
                if (!strcmp(request->operation_id, "field.materialize_projected_tile")) expected = 12;
                check(ctx, result, &expected, 1);
            }
            mesh_value_release(result);
        } else {
            assert(result == cp && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        }
    } else {
        assert(trial.status == MESH_BUDGET && plan == NULL);
    }
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(cp);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return trial;
}

static void check_cp_advertised_work(void)
{
    const uint64_t axis = 3, start[] = {1, 1}, size[] = {1, 1};
    uint64_t point[] = {1, 1};
    const MeshAttr project = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&axis, 1}};
    const MeshAttr tile[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {start, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {size, 2}},
    };
    const MeshAttr projected[] = {
        project,
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {start, 1}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {size, 1}},
    };
    const MeshAttr sample[] = {
        {.key = "points", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}},
        {.key = "count", .kind = MESH_ATTR_U64, .as.u64 = 1},
    };
    const MeshRequest requests[] = {
        {"field.project", &project, 1}, {"field.materialize_tile", tile, 2},
        {"field.materialize_projected_tile", projected, 3}, {"field.sample_points", sample, 2},
    };
    for (size_t i = 0; i < sizeof requests / sizeof *requests; ++i) {
        const FieldWorkTrial unconstrained = cp_plan_work(&requests[i], SIZE_MAX);
        assert(unconstrained.status == MESH_OK && unconstrained.advertised_cap > 1);
        const FieldWorkTrial exact = cp_plan_work(&requests[i], unconstrained.advertised_cap);
        assert(exact.status == MESH_OK && exact.run_work == unconstrained.run_work);
        const FieldWorkTrial too_little = cp_plan_work(&requests[i], unconstrained.advertised_cap - 1);
        assert(too_little.status == MESH_BUDGET);
        if (i == 3) {
            point[1] = 2;
            const FieldWorkTrial invalid_admitted = cp_plan_work(&requests[i], unconstrained.advertised_cap);
            const FieldWorkTrial invalid_unadmitted = cp_plan_work(&requests[i], unconstrained.advertised_cap - 1);
            assert(invalid_admitted.status == MESH_RANGE && invalid_unadmitted.status == MESH_BUDGET &&
                   invalid_unadmitted.run_work == too_little.run_work);
        }
    }
}

static void dense_middle_projection(const int64_t cores[16], int64_t projected[4])
{
    int64_t dense[2][2][2] = {0};
    for (size_t x = 0; x < 2; ++x)
        for (size_t y = 0; y < 2; ++y)
            for (size_t z = 0; z < 2; ++z)
                for (size_t r = 0; r < 2; ++r)
                    for (size_t s = 0; s < 2; ++s)
                        dense[x][y][z] += cores[2 * x + r] * cores[4 + 4 * r + 2 * y + s] * cores[12 + 2 * s + z];
    for (size_t x = 0; x < 2; ++x)
        for (size_t z = 0; z < 2; ++z) projected[2 * x + z] = dense[x][0][z] + dense[x][1][z];
}

static void check_empty_projection(void)
{
    const uint64_t axes[] = {30, 9}, dims[] = {2, 2}, ranks[] = {1, 6, 1};
    const uint32_t one = 1, two = 2;
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    MeshNumberInput factors[24];
    for (size_t i = 0; i < 24; ++i) factors[i] = half;
    const MeshTtInput data = {MESH_DOMAIN_Q, axes, dims, ranks, 2, factors, 24};
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.tt@1", &data, sizeof data, &value) == MESH_OK);
    const MeshValue *in[] = {value};
    const MeshAttr coordinates = {.key = "axes", .kind = MESH_ATTR_U64_LIST};
    const MeshRequest project = {"field.project", &coordinates, 1};
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, "S49.field.tt.project.v1", &project, in, 1, NULL, &result) == MESH_OK);
    assert(result == value);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_INVALID);
    mesh_value_release(result);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S49.field.tt.project.v1 inputs=4 domain=4 case=empty-axis-projection-identity checks=1");
}

static void check_projected_rank(void)
{
    const uint64_t labels[] = {36, 11, 27}, arities[] = {2, 2, 3}, ranks[] = {1, 4, 2, 1};
    const uint64_t small_ranks[] = {1, 2, 1};
    int64_t cores[30];
    MeshNumberInput values[30], unit_values[10] = {0};
    for (size_t i = 0; i < 30; ++i) {
        cores[i] = (int64_t)(i % 7) - 3;
        values[i] = (MeshNumberInput){.interval = {(double)cores[i], (double)cores[i]}};
    }
    const MeshNumberInput one = {.interval = {1, 1}};
    unit_values[0] = unit_values[2] = unit_values[4] = unit_values[5] = unit_values[6] = one;
    const MeshTtInput input = {MESH_DOMAIN_INTERVAL, labels, arities, ranks, 3, values, 30};
    const MeshTtInput ones = {MESH_DOMAIN_INTERVAL, labels + 1, arities + 1, small_ranks, 2, unit_values, 10};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.max_rank = 4;
    MeshContext *ctx = NULL;
    MeshValue *source = NULL, *unit = NULL, *projected = NULL, *product = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &source) == MESH_OK);
    assert(mesh_value_import(ctx, "function.tt@1", &ones, sizeof ones, &unit) == MESH_OK);
    const MeshAttr axis = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {labels, 1}};
    const MeshRequest project = {"field.project", &axis, 1};
    const MeshValue *in[] = {source};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_call_specialist(ctx, "S49.field.tt.project.v1", &project, in, 1, &policy, &projected) == MESH_OK);
    const MeshValue *pair[] = {projected, unit};
    const MeshRequest multiply = {.operation_id = "function.multiply"};
    assert(mesh_call_specialist(ctx, "S18.tt.multiply.v1", &multiply, pair, 2, &policy, &product) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(projected, &info) == MESH_OK && info.rank_upper == 2);
    assert(mesh_value_describe(product, &info) == MESH_OK && info.rank_upper == 4);
    for (uint64_t y = 0; y < 2; ++y)
        for (uint64_t z = 0; z < 3; ++z) {
            int64_t expected = 0;
            for (size_t x = 0; x < 2; ++x)
                for (size_t a = 0; a < 4; ++a)
                    for (size_t b = 0; b < 2; ++b)
                        expected += cores[4*x+a] * cores[8+4*a+2*y+b] * cores[24+3*b+z];
            const uint64_t point[] = {y, z};
            const MeshAttr where = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
            const MeshRequest eval = {"function.evaluate", &where, 1};
            const MeshValue *product_inputs[] = {product};
            MeshValue *scalar = NULL;
            MeshInterval actual;
            assert(mesh_call_specialist(ctx, "S18.tt.evaluate.v1", &eval, product_inputs, 1, &policy, &scalar) == MESH_OK);
            assert(mesh_value_get_interval(ctx, scalar, &actual) == MESH_OK && actual.lower <= expected && actual.upper >= expected);
            mesh_value_release(scalar);
        }
    mesh_value_release(product);
    mesh_value_release(projected);
    mesh_value_release(unit);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_tile_tolerance(void)
{
    const uint64_t axis_ids[] = {5, 7}, arities[] = {2, 2}, ranks[] = {1, 1, 1};
    const MeshNumberInput cells[] = {
        {.interval = {1, 2}}, {.interval = {2, 3}}, {.interval = {3, 4}}, {.interval = {5, 6}},
    };
    const MeshTtInput tensor = {MESH_DOMAIN_INTERVAL, axis_ids, arities, ranks, 2, cells, 4};
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.tt@1", &tensor, sizeof tensor, &value) == MESH_OK);
    MeshGraph *graph = NULL;
    MeshNodeId input, projected, output;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input) == MESH_OK);
    const MeshAttr axes = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axis_ids + 1, 1}};
    const MeshRequest project = {"field.project", &axes, 1};
    assert(mesh_graph_add(graph, &project, &input, 1, &projected) == MESH_OK);
    const uint64_t zero = 0, one = 1;
    const MeshAttr region[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&zero, 1}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&one, 1}},
    };
    const MeshRequest tile = {"field.materialize_tile", region, 2};
    assert(mesh_graph_add(graph, &tile, &projected, 1, &output) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
    const MeshValue *in[] = {value};
    for (size_t mode = 0; mode < 3; ++mode) {
        MeshPolicy policy = mesh_policy_default();
        policy.precision = MESH_PRECISION_ENCLOSED;
        policy.compact_only = false;
        policy.allow_dense = true;
        policy.disable_fusion = mode == 2;
        policy.use_abs_tolerance = true;
        policy.abs_tolerance = mode == 0 ? 16 : 1;
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, in, 1, &policy, &plan) == MESH_OK);
        MeshBlob explain = {0};
        assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
        assert(strstr(explain.data, "operation=field.project ") && !strstr(explain.data, "fusion=F06"));
        assert(strstr(explain.data, "fusion_candidate=F06 "));
        assert(strstr(explain.data, mode == 2 ? "reason=disabled_by_policy\n" : "reason=input_guard\n"));
        mesh_blob_release(ctx, &explain);
        MeshValue *pixel = value;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = mesh_plan_run(ctx, plan, in, 1, &pixel, 1);
        if (mode == 0) {
            assert(status == MESH_OK);
            const MeshAttr at = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 0};
            const MeshRequest entry = {"vector.entry", &at, 1};
            const MeshValue *vector[] = {pixel};
            MeshValue *scalar = NULL;
            assert(mesh_call(ctx, &entry, vector, 1, &policy, &scalar) == MESH_OK);
            MeshInterval interval;
            assert(mesh_value_get_interval(ctx, scalar, &interval) == MESH_OK);
            /* The selected product [1,2] * ([3,4] + [5,6]) has extrema 8 and 20. */
            assert(interval.lower <= 8 && interval.upper >= 20 && interval.upper - interval.lower <= 16);
            mesh_value_release(scalar);
            mesh_value_release(pixel);
        } else {
            assert(status == MESH_GUARANTEE && pixel == value);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
        }
        mesh_plan_release(plan);
    }
    MeshPolicy ieee = mesh_policy_default();
    ieee.precision = MESH_PRECISION_IEEE64;
    ieee.compact_only = false;
    ieee.allow_dense = true;
    MeshPlan *untouched = NULL;
    assert(mesh_plan_compile(ctx, graph, in, 1, &ieee, &untouched) == MESH_GUARANTEE && untouched == NULL);
    mesh_graph_release(graph);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void)
{
    check_cp_advertised_work();
    check_empty_projection();
    check_projected_rank();
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 16;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint64_t labels[] = {10, 11, 12}, arities[] = {2, 2, 2}, ranks[] = {1, 2, 2, 1};
    const int64_t cores[] = {
        1, 0, 0, 1, 1, 0, 2, 0, 0, 3, 0, 4, 1, 2, 3, 4,
    };
    const MeshTtI64Input input = {labels, arities, ranks, 3, cores, 16};
    MeshValue *tensor = NULL;
    assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &tensor) == MESH_OK);

    const uint64_t points[] = {0, 0, 1, 1, 1, 0};
    const MeshAttr query[] = {
        {.key = "points", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {points, 6}},
        {.key = "count", .kind = MESH_ATTR_U64, .as.u64 = 2},
    };
    const MeshRequest sampling = {"field.sample_points", query, 2};
    MeshValue *samples = call(ctx, &sampling, tensor);
    const int64_t values[] = {2, 12};
    check(ctx, samples, values, 2);
    mesh_value_release(samples);

    const MeshAttr reduce_y = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {labels + 1, 1}};
    const uint64_t starts[] = {0, 0}, sizes[] = {2, 2};
    const MeshAttr region[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, 2}},
    };
    const MeshRequest projection = {"field.project", &reduce_y, 1};
    const MeshRequest tile = {"field.materialize_tile", region, 2};
    const MeshAttr combined[] = {reduce_y, region[0], region[1]};
    const MeshRequest direct = {"field.materialize_projected_tile", combined, 3};
    int64_t middle_projection[4];
    dense_middle_projection(cores, middle_projection);
    MeshValue *projected = call(ctx, &projection, tensor);
    MeshValue *block = call(ctx, &tile, projected);
    check(ctx, block, middle_projection, 4);
    mesh_value_release(block);
    mesh_value_release(projected);
    block = call(ctx, &direct, tensor);
    check(ctx, block, middle_projection, 4);
    mesh_value_release(block);

    MeshGraph *graph = NULL;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId source, pruned, window;
    assert(mesh_graph_input(graph, 0, &source) == MESH_OK);
    assert(mesh_graph_add(graph, &projection, &source, 1, &pruned) == MESH_OK);
    const uint64_t window_starts[] = {0, 1}, window_sizes[] = {2, 1};
    const MeshAttr partial[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {window_starts, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {window_sizes, 2}},
    };
    const MeshRequest partial_tile = {"field.materialize_tile", partial, 2};
    const int64_t expected_tile[] = {middle_projection[1], middle_projection[3]};
    assert(mesh_graph_add(graph, &partial_tile, &pruned, 1, &window) == MESH_OK);
    const MeshValue *args[] = {tensor};
    for (size_t i = 0; i < 3; ++i) {
        const MeshNodeId roots[] = {window, pruned};
        const size_t count = i == 2 ? 2 : 1;
        assert(mesh_graph_set_outputs(graph, roots, count) == MESH_OK);
        MeshPolicy policy = mesh_policy_default();
        policy.disable_fusion = i == 1;
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, args, 1, &policy, &plan) == MESH_OK);
        MeshBlob explanation = {0};
        assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
        assert(strstr(explanation.data, "fallback=none"));
        assert((strstr(explanation.data, "fusion=F06") != NULL) == (i == 0));
        assert((strstr(explanation.data, "operation=field.project ") != NULL) == (i != 0));
        if (i) {
            assert(strstr(explanation.data, "fusion_candidate=F06 "));
            assert(strstr(explanation.data, i == 1 ? "reason=disabled_by_policy\n" : "reason=intermediate_observed\n"));
        } else assert(!strstr(explanation.data, "fusion_candidate="));
        mesh_blob_release(ctx, &explanation);
        MeshValue *results[2] = {0};
        assert(mesh_plan_run(ctx, plan, args, 1, results, count) == MESH_OK);
        check(ctx, results[0], expected_tile, 2);
        if (count == 2) {
            MeshAxisGroup axis;
            assert(mesh_value_axis_group(results[1], "domain", 0, &axis) == MESH_OK && axis.id_base == labels[0]);
            assert(mesh_value_axis_group(results[1], "domain", 1, &axis) == MESH_OK && axis.id_base == labels[2]);
            MeshValue *observed = call(ctx, &tile, results[1]);
            check(ctx, observed, middle_projection, 4);
            mesh_value_release(observed);
        }
        mesh_value_release(results[1]);
        mesh_value_release(results[0]);
        mesh_plan_release(plan);
    }

    const uint64_t outside[] = {2, 0};
    const MeshAttr invalid_region[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {outside, 2}},
        region[1],
    };
    const MeshRequest invalid_tile = {"field.materialize_tile", invalid_region, 2};
    MeshNodeId roots[] = {window, 0};
    assert(mesh_graph_add(graph, &invalid_tile, &pruned, 1, &roots[1]) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
    MeshPolicy explicit = mesh_policy_default();
    explicit.compact_only = false;
    explicit.allow_dense = true;
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, args, 1, &explicit, &plan) == MESH_OK);
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *unpublished[] = {tensor, tensor};
    assert(mesh_plan_run(ctx, plan, args, 1, unpublished, 2) != MESH_OK);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(unpublished[0] == tensor && unpublished[1] == tensor);
    assert(after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
    mesh_plan_release(plan);

    const uint64_t malformed_axes[][2] = {{11, 11}, {UINT64_MAX, 0}};
    for (size_t i = 0; i < 2; ++i) {
        const size_t removed = 2 - i;
        const MeshAttr invalid_axes = {
            .key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {malformed_axes[i], removed},
        };
        const MeshRequest bad_projection = {"field.project", &invalid_axes, 1};
        MeshAttr valid_region[] = {region[0], region[1]};
        valid_region[0].as.u64_list.length = 3 - removed;
        valid_region[1].as.u64_list.length = 3 - removed;
        const MeshRequest bounded_tile = {"field.materialize_tile", valid_region, 2};
        MeshNodeId bad_project, bad_output;
        assert(mesh_graph_add(graph, &bad_projection, &source, 1, &bad_project) == MESH_OK);
        assert(mesh_graph_add(graph, &bounded_tile, &bad_project, 1, &bad_output) == MESH_OK);
        assert(mesh_graph_set_outputs(graph, &bad_output, 1) == MESH_OK);
        for (size_t disabled = 0; disabled < 2; ++disabled) {
            explicit.disable_fusion = disabled != 0;
            plan = NULL;
            assert(mesh_plan_compile(ctx, graph, args, 1, &explicit, &plan) == MESH_OK);
            block = tensor;
            assert(mesh_plan_run(ctx, plan, args, 1, &block, 1) == MESH_INVALID && block == tensor);
            mesh_plan_release(plan);
        }
    }
    mesh_graph_release(graph);

    const uint64_t xz[] = {10, 12};
    const MeshAttr reduce_ends = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {xz, 2}};
    const MeshRequest keep_y = {"field.project", &reduce_ends, 1};
    const MeshAttr line_region[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts, 1}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, 1}},
    };
    const MeshRequest line = {"field.materialize_tile", line_region, 2};
    const int64_t ends_projection[] = {24, 34};
    projected = call(ctx, &keep_y, tensor);
    block = call(ctx, &line, projected);
    check(ctx, block, ends_projection, 2);
    mesh_value_release(block);
    mesh_value_release(projected);

    const MeshAttr all = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {labels, 3}};
    const MeshRequest reduce_all = {"field.project", &all, 1};
    const MeshRequest sum = {.operation_id = "function.sum"};
    projected = call(ctx, &reduce_all, tensor);
    MeshValue *element = call(ctx, &sum, projected);
    int64_t total;
    assert(mesh_value_get_i64(ctx, element, &total) == MESH_OK && total == 58);
    mesh_value_release(element);
    mesh_value_release(projected);
    mesh_value_release(tensor);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    check_tile_tolerance();
    puts("g4 tensor field projection and extraction: ok");
}
