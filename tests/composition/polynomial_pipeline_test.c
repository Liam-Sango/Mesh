#include "../properties/property_cases.h"

#define TREE "S76.tree.build.v1"
#define EVALUATE "S76.tree.evaluate.v1"
#define INTERPOLATE "S76.tree.interpolate.v1"
#define RECIPROCAL "S77.series.reciprocal.v1"

enum { LENGTH = 5 };
static const MeshRequest tree_request = {"polynomial.tree_build", NULL, 0};
static const MeshRequest reciprocal_request = {"series.reciprocal", NULL, 0};
static const MeshRequest evaluation_request = {"polynomial.tree_evaluate", NULL, 0};
static const MeshRequest interpolation_request = {"polynomial.tree_interpolate", NULL, 0};

static MeshGraph *pipeline_graph(const PropertyCase *test, MeshContext *ctx, MeshNodeId *fit)
{
    MeshGraph *graph = NULL;
    MeshNodeId points, denominator, tree, series, samples;
    property_status(test, ctx, "mesh_graph_create", mesh_graph_create(ctx, &graph), MESH_OK);
    property_status(test, ctx, "mesh_graph_input", mesh_graph_input(graph, 0, &points), MESH_OK);
    property_status(test, ctx, "mesh_graph_input", mesh_graph_input(graph, 1, &denominator), MESH_OK);
    property_status(test, ctx, tree_request.operation_id,
                    mesh_graph_add(graph, &tree_request, &points, 1, &tree), MESH_OK);
    property_status(test, ctx, reciprocal_request.operation_id,
                    mesh_graph_add(graph, &reciprocal_request, &denominator, 1, &series), MESH_OK);
    const MeshNodeId evaluate[] = {tree, series};
    property_status(test, ctx, evaluation_request.operation_id,
                    mesh_graph_add(graph, &evaluation_request, evaluate, 2, &samples), MESH_OK);
    const MeshNodeId interpolate[] = {tree, samples};
    property_status(test, ctx, interpolation_request.operation_id,
                    mesh_graph_add(graph, &interpolation_request, interpolate, 2, fit), MESH_OK);
    const MeshNodeId outputs[] = {samples, *fit};
    property_status(test, ctx, "mesh_graph_set_outputs", mesh_graph_set_outputs(graph, outputs, 2), MESH_OK);
    return graph;
}

static void expected_results(const PropertyCase *test, MeshContext *ctx, const int64_t *denominator,
                             const int64_t *points, const MeshValue *samples, const MeshValue *fit)
{
    int64_t coefficients[LENGTH] = {1};
    for (size_t i = 1; i < LENGTH; ++i)
        for (size_t j = 1; j <= i; ++j)
            coefficients[i] -= denominator[j] * coefficients[i - j];
    property_expect_exact_vector(test, samples, MESH_DOMAIN_Q, LENGTH);
    property_expect_exact_vector(test, fit, MESH_DOMAIN_Q, LENGTH);
    for (size_t i = 0; i < LENGTH; ++i) {
        int64_t power = 1, scale = 1 << (LENGTH - 1), expected = 0;
        /* Evaluate the finite reciprocal polynomial at x = points[i]/2 using integer powers. */
        for (size_t j = 0; j < LENGTH; ++j) {
            expected += coefficients[j] * power * scale;
            power *= points[i];
            scale /= 2;
        }
        property_expect_entry(test, ctx, samples, i, expected, 1 << (LENGTH - 1));
        property_expect_entry(test, ctx, fit, i, coefficients[i], 1);
    }
}

static void direct_pipeline(const PropertyCase *test, MeshContext *ctx, const MeshValue *points,
                            const MeshValue *denominator, const int64_t *f, const int64_t *p)
{
    MeshValue *tree = property_call(test, ctx, TREE, &tree_request, &points, 1, NULL, MESH_OK);
    MeshValue *series = property_call(test, ctx, RECIPROCAL, &reciprocal_request, &denominator, 1, NULL, MESH_OK);
    property_expect_exact_vector(test, series, MESH_DOMAIN_Q, LENGTH);
    const MeshValue *evaluate[] = {tree, series};
    MeshValue *samples = property_call(test, ctx, EVALUATE, &evaluation_request, evaluate, 2, NULL, MESH_OK);
    const MeshValue *interpolate[] = {tree, samples};
    MeshValue *fit = property_call(test, ctx, INTERPOLATE, &interpolation_request, interpolate, 2, NULL, MESH_OK);
    expected_results(test, ctx, f, p, samples, fit);
    mesh_value_release(fit);
    mesh_value_release(samples);
    mesh_value_release(series);
    mesh_value_release(tree);
}

int main(void)
{
    const uint32_t seed = UINT32_C(0x03c0d37a);
    PropertyCase test = {seed, seed, 0, "reciprocal to multipoint evaluation and interpolation"};
    MeshContext *ctx = property_context(&test, SIZE_MAX);
    const size_t initial = mesh_context_usage(ctx).live_bytes;
    const int64_t points[LENGTH] = {-5, -3, 0, 2, 4};
    const uint32_t twos[LENGTH] = {2, 2, 2, 2, 2};
    MeshValue *p = property_vector(&test, ctx, MESH_DOMAIN_Q, points, twos, LENGTH);
    const int64_t representative[LENGTH] = {1, 3, -3, 0, 0};
    MeshValue *f = property_vector(&test, ctx, MESH_DOMAIN_Q, representative, NULL, LENGTH);
    const MeshValue *inputs[] = {p, f};
    MeshNodeId fit;
    MeshGraph *graph = pipeline_graph(&test, ctx, &fit);
    MeshPlan *plan = NULL;
    property_status(&test, ctx, "mesh_plan_compile", mesh_plan_compile(ctx, graph, inputs, 2, NULL, &plan), MESH_OK);
    mesh_graph_release(graph);
    property_check(&test, mesh_plan_output_count(plan) == 2, "mesh_plan_output_count", "wrong output count");
    direct_pipeline(&test, ctx, p, f, representative, points);

    const int64_t duplicated[LENGTH] = {-5, -3, 0, 2, 2};
    MeshValue *bad_points = property_vector(&test, ctx, MESH_DOMAIN_Q, duplicated, twos, LENGTH);
    inputs[0] = bad_points;
    MeshValue *outputs[] = {p, f};
    const MeshAccounting before = mesh_context_usage(ctx);
    property_status(&test, ctx, "duplicate point interpolation",
                    mesh_plan_run(ctx, plan, inputs, 2, outputs, 2), MESH_GUARANTEE);
    const MeshDiagnostic d = mesh_context_diagnostic(ctx);
    property_check(&test, d.node == fit && d.operation_id && !strcmp(d.operation_id, interpolation_request.operation_id),
                   "duplicate point interpolation", "expected to reach the interpolation stage");
    const MeshAccounting after = mesh_context_usage(ctx);
    property_check(&test, outputs[0] == p && outputs[1] == f && before.emitted_bytes == after.emitted_bytes &&
                          before.live_bytes == after.live_bytes,
                   "duplicate point interpolation", "failure published or retained staged data");
    mesh_value_release(bad_points);

    inputs[0] = p;
    for (; test.index < 12; ++test.index) {
        int64_t denominator[LENGTH] = {1};
        for (size_t i = 1; i < LENGTH; ++i)
            denominator[i] = (int64_t)property_draw(&test, 7) - 3;
        MeshValue *replacement = property_vector(&test, ctx, MESH_DOMAIN_Q, denominator, NULL, LENGTH);
        inputs[1] = replacement;
        const size_t live = mesh_context_usage(ctx).live_bytes;
        property_status(&test, ctx, "mesh_plan_run", mesh_plan_run(ctx, plan, inputs, 2, outputs, 2), MESH_OK);
        expected_results(&test, ctx, denominator, points, outputs[0], outputs[1]);
        mesh_value_release(outputs[1]);
        mesh_value_release(outputs[0]);
        property_expect_live(&test, ctx, live);
        mesh_value_release(replacement);
    }

    mesh_plan_release(plan);
    mesh_value_release(f);
    mesh_value_release(p);
    property_expect_live(&test, ctx, initial);
    property_destroy(&test, ctx);
    puts("registration_oracle " TREE " inputs=4 domain=4 case=pipeline-rational-nodes checks=5");
    puts("registration_oracle " RECIPROCAL " inputs=4 domain=4 case=pipeline-reciprocal-recurrence checks=5");
    puts("registration_oracle " EVALUATE " inputs=4,4 domain=4 case=pipeline-direct-powers checks=5");
    puts("registration_oracle " INTERPOLATE " inputs=4,4 domain=4 case=pipeline-recovered-coefficients checks=5");
    printf("Reciprocal and multipoint pipeline: seed=0x%08" PRIx32 ", %zu reused evaluations\n", seed, test.index);
    return 0;
}
