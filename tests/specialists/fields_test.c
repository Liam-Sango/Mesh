#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <mesh/formats/bounds.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/structured_fields.h>
#include <mesh/formats/tensor.h>
#include <mesh/formats/vector.h>
#include <mesh/mesh.h>
#include <stdio.h>
#include "../harness/plan_work.h"
#include <stdlib.h>
#include <string.h>

static MeshValue *call(MeshContext *c, const char *op, MeshValue *a, MeshValue *b)
{
    MeshRequest r = {op, NULL, 0};
    const MeshValue *args[] = {a, b};
    MeshValue *out = NULL;
    assert(mesh_call(c, &r, args, 2, NULL, &out) == MESH_OK);
    return out;
}
static int64_t entry(MeshContext *c, MeshValue *v, uint64_t i)
{
    MeshAttr attr = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
    MeshRequest req = {"vector.entry", &attr, 1};
    const MeshValue *args[] = {v};
    MeshValue *x = NULL;
    int64_t n = 0;
    assert(mesh_call(c, &req, args, 1, NULL, &x) == MESH_OK);
    assert(mesh_value_get_i64(c, x, &n) == MESH_OK);
    mesh_value_release(x);
    return n;
}
static int64_t endpoint(MeshContext *c, MeshValue *v, uint64_t axis, bool upper)
{
    MeshAttr a[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = axis},
                    {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = upper}};
    MeshRequest r = {"bounds.endpoint", a, 2};
    const MeshValue *args[] = {v};
    MeshValue *x = NULL;
    int64_t n;
    MeshApiStatus st = mesh_call(c, &r, args, 1, NULL, &x);
    if (st != MESH_OK)
        fprintf(stderr, "endpoint %d %s\n", st, mesh_context_diagnostic(c).message);
    assert(st == MESH_OK);
    assert(mesh_value_get_i64(c, x, &n) == MESH_OK);
    mesh_value_release(x);
    return n;
}

enum { FIELD_VALUES = 12 };
static const uint64_t field_axes[] = {103, 5, 71}, field_arities[] = {2, 3, 2};
static const uint64_t field_ranks[] = {1, 2, 2, 1};
static const int64_t field_cp[] = {1, 2, 0, 3, -1, 2, -1, -2, 1, 1, 3, 2, 1, 2};
static const int64_t field_tt[] = {1, 0, -1, 2, 1, 0, 3, 2, -2, 5, 0, 1, 2, -1, 3, 0, 1, -2, 2, 1};

static MeshValue *field_component(MeshContext *ctx, bool tensor, const uint64_t *axes,
                                  const uint64_t *arities, const int64_t *coefficients)
{
    MeshValue *value = NULL;
    if (tensor) {
        const size_t count = 2 * (size_t)arities[0] + 4 * (size_t)arities[1] + 2 * (size_t)arities[2];
        const MeshTtI64Input input = {axes, arities, field_ranks, 3, coefficients, count};
        assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &value) == MESH_OK);
    } else {
        const MeshCpI64Input input = {axes, arities, 3, 2, coefficients, 14};
        assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &value) == MESH_OK);
    }
    return value;
}

#include "fields/component_bridge.inc"
#include "fields/piecewise.inc"
#include "fields/projection.inc"
#include "fields/geometry.inc"
#include "fields/hulls_and_transforms.inc"

int main(void)
{
    uint32_t one = 1, two = 2, three = 3;
    MeshNumberInput z = {0}, p1 = {.numerator = {1, 1, &one}}, p2 = {.numerator = {1, 1, &two}},
                    p3 = {.numerator = {1, 1, &three}}, n1 = {.numerator = {-1, 1, &one}};
    MeshAffine3Input a = {
        .domain = MESH_DOMAIN_Q, .matrix = {p2, z, z, z, p2, z, z, z, p2}, .bias = {p1, z, n1}};
    MeshAffine3Input b = {
        .domain = MESH_DOMAIN_Q, .matrix = {p1, z, z, z, p1, z, z, z, p1}, .bias = {p1, p1, p1}};
    MeshNumberInput point[] = {p1, p2, p3};
    MeshNumericVectorInput p = {MESH_DOMAIN_Q, 3, NULL, point};
    MeshContext *c = NULL;
    MeshValue *av = NULL, *bv = NULL, *pv = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000;
    assert(mesh_context_create(&config, &c) == MESH_OK);
    assert(mesh_value_import(c, "geometry.affine3@1", &a, sizeof a, &av) == MESH_OK);
    assert(mesh_value_import(c, "geometry.affine3@1", &b, sizeof b, &bv) == MESH_OK);
    assert(mesh_value_import(c, "vector.number@1", &p, sizeof p, &pv) == MESH_OK);
    MeshValue *v = call(c, "map.evaluate", av, pv);
    assert(entry(c, v, 0) == 3 && entry(c, v, 1) == 4 && entry(c, v, 2) == 5);
    MeshValue *ab = call(c, "map.compose", av, bv), *w = call(c, "map.evaluate", ab, pv);
    assert(entry(c, w, 0) == 5 && entry(c, w, 1) == 6 && entry(c, w, 2) == 7);
    MeshNumberInput low[] = {z, z, z}, high[] = {p1, p1, p1};
    MeshBoxInput bi = {MESH_DOMAIN_Q, 3, low, high};
    MeshValue *box = NULL;
    assert(mesh_value_import(c, "bounds.box@1", &bi, sizeof bi, &box) == MESH_OK);
    MeshValue *hull = call(c, "geometry.aabb_transform", av, box);
    assert(endpoint(c, hull, 0, false) == 1 && endpoint(c, hull, 0, true) == 3);
    assert(endpoint(c, hull, 1, false) == 0 && endpoint(c, hull, 1, true) == 2);
    assert(endpoint(c, hull, 2, false) == -1 && endpoint(c, hull, 2, true) == 1);
    MeshAffine3InstanceGroup group_specs[] = {{av, box, 100}, {bv, box, 1}};
    MeshAffine3InstancesInput is = {2, group_specs};
    MeshValue *instances = NULL, *union_box = NULL;
    assert(mesh_value_import(c, "geometry.affine3_instances@1", &is, sizeof is, &instances) == MESH_OK);
    MeshRequest ir = {"geometry.instance_bounds", NULL, 0};
    const MeshValue *iaa[] = {instances};
    assert(mesh_call(c, &ir, iaa, 1, NULL, &union_box) == MESH_OK);
    assert(endpoint(c, union_box, 0, false) == 1 && endpoint(c, union_box, 0, true) == 3);
    assert(endpoint(c, union_box, 1, false) == 0 && endpoint(c, union_box, 1, true) == 2);
    assert(endpoint(c, union_box, 2, false) == -1 && endpoint(c, union_box, 2, true) == 2);
    mesh_value_release(union_box);
    mesh_value_release(instances);
    mesh_value_release(hull);
    mesh_value_release(box);
    mesh_value_release(w);
    mesh_value_release(ab);
    mesh_value_release(v);
    MeshAffine3Input ai = {.domain = MESH_DOMAIN_INTERVAL};
    for (size_t i = 0; i < 3; ++i)
        ai.matrix[3 * i + i].interval = (MeshInterval){2, 2};
    ai.bias[0].interval = (MeshInterval){1, 1};
    ai.bias[2].interval = (MeshInterval){-1, -1};
    MeshNumberInput il[3] = {0}, iu[3] = {0};
    for (size_t i = 0; i < 3; ++i)
        iu[i].interval = (MeshInterval){1, 1};
    MeshBoxInput ib = {MESH_DOMAIN_INTERVAL, 3, il, iu};
    MeshValue *ia = NULL, *ibv = NULL, *ih = NULL, *ie = NULL;
    assert(mesh_value_import(c, "geometry.affine3@1", &ai, sizeof ai, &ia) == MESH_OK);
    assert(mesh_value_import(c, "bounds.box@1", &ib, sizeof ib, &ibv) == MESH_OK);
    MeshPolicy pol = mesh_policy_default();
    pol.precision = MESH_PRECISION_ENCLOSED;
    MeshRequest ar = {"geometry.aabb_transform", NULL, 0};
    const MeshValue *aa[] = {ia, ibv};
    assert(mesh_call(c, &ar, aa, 2, &pol, &ih) == MESH_OK);
    MeshAttr at[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 0},
                     {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = true}};
    MeshRequest er = {"bounds.endpoint", at, 2};
    const MeshValue *ea[] = {ih};
    MeshInterval iv;
    assert(mesh_call(c, &er, ea, 1, &pol, &ie) == MESH_OK);
    assert(mesh_value_get_interval(c, ie, &iv) == MESH_OK && iv.upper >= 3);
    mesh_value_release(ie);
    mesh_value_release(ih);
    mesh_value_release(ibv);
    mesh_value_release(ia);
    mesh_value_release(pv);
    mesh_value_release(bv);
    mesh_value_release(av);
    assert(mesh_context_destroy(c) == MESH_OK);
    piecewise_tests();
#ifndef MESH_BENCH_PROBE
    check_integral_endpoint_denominators(MESH_WORK_GUARANTEED);
    check_integral_endpoint_denominators(MESH_WORK_INCREMENTAL);
#endif
    check_piecewise_lookup_scale();
    check_piecewise_domains(MESH_DOMAIN_Q);
    check_piecewise_domains(MESH_DOMAIN_INTERVAL);
    check_repeated_piecewise_partial(MESH_DOMAIN_Q, true);
    check_repeated_piecewise_partial(MESH_DOMAIN_Q, false);
    check_repeated_piecewise_partial(MESH_DOMAIN_INTERVAL, true);
    check_repeated_piecewise_partial(MESH_DOMAIN_INTERVAL, false);
    check_piecewise_partial_plan();
    check_uncertain_piecewise_join();
    check_repeated_piecewise_limits();
    check_piecewise_import_semantics();
    projection_tests();
    check_field_bridge(false);
    check_field_bridge(true);
    const size_t cp_field_faults = check_multi_component_b10(false);
    const size_t tt_field_faults = check_multi_component_b10(true);
    printf("Four-axis multi-component B10 checks passed %zu allocation failures.\n", cp_field_faults + tt_field_faults);
    instance_repeat_test();
    check_repeated_affine();
    check_geometry_group_cap();
    check_geometry_oracles(MESH_DOMAIN_Q, true);
    check_geometry_oracles(MESH_DOMAIN_Q, false);
    check_geometry_oracles(MESH_DOMAIN_INTERVAL, true);
    check_geometry_oracles(MESH_DOMAIN_INTERVAL, false);
    check_geometry_guards();
    check_geometry_budgets(MESH_DOMAIN_Q);
    check_geometry_budgets(MESH_DOMAIN_INTERVAL);
    check_geometry_plan_bound(MESH_DOMAIN_Q);
    check_geometry_plan_bound(MESH_DOMAIN_INTERVAL);
    check_translation_batch();
    check_translation_limits();
    const size_t q_faults = check_geometry_faults(MESH_DOMAIN_Q),
                 interval_faults = check_geometry_faults(MESH_DOMAIN_INTERVAL);
    printf("Geometry passed %zu Q and %zu interval allocation failures.\n", q_faults, interval_faults);
    puts("g4 field tests passed");
    return 0;
}
