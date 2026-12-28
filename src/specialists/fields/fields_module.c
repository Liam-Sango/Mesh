/* Coordinate structured field routes and dispatch by representation. Keep wrapper ownership
 * distinct from the storage of each underlying component. */
#include "specialists/fields/geometry_module.h"
#include "specialists/fields/field_cp.h"
#include "specialists/fields/field_instances.h"
#include "specialists/fields/field_wrapper.h"
#include "api/native.h"
#include "specialists/fields/piecewise.h"
#include <mesh/formats/structured_fields.h>
#include <string.h>

static void fields_destroy(MeshValue *v)
{
    if (v->meta.kind == MESH_KIND_AFFINE3_INSTANCES) {
        mesh_instances_destroy(v);
        return;
    }
    if (v->meta.kind == MESH_KIND_FIELD_CP_TT) {
        mesh_field_wrapper_destroy(v);
        return;
    }
    if (v->meta.kind == MESH_KIND_PIECEWISE) {
        mesh_piecewise_destroy(v);
        return;
    }
    mesh_geometry_destroy(v);
}
static MeshApiStatus fields_import(MeshContext *c, const char *id, const void *data, size_t size,
                                   MeshValue **out)
{
    if (!strcmp(id, "geometry.affine3_instances@1"))
        return mesh_instances_import(c, data, size, out);
    if (!strcmp(id, "field.cp_or_tt@1"))
        return mesh_field_wrapper_import(c, data, size, false, out);
    if (!strcmp(id, "field.cp_or_tt@1/vector-input"))
        return mesh_field_wrapper_import(c, data, size, true, out);
    if (!strcmp(id, "field.piecewise_polynomial@1"))
        return mesh_piecewise_import(c, data, size, out);
    return mesh_geometry_import(c, id, data, size, out);
}
extern const MeshNativeModule mesh_structured_fields_module;
static const MeshBuiltinRoute routes[] = {
#define WF(IMPL, OP, OUT)                                                                                    \
    {"S49",                                                                                                  \
     "S49.field.component." IMPL ".v1",                                                                      \
     OP,                                                                                                     \
     1,                                                                                                      \
     {MESH_KIND_FIELD_CP_TT},                                                                                \
     MESH_KIND_##OUT,                                                                                        \
     MESH_PRECISION_EXACT,                                                                                   \
     &mesh_structured_fields_module,                                                                         \
     false}
    WF("project.cp", "field.project", CP),
    WF("project.tt", "field.project", TT),
    WF("slice.cp", "field.slice", CP),
    WF("slice.tt", "field.slice", TT),
    WF("sample", "field.sample_points", NUM_VECTOR),
    WF("tile", "field.materialize_tile", NUM_VECTOR),
    WF("projected_tile", "field.materialize_projected_tile", NUM_VECTOR),
#undef WF
    {"S44",
     "S44.affine3.instance_bounds.v1",
     "geometry.instance_bounds",
     1,
     {MESH_KIND_AFFINE3_INSTANCES},
     MESH_KIND_BOX,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S49",
     "S49.field.from_cp.v1",
     "convert.field",
     1,
     {MESH_KIND_CP},
     MESH_KIND_FIELD_CP_TT,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S49",
     "S49.field.from_tt.v1",
     "convert.field",
     1,
     {MESH_KIND_TT},
     MESH_KIND_FIELD_CP_TT,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S49",
     "S49.field.to_cp.v1",
     "convert.function",
     1,
     {MESH_KIND_FIELD_CP_TT},
     MESH_KIND_CP,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S49",
     "S49.field.to_tt.v1",
     "convert.function",
     1,
     {MESH_KIND_FIELD_CP_TT},
     MESH_KIND_TT,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S49",
     "S49.field.cp.sample_points.v1",
     "field.sample_points",
     1,
     {MESH_KIND_CP},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S49",
     "S49.field.cp.slice.v1",
     "field.slice",
     1,
     {MESH_KIND_CP},
     MESH_KIND_CP,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S49",
     "S49.field.tt.slice.v1",
     "field.slice",
     1,
     {MESH_KIND_TT},
     MESH_KIND_TT,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S49",
     "S49.field.cp.tile.v1",
     "field.materialize_tile",
     1,
     {MESH_KIND_CP},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S49",
     "S49.field.cp.projected_tile.v1",
     "field.materialize_projected_tile",
     1,
     {MESH_KIND_CP},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S49",
     "S49.field.cp.project.v1",
     "field.project",
     1,
     {MESH_KIND_CP},
     MESH_KIND_CP,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S42",
     "S42.piecewise.evaluate.q.v1",
     "function.evaluate",
     2,
     {MESH_KIND_PIECEWISE, MESH_KIND_NUM_Q},
     MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S42",
     "S42.piecewise.evaluate.interval.v1",
     "function.evaluate",
     2,
     {MESH_KIND_PIECEWISE, MESH_KIND_INTERVAL},
     MESH_KIND_INTERVAL,
     MESH_PRECISION_ENCLOSED,
     &mesh_structured_fields_module,
     false},
    {"S42",
     "S42.piecewise.integral.q.v1",
     "calculus.definite_integral",
     3,
     {MESH_KIND_PIECEWISE, MESH_KIND_NUM_Q, MESH_KIND_NUM_Q},
     MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S42",
     "S42.piecewise.integral.interval.v1",
     "calculus.definite_integral",
     3,
     {MESH_KIND_PIECEWISE, MESH_KIND_INTERVAL, MESH_KIND_INTERVAL},
     MESH_KIND_INTERVAL,
     MESH_PRECISION_ENCLOSED,
     &mesh_structured_fields_module,
     false},
    {"S42",
     "S42.piecewise.partial.v1",
     "calculus.partial",
     1,
     {MESH_KIND_PIECEWISE},
     MESH_KIND_PIECEWISE,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S44",
     "S44.affine3.compose.v1",
     "map.compose",
     2,
     {MESH_KIND_AFFINE3, MESH_KIND_AFFINE3},
     MESH_KIND_AFFINE3,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S44",
     "S44.affine3.evaluate.v1",
     "map.evaluate",
     2,
     {MESH_KIND_AFFINE3, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false},
    {"S44",
     "S44.affine3.aabb.v1",
     "geometry.aabb_transform",
     2,
     {MESH_KIND_AFFINE3, MESH_KIND_BOX},
     MESH_KIND_BOX,
     MESH_PRECISION_EXACT,
     &mesh_structured_fields_module,
     false}};
static MeshApiStatus slice_route(MeshContext *c, MeshKind kind, const MeshBuiltinRoute **target)
{
    const MeshNativeModule *module = kind == MESH_KIND_CP ? &mesh_separated_module : &mesh_tensor_module;
    for (size_t i = 0; i < module->route_count; ++i) {
        if (mesh_api_v2(c)) {
            MeshApiStatus s = mesh_api_charge(c, 2);
            if (s != MESH_OK)
                return s;
        }
        if (strcmp(module->routes[i].operation_id, "function.condition"))
            continue;
        if (mesh_api_v2(c)) {
            MeshApiStatus s = mesh_api_charge(c, 1);
            if (s != MESH_OK)
                return s;
        }
        if (module->routes[i].inputs[0] == kind) {
            *target = &module->routes[i];
            return MESH_OK;
        }
    }
    return MESH_INTERNAL;
}
static MeshApiStatus fields_probe_metered(MeshContext *c, const MeshBuiltinRoute *r,
                                          const MeshMetadata *const *in, const MeshRequest *req,
                                          MeshMetadata *out, MeshApiBound *bound)
{
    if (in[0]->kind == MESH_KIND_FIELD_CP_TT && strcmp(r->operation_id, "convert.function"))
        return mesh_field_component_probe(c, r, in, req, out, bound);
    if (!strcmp(r->operation_id, "geometry.instance_bounds"))
        return mesh_instances_probe(r, in, req, out, bound);
    if (!strcmp(r->operation_id, "convert.field") || !strcmp(r->operation_id, "convert.function"))
        return mesh_field_wrapper_probe(r, in, req, out, bound);
    if (!strcmp(r->operation_id, "field.slice")) {
        const MeshBuiltinRoute *sr;
        MeshApiStatus s = slice_route(c, in[0]->kind, &sr);
        if (s != MESH_OK)
            return s;
        if (mesh_api_v2(c) && sr->module->probe_metered)
            return sr->module->probe_metered(c, sr, in, req, out, bound);
        return sr->module->probe(sr, in, req, out, bound);
    }
    if (!strcmp(r->operation_id, "field.sample_points"))
        return mesh_field_sample_probe(c, r, in, req, out, bound);
    if (in[0]->kind == MESH_KIND_CP) {
        if (strcmp(r->operation_id, "field.project"))
            return mesh_field_tile_probe(c, r, in, req, out, bound);
        return mesh_field_cp_probe(c, r, in, req, out, bound);
    }
    if (in[0]->kind == MESH_KIND_PIECEWISE)
        return mesh_piecewise_probe(r, in, req, out, bound, mesh_api_v2(c));
    return mesh_geometry_probe(r, in, req, out, bound);
}
static MeshApiStatus fields_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                  const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    return fields_probe_metered(NULL, r, in, req, out, bound);
}
static MeshApiStatus fields_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    if (in[0]->meta.kind == MESH_KIND_FIELD_CP_TT && strcmp(r->operation_id, "convert.function"))
        return mesh_field_component_run(c, r, in, req, out);
    if (!strcmp(r->operation_id, "geometry.instance_bounds"))
        return mesh_instances_run(c, r, in, req, out);
    if (!strcmp(r->operation_id, "convert.field") || !strcmp(r->operation_id, "convert.function"))
        return mesh_field_wrapper_run(c, r, in, req, out);
    if (!strcmp(r->operation_id, "field.slice")) {
        const MeshBuiltinRoute *sr;
        mesh_api_work_stage(c, "field slice dispatch");
        MeshApiStatus s = slice_route(c, in[0]->meta.kind, &sr);
        return s == MESH_OK ? sr->module->run(c, sr, in, req, out) : s;
    }
    if (!strcmp(r->operation_id, "field.sample_points"))
        return mesh_field_sample_run(c, r, in, req, out);
    if (in[0]->meta.kind == MESH_KIND_CP) {
        if (strcmp(r->operation_id, "field.project"))
            return mesh_field_tile_run(c, r, in, req, out);
        return mesh_field_cp_run(c, r, in, req, out);
    }
    if (in[0]->meta.kind == MESH_KIND_PIECEWISE)
        return mesh_piecewise_run(c, r, in, req, out);
    return mesh_geometry_run(c, r, in, req, out);
}
static MeshApiStatus fields_axis(const MeshValue *v, const char *space, size_t i, MeshAxisGroup *out)
{
    if (v->meta.kind == MESH_KIND_FIELD_CP_TT)
        return mesh_field_wrapper_axis(v, space, i, out);
    if (v->meta.kind == MESH_KIND_AFFINE3 && i < 3 &&
        (!strcmp(space, "input") || !strcmp(space, "output") || !strcmp(space, "domain"))) {
        *out = (MeshAxisGroup){i, 1, 0};
        return MESH_OK;
    }
    return MESH_INVALID;
}
const MeshNativeModule mesh_structured_fields_module = {
    routes, sizeof routes / sizeof routes[0], fields_import, fields_probe, fields_run, fields_axis, NULL, fields_destroy,
    .probe_metered = fields_probe_metered};
