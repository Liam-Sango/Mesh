/* Run one sum in three independent contexts. Work prices are model-specific.
 * Tighten each v2 limit to the work consumed through import and observe
 * the refusal before the caller's output slot can be replaced. */
#include "../common/example.h"
#include <mesh/adapters/vector.h>

static int measure(MeshWorkPolicy policy, size_t limit, size_t *after_import)
{
    MeshContext *ctx = NULL;
    MeshValue *value = NULL, *sum = NULL;
    MeshApiStatus status;
    const uint64_t axis = 0, arity = 3;
    const int64_t factors[] = {3, 4, 5};
    const MeshCpI64Input input = {&axis, &arity, 1, 1, factors, 3};
    MeshConfig config = mesh_config_default();
    if (policy) {
        MeshContextConfigV2 options = {MESH_CONTEXT_CONFIG_V2_VERSION, config, MESH_WORK_MODEL_V2,
                                       policy, limit};
        EX_TRY(mesh_context_create_v2(&options, &ctx));
    } else {
        EX_TRY(mesh_context_create(&config, &ctx));
    }

    EX_TRY(mesh_vector_factors(ctx, &input, &value));
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshValue *args[] = {value};
    const MeshApiStatus result = example_call(ctx, "function.sum", NULL, 0, args, 1, &sum);
    const char *name = !policy ? "v1" : policy == MESH_WORK_GUARANTEED ? "guaranteed" : "incremental";
    if (!after_import) {
        const MeshWorkDiagnosticV2 diagnostic = mesh_context_work_diagnostic_v2(ctx);
        EX_CHECK(result == MESH_BUDGET && !sum);
        EX_CHECK(diagnostic.resource == MESH_RESOURCE_WORK && !diagnostic.broken_proof);
        EX_CHECK(diagnostic.code == result && diagnostic.policy == policy);
        EX_CHECK(diagnostic.requested > diagnostic.remaining && !diagnostic.reserved_work);
        printf("%s refusal: requested %zu, remaining %zu\n", name, diagnostic.requested,
               diagnostic.remaining);
    } else {
        EX_TRY(result);
        *after_import = before.charged_work;
        const MeshAccounting after = mesh_context_usage(ctx);
        printf("%s: setup %zu, call %zu work units, peak %zu bytes\n", name,
               before.charged_work, after.charged_work - before.charged_work, after.peak_bytes);
        if (policy) {
            const MeshWorkDiagnosticV2 d = mesh_context_work_diagnostic_v2(ctx);
            EX_CHECK(!d.reserved_work && d.direct_work + d.scoped_work == after.charged_work);
            printf("  released %zu units, largest phase %zu\n", d.released_work, d.largest_phase);
        }
        int64_t answer;
        EX_TRY(mesh_value_get_i64(ctx, sum, &answer));
        EX_CHECK(answer == 12);
    }
cleanup:
    mesh_value_release(sum);
    mesh_value_release(value);
    return example_finish(ctx, status);
}

int main(void)
{
    size_t setup;
    if (measure(0, 0, &setup) != EXIT_SUCCESS)
        return EXIT_FAILURE;
    const MeshWorkPolicy modes[] = {MESH_WORK_GUARANTEED, MESH_WORK_INCREMENTAL};
    for (size_t i = 0; i < 2; ++i)
        if (measure(modes[i], 1000000, &setup) != EXIT_SUCCESS ||
            measure(modes[i], setup, NULL) != EXIT_SUCCESS)
            return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
