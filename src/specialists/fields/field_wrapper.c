/* Retain labeled CP or tensor train components in one field. A component remains owned by the
 * wrapper even after the caller drops its original handle. */
#include "specialists/fields/field_wrapper.h"
#include "specialists/algebra/separated.h"
#include "specialists/linear/tensor.h"
#include <mesh/formats/structured_fields.h>
#include <string.h>
typedef struct {
    MeshValue *value;
    uint64_t label;
} Component;
typedef struct {
    size_t count;
    Component entries[];
} Field;
static MeshApiStatus visit(MeshContext *c, size_t work)
{
    return mesh_api_v2(c) ? mesh_api_charge(c, work) : MESH_OK;
}

static Field *field(const MeshValue *v)
{
    return v->data.native.payload;
}
static size_t field_bytes(size_t count)
{
    return sizeof(Field) + count * sizeof(Component);
}
static bool type_ok(const MeshValue *v)
{
    return v && (v->meta.kind == MESH_KIND_CP || v->meta.kind == MESH_KIND_TT);
}
static MeshApiStatus wrapper_meta(const MeshMetadata *src, MeshMetadata *out)
{
    *out = *src;
    out->kind = MESH_KIND_FIELD_CP_TT;
    out->axis_count_high = 1;
    out->info.format_id = "field.cp_or_tt@1";
    out->info.semantic_kind = src->kind == MESH_KIND_CP ? "field.cp" : "field.tt";
    out->info.stored_bytes = field_bytes(1);
    return mesh_api_add_size(src->retained_bytes, sizeof(MeshValue) + field_bytes(1), &out->retained_bytes)
               ? MESH_OK
               : MESH_RANGE;
}
static MeshApiStatus function_meta(const MeshMetadata *src, MeshMetadata *out)
{
    if (!strcmp(src->info.semantic_kind, "field.cp")) {
        size_t bytes;
        return mesh_separated_cp_metadata(src->info.domain, src->layout[MESH_PRODUCT_AXES],
                                          src->layout[MESH_PRODUCT_TERMS], src->layout[MESH_PRODUCT_STRIDE],
                                          src->info.coefficient_bits_upper, out, &bytes);
    }
    if (!strcmp(src->info.semantic_kind, "field.tt"))
        return mesh_tensor_tt_metadata(src->info.domain, src->layout[MESH_TRAIN_AXES],
                                       src->layout[MESH_TRAIN_CELLS], src->layout[MESH_TRAIN_MAX_RANK],
                                       src->info.coefficient_bits_upper, out);
    return MESH_INVALID;
}
static MeshApiStatus wrap(MeshContext *c, const MeshValue *src, uint64_t label, MeshValue **out)
{
    MeshMetadata m;
    MeshApiStatus s = wrapper_meta(&src->meta, &m);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    s = visit(c, 1);
    if (s == MESH_OK)
        s = mesh_native_new(c, &m, field_bytes(1), &v);
    if (s == MESH_OK)
        s = mesh_value_retain((MeshValue *)src);
    if (s == MESH_OK) {
        field(v)->count = 1;
        field(v)->entries[0].value = (MeshValue *)src;
        field(v)->entries[0].label = label;
        *out = v;
    } else if (v)
        mesh_value_release(v);
    return s;
}
MeshApiStatus mesh_field_wrapper_import(MeshContext *c, const void *data, size_t size, bool vector_input,
                                        MeshValue **out)
{
    if (!data)
        return MESH_INVALID;
    if (!vector_input && size == sizeof(MeshStructuredFieldInput)) {
        const MeshStructuredFieldInput *x = data;
        if (!type_ok(x->values) || x->values->context != c)
            return MESH_INVALID;
        MeshDomain d = x->values->meta.info.domain;
        if (d != MESH_DOMAIN_Q && d != MESH_DOMAIN_Z && d != MESH_DOMAIN_INTERVAL)
            return MESH_UNSUPPORTED;
        return wrap(c, x->values, x->component_id, out);
    }
    if (size != sizeof(MeshStructuredVectorFieldInput))
        return MESH_INVALID;
    const MeshStructuredVectorFieldInput *x = data;
    if (!x->component_count || !x->component_ids || !x->components || !type_ok(x->components[0]))
        return MESH_INVALID;
    const MeshValue *first = x->components[0];
    if (first->context != c)
        return MESH_INVALID;
    MeshDomain d = first->meta.info.domain;
    if (d != MESH_DOMAIN_Q && d != MESH_DOMAIN_Z && d != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    size_t bytes, entries;
    if (!mesh_api_mul_size(x->component_count, sizeof(Component), &entries) ||
        !mesh_api_add_size(sizeof(Field), entries, &bytes))
        return MESH_RANGE;
    MeshMetadata m;
    MeshApiStatus s = wrapper_meta(&first->meta, &m);
    if (s != MESH_OK)
        return s;
    m.info.stored_bytes = bytes;
    m.axis_count_high = x->component_count;
    m.info.terms_upper = 0;
    m.retained_bytes = sizeof(MeshValue) + bytes;
    if (!mesh_api_v2(c)) {
        size_t work, axis_work;
        if (!mesh_api_mul_size(x->component_count, x->component_count, &work) ||
            !mesh_api_mul_size(x->component_count, first->meta.layout[MESH_AXIS_COUNT], &axis_work) ||
            !mesh_api_add_size(work, axis_work, &work) || !mesh_api_add_size(work, bytes, &work))
            return MESH_RANGE;
        s = mesh_api_charge(c, work);
        if (s != MESH_OK)
            return s;
    }
    mesh_api_work_stage(c, "field component validation");
    for (size_t i = 0; i < x->component_count; ++i) {
        s = visit(c, 1);
        if (s != MESH_OK)
            return s;
        const MeshValue *v = x->components[i];
        if (!type_ok(v) || v->context != c || v->meta.kind != first->meta.kind || v->meta.info.domain != d ||
            v->meta.layout[MESH_AXIS_COUNT] != first->meta.layout[MESH_AXIS_COUNT])
            return MESH_INVALID;
        for (size_t j = 0; j < i; ++j) {
            s = visit(c, 2);
            if (s != MESH_OK)
                return s;
            if (x->component_ids[i] == x->component_ids[j])
                return MESH_INVALID;
        }
        for (size_t j = 0; j < v->meta.layout[MESH_AXIS_COUNT]; ++j) {
            MeshAxisGroup a, b;
            s = visit(c, 1);
            if (s == MESH_OK)
                s = mesh_value_axis_group(first, "domain", j, &a);
            if (s == MESH_OK)
                s = mesh_value_axis_group(v, "domain", j, &b);
            if (s != MESH_OK)
                return s;
            if (a.id_base != b.id_base || a.count != b.count || a.arity != b.arity)
                return MESH_INVALID;
        }
        if (v->meta.info.coefficient_bits_upper > m.info.coefficient_bits_upper)
            m.info.coefficient_bits_upper = v->meta.info.coefficient_bits_upper;
        if (v->meta.info.rank_upper > m.info.rank_upper)
            m.info.rank_upper = v->meta.info.rank_upper;
        if (!mesh_api_add_size(m.info.terms_upper, v->meta.info.terms_upper, &m.info.terms_upper))
            return MESH_RANGE;
        for (size_t j = 1; j < 4; ++j)
            if (v->meta.layout[j] > m.layout[j])
                m.layout[j] = v->meta.layout[j];
        if (!mesh_api_add_size(m.retained_bytes, v->meta.retained_bytes, &m.retained_bytes))
            return MESH_RANGE;
    }
    s = mesh_api_check_metadata(c, &m);
    if (s != MESH_OK)
        return s;
    mesh_api_work_stage(c, "field component storage");
    MeshValue *v = NULL;
    if (s == MESH_OK) {
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(c))
            mesh_recount_expected((m.info.stored_bytes - sizeof(Field)) / sizeof(Component));
#endif
        s = visit(c, x->component_count);
    }
    if (s == MESH_OK)
        s = mesh_native_new(c, &m, bytes, &v);
    if (s != MESH_OK)
        return s;
    field(v)->count = x->component_count;
    for (size_t i = 0; s == MESH_OK && i < x->component_count; ++i) {
        s = visit(c, 1);
        if (s == MESH_OK)
            s = mesh_value_retain((MeshValue *)x->components[i]);
        if (s == MESH_OK) {
            field(v)->entries[i].value = (MeshValue *)x->components[i];
            field(v)->entries[i].label = x->component_ids[i];
        }
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}
void mesh_field_wrapper_destroy(MeshValue *v)
{
    if (v->data.native.payload)
        for (size_t i = 0; i < field(v)->count; ++i)
            if (field(v)->entries[i].value)
                mesh_value_release(field(v)->entries[i].value);
}
MeshApiStatus mesh_field_wrapper_axis(const MeshValue *v, const char *space, size_t i, MeshAxisGroup *out)
{
    return mesh_value_axis_group(field(v)->entries[0].value, space, i, out);
}
MeshApiStatus mesh_field_wrapper_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                       const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    const MeshAttr *label = mesh_native_attr(req, "component", MESH_ATTR_U64);
    if (req->attr_count != 1 || !label)
        return MESH_INVALID;
    MeshApiStatus s;
    if (!strcmp(r->operation_id, "convert.field"))
        s = wrapper_meta(in[0], out);
    else {
        s = function_meta(in[0], out);
        if (s == MESH_OK && out->kind != r->output)
            return MESH_UNSUPPORTED;
    }
    if (s != MESH_OK)
        return s;
    *b = (MeshApiBound){.work = field_bytes(1) + 256 + (size_t)in[0]->axis_count_high,
                        .live_bytes = sizeof(MeshValue) + field_bytes(1) + 256};
    return MESH_OK;
}
static MeshApiStatus component_index(MeshContext *c, const Field *f, uint64_t label, size_t *index)
{
    mesh_api_work_stage(c, "field component lookup");
    for (size_t i = 0; i < f->count; ++i) {
        MeshApiStatus s = visit(c, 2);
        if (s != MESH_OK)
            return s;
        if (f->entries[i].label == label) {
            *index = i;
            return MESH_OK;
        }
    }
    return MESH_INVALID;
}

MeshApiStatus mesh_field_wrapper_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                     const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_field_wrapper_probe(r, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(c, mesh_api_v2(c) ? 0 : b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    const MeshAttr *label = mesh_native_attr(req, "component", MESH_ATTR_U64);
    if (!strcmp(r->operation_id, "convert.field"))
        return wrap(c, in[0], label->as.u64, out);
    size_t index;
    s = component_index(c, field(in[0]), label->as.u64, &index);
    if (s != MESH_OK)
        return s;
    if (!mesh_api_v2(c))
        s = mesh_api_charge(c, field(in[0])->count);
    if (s == MESH_OK)
        s = mesh_value_retain(field(in[0])->entries[index].value);
    if (s == MESH_OK)
        *out = field(in[0])->entries[index].value;
    return s;
}
/* Strip the component selector, then invoke the existing CP or TT route. */
static MeshApiStatus component_request(const MeshRequest *req, MeshRequest *sub, MeshAttr attrs[3],
                                       uint64_t *label)
{
    const MeshAttr *component = mesh_native_attr(req, "component", MESH_ATTR_U64);
    if (!component || req->attr_count > 4)
        return MESH_INVALID;
    *label = component->as.u64;
    size_t n = 0, seen = 0;
    for (size_t i = 0; i < req->attr_count; ++i) {
        if (!req->attrs[i].key)
            return MESH_INVALID;
        if (!strcmp(req->attrs[i].key, "component")) {
            ++seen;
            continue;
        }
        if (n == 3)
            return MESH_INVALID;
        attrs[n++] = req->attrs[i];
    }
    if (seen != 1)
        return MESH_INVALID;
    *sub = (MeshRequest){req->operation_id, attrs, n};
    return MESH_OK;
}
static const MeshNativeModule *component_module(const char *op, MeshKind kind)
{
    return kind == MESH_KIND_TT && strcmp(op, "field.slice") ? &mesh_field_tt_module
                                                            : &mesh_structured_fields_module;
}

static MeshApiStatus component_route(MeshContext *c, const char *op, MeshKind kind,
                                     const MeshBuiltinRoute **target)
{
    const MeshNativeModule *module = component_module(op, kind);
    for (size_t i = 0; i < module->route_count; ++i) {
        MeshApiStatus s = visit(c, 1);
        if (s != MESH_OK)
            return s;
        const MeshBuiltinRoute *r = &module->routes[i];
        if ((s = visit(c, 1)) != MESH_OK)
            return s;
        if (r->input_count != 1)
            continue;
        if ((s = visit(c, 1)) != MESH_OK)
            return s;
        if (r->inputs[0] != kind)
            continue;
        if ((s = visit(c, 1)) != MESH_OK)
            return s;
        if (!strcmp(r->operation_id, op)) {
            *target = r;
            return MESH_OK;
        }
    }
    return MESH_UNSUPPORTED;
}

/* The v1 probes include one unit per label or TT axis search position.
 * A v2 lookup pays for both the visit and the comparison. Dispatch scans
 * only the module that implements the requested representation. */
MeshApiStatus mesh_field_v2_bound(const MeshBuiltinRoute *route, const MeshMetadata *in,
                                  const MeshRequest *request, MeshApiBound *bound)
{
    const char *op = route->operation_id;
    MeshKind kind = in->kind;
    size_t extra = 0;
    if (kind == MESH_KIND_FIELD_CP_TT) {
        extra = (size_t)in->axis_count_high;
        kind = !strcmp(in->info.semantic_kind, "field.tt") ? MESH_KIND_TT : MESH_KIND_CP;
        /* One scan at execution reprobe and another at dispatch. Each
         * component row costs a visit and up to three comparisons. */
        size_t scans;
        if (strcmp(op, "convert.function") &&
            (!mesh_api_mul_size(8, component_module(op, kind)->route_count, &scans) ||
             !mesh_api_add_size(extra, scans, &extra) ||
             !mesh_api_add_size(extra, 1, &extra)))
            return MESH_RANGE;
    }
    if (!strcmp(op, "field.slice")) {
        const MeshNativeModule *module = kind == MESH_KIND_CP ? &mesh_separated_module : &mesh_tensor_module;
        /* Each scan visits and compares up to two keys per row. */
        size_t scans;
        if (!mesh_api_mul_size(6, module->route_count, &scans) ||
            !mesh_api_add_size(extra, scans, &extra))
            return MESH_RANGE;
    }
    if (kind == MESH_KIND_TT &&
        (!strcmp(op, "field.project") || !strcmp(op, "field.materialize_projected_tile"))) {
        const MeshAttr *axes = mesh_native_attr(request, "axes", MESH_ATTR_U64_LIST);
        size_t searches;
        if (!axes || !mesh_api_mul_size(in->layout[MESH_TRAIN_AXES], axes->as.u64_list.length, &searches) ||
            !mesh_api_add_size(extra, searches, &extra))
            return MESH_RANGE;
    }
    return mesh_api_add_size(bound->work, extra, &bound->work) ? MESH_OK : MESH_RANGE;
}

MeshApiStatus mesh_field_component_probe(MeshContext *c, const MeshBuiltinRoute *r,
                                         const MeshMetadata *const *in,
                                         const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    MeshAttr attrs[3];
    MeshRequest sub;
    uint64_t label;
    MeshMetadata fm;
    MeshApiStatus s = component_request(req, &sub, attrs, &label);
    (void)label;
    if (s != MESH_OK)
        return s;
    s = function_meta(in[0], &fm);
    if (s != MESH_OK)
        return s;
    const MeshBuiltinRoute *target;
    s = component_route(c, req->operation_id, fm.kind, &target);
    if (s != MESH_OK)
        return s;
    if (r->output != target->output)
        return MESH_UNSUPPORTED;
    const MeshMetadata *inputs[] = {&fm};
    if (mesh_api_v2(c) && target->module->probe_metered)
        s = target->module->probe_metered(c, target, inputs, &sub, out, b);
    else
        s = target->module->probe(target, inputs, &sub, out, b);
    if (s == MESH_OK && !mesh_api_add_size(b->work, (size_t)in[0]->axis_count_high, &b->work))
        return MESH_RANGE;
    return s;
}
MeshApiStatus mesh_field_component_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                       const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata om;
    MeshApiBound b;
    /* The selected implementation probes and admits the actual component.
     * Keep the aggregate preflight for v1 accounting only. */
    const bool v2 = mesh_api_v2(c);
    MeshApiStatus s = v2 ? MESH_OK : mesh_field_component_probe(NULL, r, im, req, &om, &b);
    if (s != MESH_OK)
        return s;
    MeshAttr attrs[3];
    MeshRequest sub;
    uint64_t label;
    s = component_request(req, &sub, attrs, &label);
    if (s != MESH_OK)
        return s;
    size_t index = 0;
    s = component_index(c, field(in[0]), label, &index);
    if (s == MESH_OK && !v2)
        s = mesh_api_admit(c, b.work, b.live_bytes);
    if (s == MESH_OK && !v2)
        s = mesh_api_charge(c, field(in[0])->count);
    if (s != MESH_OK)
        return s;
    MeshValue *value = field(in[0])->entries[index].value;
    mesh_api_work_stage(c, "field component dispatch");
    const MeshBuiltinRoute *target;
    s = component_route(c, sub.operation_id, value->meta.kind, &target);
    if (s != MESH_OK)
        return s;
    if (target->output != r->output)
        return MESH_UNSUPPORTED;
    s = visit(c, 1);
    if (s != MESH_OK)
        return s;
    const MeshValue *inputs[] = {value};
    return target->module->run(c, target, inputs, &sub, out);
}
