#include "../common/example.h"
#include <mesh/adapters/fields.h>

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = 600000000;
    cfg.budget.output_bytes = 1;
    MeshContext *ctx = NULL;
    MeshValue *cp = NULL;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(&cfg, &ctx));
    const uint32_t one = 1;
    const uint64_t id = 0, length = 2, start = 0;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput local[] = {unit, unit};
    const MeshCpInput schema = {MESH_DOMAIN_Q, &id, &length, 1, 1, local, 2};
    EX_TRY(mesh_value_import(ctx, "function.cp@1", &schema, sizeof schema, &cp));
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
    const MeshApiStatus result = mesh_call(ctx, &request, inputs, 1, &policy, &untouched);
    if (result == MESH_OK)
        mesh_value_release(untouched);
    EX_CHECK(result == MESH_BUDGET);
    EX_CHECK(untouched == cp && mesh_context_usage(ctx).emitted_bytes == 0);
    puts("Output refused before publication. The original handle is unchanged.");
cleanup:
    mesh_value_release(cp);
    return example_finish(ctx, status);
}
