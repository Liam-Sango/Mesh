#include <mesh/formats/arithmetic.h>
#include <mesh/formats/discrete.h>
#include <mesh/formats/legacy.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/structured_discrete.h>
#include <mesh/formats/symbolic.h>
#include <mesh/formats/tensor.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "conversion_planner/conversion.inc"
#include "conversion_planner/fusion.inc"
#include "conversion_planner/mixed_fusions.inc"
#include "conversion_planner/relations.inc"
#include "conversion_planner/relation_limits.inc"

int main(void)
{
    test_interval_cp_f03();
    check_cp_f05_bounds();
    check_default_relation_power();
    check_mixed_relation_power();
    check_wide_relation_denominator();
    check_minplus_power_width();
    check_infinity_sentinel_import();
    check_relation_live_caps();
    check_relation_oracles(MESH_DOMAIN_BOOL);
    check_relation_oracles(MESH_DOMAIN_NAT);
    check_relation_oracles(MESH_DOMAIN_Q);
    check_relation_oracles(MESH_DOMAIN_MINPLUS);
    check_rectangular_relation_chain(MESH_DOMAIN_BOOL);
    check_rectangular_relation_chain(MESH_DOMAIN_NAT);
    check_rectangular_relation_chain(MESH_DOMAIN_Q);
    check_rectangular_relation_chain(MESH_DOMAIN_MINPLUS);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 4;
    MeshConfig direct = config;
    direct.budget.max_conversion_depth = 0;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&direct, &ctx) == MESH_OK);
    const uint64_t axes[] = {0, 1}, arities[] = {2, 2}, first_axis[] = {0};
    const int64_t factors[] = {1, 2, 3, 4, 2, 0, 1, 1};
    const MeshCpI64Input input = {axes, arities, 2, 2, factors, 8};
    MeshValue *f = NULL;
    assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &f) == MESH_OK);
    test_fusion(ctx, f, "function.multiply", NULL, 0, "function.sum", "fusion=F01", "161", true, false, true);
    const MeshAttr condition[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {first_axis, 1}},
        {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {first_axis, 1}},
    };
    test_fusion(ctx, f, "function.condition", condition, 2, "function.sum", "fusion=F03", "11", false,
                false, false);
    test_fusion_retry(&input, condition);
    const MeshAttr empty_condition[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST},
        {.key = "indices", .kind = MESH_ATTR_U64_LIST},
    };
    test_fusion(ctx, f, "function.condition", empty_condition, 2, "function.sum", "fusion=F03", "25", false,
                false, true);
    test_fusion(ctx, f, "distribution.normalize", NULL, 0, "distribution.expectation", "fusion=F05",
                "161/25", false, true, true);
    test_shared_f05("function.cp@1", "S15");
    test_shared_f05("function.tt@1", "S18");
    test_shared_f05("factor.graph@1", "S33");
    test_interval_f05("function.cp@1", "S15");
    test_interval_f05("function.tt@1", "S18");
    test_interval_f05("factor.graph@1", "S33");
    test_mixed_fusions(ctx, f, condition);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    test_routed_conversion(ctx);
    test_control_fusion(ctx);
    for (size_t n = 0; n <= 8; ++n)
        for (size_t k = 0; k <= 3 && k <= n; ++k)
            test_control_pullback(n, k, false);
    test_control_pullback(8, 3, true);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("g2 planner: ok");
}
