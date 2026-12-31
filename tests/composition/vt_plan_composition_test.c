#include "../properties/property_cases.h"

/* Interpret the four coefficients of a truncated product as weights on
 * the subsets of two items. Publish both stages and a second reference
 * to the final table, so each stage can be read independently. */
enum { LENGTH = 4, RUNS = 16 };

static MeshPlan *compile_plan(const PropertyCase *test, MeshContext *ctx,
                              const MeshValue *const inputs[])
{
    const MeshAttr width = {"bits", MESH_ATTR_U64, {.u64 = 16}};
    const MeshRequest multiply = {"series.multiply", &width, 1};
    const MeshRequest zeta = {"subset.zeta", NULL, 0};
    MeshGraph *graph = NULL;
    MeshNodeId factors[2], product, sums;
    property_status(test, ctx, "mesh_graph_create", mesh_graph_create(ctx, &graph), MESH_OK);
    for (size_t i = 0; i < 2; ++i)
        property_status(test, ctx, "mesh_graph_input", mesh_graph_input(graph, i, factors + i), MESH_OK);
    property_status(test, ctx, multiply.operation_id,
                    mesh_graph_add(graph, &multiply, factors, 2, &product), MESH_OK);
    property_status(test, ctx, zeta.operation_id,
                    mesh_graph_add(graph, &zeta, &product, 1, &sums), MESH_OK);
    const MeshNodeId outputs[] = {product, sums, sums};
    property_status(test, ctx, "mesh_graph_set_outputs", mesh_graph_set_outputs(graph, outputs, 3), MESH_OK);
    MeshPlan *plan = NULL;
    property_status(test, ctx, "mesh_plan_compile", mesh_plan_compile(ctx, graph, inputs, 2, NULL, &plan), MESH_OK);
    mesh_graph_release(graph);
    property_check(test, mesh_plan_output_count(plan) == 3, "output count", "expected three outputs");

    MeshBlob explanation = {0};
    property_status(test, ctx, "mesh_plan_explain", mesh_plan_explain(ctx, plan, &explanation), MESH_OK);
    property_check(test, strstr(explanation.data, "S77.series.multiply.v1") &&
                         strstr(explanation.data, "S94.subset.zeta.v1"),
                   "mesh_plan_explain", "expected series and subset specialists");
    mesh_blob_release(ctx, &explanation);
    return plan;
}

static void check_results(const PropertyCase *test, MeshContext *ctx,
                          const int64_t *a, const int64_t *b, MeshValue *outputs[])
{
    /* Both factors have denominator two. Compute the retained coefficients
     * directly and enumerate the four downsets without a lattice sweep. */
    const int64_t c0 = a[0] * b[0];
    const int64_t c1 = a[0] * b[1] + a[1] * b[0];
    const int64_t c2 = a[0] * b[2] + a[1] * b[1] + a[2] * b[0];
    const int64_t c3 = a[0] * b[3] + a[1] * b[2] + a[2] * b[1] + a[3] * b[0];
    const int64_t product[] = {c0, c1, c2, c3};
    const int64_t sums[] = {c0, c0 + c1, c0 + c2, c0 + c1 + c2 + c3};
    property_expect_exact_vector(test, outputs[0], MESH_DOMAIN_Q, LENGTH);
    for (size_t i = 0; i < LENGTH; ++i)
        property_expect_entry(test, ctx, outputs[0], i, product[i], 4);
    mesh_value_release(outputs[0]);
    /* Read both duplicate outputs, releasing one before observing the other. */
    for (size_t slot = 1; slot <= 2; ++slot) {
        property_expect_exact_vector(test, outputs[slot], MESH_DOMAIN_Q, LENGTH);
        for (size_t i = 0; i < LENGTH; ++i)
            property_expect_entry(test, ctx, outputs[slot], i, sums[i], 4);
        mesh_value_release(outputs[slot]);
    }
}

static void exercise(MeshWorkPolicy policy, const char *name)
{
    const uint32_t seed = UINT32_C(0x7794cafe);
    PropertyCase test = {seed, seed, 0, name};
    MeshContext *ctx = NULL;
    if (policy) {
        const MeshContextConfigV2 config = {
            .version = MESH_CONTEXT_CONFIG_V2_VERSION,
            .config = mesh_config_default(),
            .work_model = MESH_WORK_MODEL_V2,
            .work_policy = policy,
            .work_limit = SIZE_MAX,
        };
        property_status(&test, NULL, "mesh_context_create_v2", mesh_context_create_v2(&config, &ctx), MESH_OK);
    } else {
        ctx = property_context(&test, SIZE_MAX);
    }
    const size_t initial = mesh_context_usage(ctx).live_bytes;
    const uint32_t halves[LENGTH] = {2, 2, 2, 2};
    MeshPlan *plan = NULL;
    size_t resident = 0;
    for (; test.index < RUNS; ++test.index) {
        /* Keep every numerator odd and four bits wide for plan reuse. */
        int64_t a[LENGTH], b[LENGTH];
        for (size_t i = 0; i < LENGTH; ++i) {
            a[i] = 9 + 2 * (int64_t)property_draw(&test, 4);
            b[i] = 9 + 2 * (int64_t)property_draw(&test, 4);
            if (test.index & (1u << i))
                b[i] = -b[i];
        }
        MeshValue *left = property_vector(&test, ctx, MESH_DOMAIN_Q, a, halves, LENGTH);
        MeshValue *right = property_vector(&test, ctx, MESH_DOMAIN_Q, b, halves, LENGTH);
        const MeshValue *inputs[] = {left, right};
        if (!plan)
            plan = compile_plan(&test, ctx, inputs);
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *outputs[3] = {0};
        property_status(&test, ctx, "mesh_plan_run", mesh_plan_run(ctx, plan, inputs, 2, outputs, 3), MESH_OK);
        const MeshAccounting after = mesh_context_usage(ctx);
        property_check(&test, after.charged_work > before.charged_work && after.emitted_bytes == before.emitted_bytes,
                       "mesh_plan_run", "expected work without an export");
        if (policy) {
            const MeshWorkDiagnosticV2 diagnostic = mesh_context_work_diagnostic_v2(ctx);
            property_check(&test, diagnostic.policy == policy && !diagnostic.reserved_work &&
                           !diagnostic.broken_proof,
                           "mesh_plan_run", "work reservation or proof failure");
        }
        mesh_value_release(left);
        mesh_value_release(right);
        if (test.index + 1 == RUNS)
            mesh_plan_release(plan);
        check_results(&test, ctx, a, b, outputs);
        if (!test.index)
            resident = mesh_context_usage(ctx).live_bytes;
        property_expect_live(&test, ctx, test.index + 1 == RUNS ? initial : resident);
    }
    property_destroy(&test, ctx);
}

int main(void)
{
    exercise(0, "series to subset, legacy");
    exercise(MESH_WORK_GUARANTEED, "series to subset, guaranteed");
    exercise(MESH_WORK_INCREMENTAL, "series to subset, incremental");
    puts("S77 to S94: 16 signed rational products under each of three work policies");
    return 0;
}
