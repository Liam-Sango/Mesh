/* Keep repeated geometry in instance form. Transform each instance without expanding its
 * underlying geometry. */
#include "specialists/fields/field_instances.h"
#include "core/numeric.h"
#include <mesh/formats/structured_fields.h>
#include <string.h>

enum { MESH_INSTANCE_GROUPS = 0 };
typedef struct {
    MeshValue *transform, *box;
    uint64_t repeats;
} Group;
static Group *groups(const MeshValue *v)
{
    return v->data.native.payload;
}
void mesh_instances_destroy(MeshValue *v)
{
    if (!v->data.native.payload)
        return;
    for (size_t i = 0; i < v->meta.layout[MESH_INSTANCE_GROUPS]; ++i) {
        if (groups(v)[i].transform)
            mesh_value_release(groups(v)[i].transform);
        if (groups(v)[i].box)
            mesh_value_release(groups(v)[i].box);
    }
}
MeshApiStatus mesh_instances_import(MeshContext *c, const void *data, size_t size, MeshValue **out)
{
    if (!data || size != sizeof(MeshAffine3InstancesInput))
        return MESH_INVALID;
    const MeshAffine3InstancesInput *x = data;
    if (!x->group_count || !x->groups)
        return MESH_INVALID;
    if (x->group_count > c->config.budget.max_terms)
        return MESH_BUDGET;
    size_t bytes;
    if (!mesh_api_mul_size(x->group_count, sizeof(Group), &bytes))
        return MESH_RANGE;
    const MeshValue *first = x->groups[0].transform;
    if (!first || first->context != c || first->meta.kind != MESH_KIND_AFFINE3)
        return MESH_INVALID;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_AFFINE3_INSTANCES, bytes, 0, x->group_count);
    m.layout[MESH_INSTANCE_GROUPS] = x->group_count;
    m.info.domain = first->meta.info.domain;
    m.info.guarantee = first->meta.info.guarantee;
#ifdef MESH_BENCH_RECOUNT
    mesh_recount_expected(m.info.stored_bytes / sizeof(Group));
#endif
    MeshApiStatus s = mesh_api_charge(c, x->group_count);
    MeshValue *v = NULL;
    if (s == MESH_OK)
        s = mesh_native_new(c, &m, bytes, &v);
    if (s != MESH_OK)
        return s;
    size_t bits = 0, retained = v->meta.retained_bytes;
    for (size_t i = 0; s == MESH_OK && i < x->group_count; ++i) {
        const MeshValue *a = x->groups[i].transform, *b = x->groups[i].box;
        if (!a || !b || a->context != c || b->context != c || a->meta.kind != MESH_KIND_AFFINE3 ||
            b->meta.kind != MESH_KIND_BOX || b->meta.layout[MESH_BOUNDS_ROWS] != 3 ||
            b->meta.layout[MESH_BOUNDS_EMPTY] || !x->groups[i].repeats ||
            a->meta.info.domain != m.info.domain || b->meta.info.domain != m.info.domain) {
            s = MESH_INVALID;
            break;
        }
        if (a->meta.info.coefficient_bits_upper > bits)
            bits = a->meta.info.coefficient_bits_upper;
        if (b->meta.info.coefficient_bits_upper > bits)
            bits = b->meta.info.coefficient_bits_upper;
        if (!mesh_api_add_size(retained, a->meta.retained_bytes, &retained) ||
            !mesh_api_add_size(retained, b->meta.retained_bytes, &retained)) {
            s = MESH_RANGE;
            break;
        }
        s = mesh_value_retain((MeshValue *)a);
        if (s == MESH_OK)
            groups(v)[i].transform = (MeshValue *)a;
        if (s == MESH_OK)
            s = mesh_value_retain((MeshValue *)b);
        if (s == MESH_OK)
            groups(v)[i].box = (MeshValue *)b;
        groups(v)[i].repeats = x->groups[i].repeats;
    }
    v->meta.info.coefficient_bits_upper = bits;
    v->meta.retained_bytes = retained;
    if (s == MESH_OK)
        s = mesh_api_check_metadata(c, &v->meta);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}
#ifdef MESH_BENCH_RECOUNT
static size_t instance_merge_price(MeshDomain domain, size_t bits, size_t count)
{
    size_t scalar = 256;
    if (domain != MESH_DOMAIN_INTERVAL && domain != MESH_DOMAIN_BOOL && domain != MESH_DOMAIN_GF2) {
        const size_t words = (bits >> 5) + 2;
        const bool rational = domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_MINPLUS;
        scalar = 48 * words * words;
        if (rational && bits >= 26)
            scalar = bits < 32 ? 224 : scalar + 128 * bits * words;
    }
    /* Lower and upper endpoints in three dimensions, with one comparison and
     * one copy allowed per endpoint, plus per-group overhead. */
    return count * (512 + 2 * 3 * 2 * scalar);
}
#endif

static const MeshBuiltinRoute *hull_route(void)
{
    for (size_t i = 0; i < mesh_structured_fields_module.route_count; ++i)
        if (!strcmp(mesh_structured_fields_module.routes[i].operation_id, "geometry.aabb_transform"))
            return &mesh_structured_fields_module.routes[i];
    return NULL;
}
MeshApiStatus mesh_instances_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                   const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)r;
    if (req->attr_count)
        return MESH_INVALID;
    const MeshBuiltinRoute *hr = hull_route();
    if (!hr)
        return MESH_INTERNAL;
    MeshMetadata a = *in[0], b = *in[0];
    a.kind = MESH_KIND_AFFINE3;
    b.kind = MESH_KIND_BOX;
    b.layout[MESH_BOUNDS_ROWS] = 3;
    b.layout[MESH_BOUNDS_EMPTY] = 0;
    const MeshMetadata *args[] = {&a, &b};
    MeshApiBound hb;
    MeshApiStatus s = hr->module->probe(hr, args, req, out, &hb);
    if (s != MESH_OK)
        return s;
    size_t sw, ss, compare, extra;
    if (!mesh_num_bound(in[0]->info.domain, out->info.coefficient_bits_upper, &sw, &ss) ||
        !mesh_api_mul_size(sw, 12, &compare) || !mesh_api_add_size(compare, hb.work, &compare) ||
        !mesh_api_add_size(compare, 512, &compare) ||
        !mesh_api_mul_size(compare, in[0]->layout[MESH_INSTANCE_GROUPS], &bound->work) ||
        !mesh_api_add_size(bound->work, 4096, &bound->work) ||
        !mesh_api_add_size(out->retained_bytes, hb.live_bytes, &extra) ||
        !mesh_api_add_size(extra, ss, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}
MeshApiStatus mesh_instances_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                 const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_instances_probe(r, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(c, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    size_t sw, ss, work;
    if (!mesh_num_bound(m.info.domain, m.info.coefficient_bits_upper, &sw, &ss) ||
        !mesh_api_mul_size(sw, 12, &work) || !mesh_api_add_size(work, 512, &work) ||
        !mesh_api_mul_size(work, im[0]->layout[MESH_INSTANCE_GROUPS], &work))
        return MESH_RANGE;
#ifdef MESH_BENCH_RECOUNT
    mesh_recount_expected(instance_merge_price(m.info.domain, m.info.coefficient_bits_upper,
                                             im[0]->info.stored_bytes / sizeof(Group)));
#endif
    s = mesh_api_charge(c, work);
    MeshValue *result = NULL, *hull = NULL;
    if (s == MESH_OK)
        s = mesh_native_new(c, &m, m.info.stored_bytes, &result);
    for (size_t i = 0; s == MESH_OK && i < im[0]->layout[MESH_INSTANCE_GROUPS]; ++i) {
        const MeshValue *args[] = {groups(in[0])[i].transform, groups(in[0])[i].box};
        const MeshBuiltinRoute *hr = hull_route();
        s = hr->module->run(c, hr, args, req, &hull);
        if (s != MESH_OK)
            break;
        MeshNum *dst = result->data.native.payload, *src = hull->data.native.payload;
        for (size_t j = 0; s == MESH_OK && j < 6; ++j) {
            int cmp = 0;
            if (i && m.info.domain == MESH_DOMAIN_INTERVAL) {
                double a = src[j].interval.lower, bv = dst[j].interval.lower;
                cmp = (a > bv) - (a < bv);
            } else if (i)
                s = mesh_num_compare(c, m.info.domain, &src[j], &dst[j], &cmp);
            if (s == MESH_OK && (!i || (j < 3 ? cmp < 0 : cmp > 0))) {
                MeshNum n = {0};
                s = mesh_num_copy(c, &src[j], &n);
                if (s == MESH_OK) {
                    mesh_num_clear(c, &dst[j]);
                    dst[j] = n;
                }
            }
        }
        mesh_value_release(hull);
        hull = NULL;
    }
    if (hull)
        mesh_value_release(hull);
    if (s == MESH_OK)
        *out = result;
    else if (result)
        mesh_value_release(result);
    return s;
}
