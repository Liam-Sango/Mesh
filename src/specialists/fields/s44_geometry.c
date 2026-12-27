/* S44 — structured geometry transforms. */
/* Transform 3D column vectors or bound transformed boxes, including repeated groups of identical
 * instances. Use axis labels 0, 1, 2 and consistent units. Each instance group needs a
 * positive repeat count. */
/* Each transform uses a fixed number of scalar operations. Group bounds take linear work in the
 * group count. */

#include "specialists/fields/geometry_module.h"
#include "core/vector.h"
#include <mesh/formats/structured_fields.h>
#include <string.h>

/* The twelve owning numbers are matrix row-major, then bias. */
enum { AFFINE3_COEFFICIENTS = 12 };

static MeshNum *coeff(const MeshValue *v)
{
    return v->data.native.payload;
}
static bool domain_ok(MeshDomain d)
{
    return d == MESH_DOMAIN_Q || d == MESH_DOMAIN_INTERVAL;
}
static MeshApiStatus meta(MeshDomain d, size_t bits, MeshMetadata *m)
{
    size_t heap;
    if (!mesh_num_heap_bound(d, bits, AFFINE3_COEFFICIENTS, &heap))
        return MESH_RANGE;
    *m = mesh_api_metadata(MESH_KIND_AFFINE3, AFFINE3_COEFFICIENTS * sizeof(MeshNum), 3, 3);
    m->info.domain = d;
    m->info.guarantee = d == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    m->info.coefficient_bits_upper = bits;
    return mesh_api_add_size(m->retained_bytes, heap, &m->retained_bytes) &&
                   mesh_api_add_size(m->info.stored_bytes, heap, &m->info.stored_bytes)
               ? MESH_OK
               : MESH_RANGE;
}
static const MeshBuiltinRoute *bounds_route(void)
{
    for (size_t i = 0; i < mesh_bounds_module.route_count; ++i)
        if (!strcmp(mesh_bounds_module.routes[i].operation_id, "bounds.affine"))
            return &mesh_bounds_module.routes[i];
    return NULL;
}
static MeshApiStatus bounds_meta(const MeshMetadata *in, MeshMetadata *out)
{
    size_t heap;
    if (!mesh_num_heap_bound(in->info.domain, in->info.coefficient_bits_upper, 12, &heap))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_AFFINE_BOUNDS, 12 * sizeof(MeshNum), 0, 0);
    out->layout[MESH_BOUNDS_ROWS] = out->layout[MESH_BOUNDS_COLUMNS] = 3;
    out->layout[MESH_BOUNDS_CELLS] = 12;
    out->info.domain = in->info.domain;
    out->info.guarantee = in->info.guarantee;
    out->info.coefficient_bits_upper = in->info.coefficient_bits_upper;
    return mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ? MESH_OK : MESH_RANGE;
}
static MeshApiStatus add_product(MeshContext *c, MeshDomain d, MeshNum *sum, const MeshNum *a,
                                 const MeshNum *b)
{
    MeshNum product = {0}, next = {0};
    MeshApiStatus s = mesh_num_mul(c, d, a, b, &product);
    if (s == MESH_OK)
        s = mesh_num_add(c, d, sum, &product, &next);
    mesh_num_clear(c, &product);
    if (s == MESH_OK) {
        mesh_num_clear(c, sum);
        *sum = next;
    }
    return s;
}

static MeshApiStatus publish_coefficients(MeshValue *value, const MeshNum *values, size_t count)
{
    size_t bits = 0, stored = value->data.native.bytes;
    for (size_t i = 0; i < count; ++i) {
        const size_t width = mesh_num_bits(value->meta.info.domain, &values[i]);
        if (width > bits)
            bits = width;
        if (!mesh_api_add_size(stored, mesh_num_heap_bytes(&values[i]), &stored))
            return MESH_RANGE;
    }
    if (!mesh_api_add_size(stored, sizeof(MeshValue), &value->meta.retained_bytes))
        return MESH_RANGE;
    value->meta.info.stored_bytes = stored;
    value->meta.info.coefficient_bits_upper = bits;
    return MESH_OK;
}

void mesh_geometry_destroy(MeshValue *v)
{
    if (v->data.native.payload)
        for (size_t i = 0; i < AFFINE3_COEFFICIENTS; ++i)
            mesh_num_clear(v->context, &coeff(v)[i]);
}

MeshApiStatus mesh_geometry_import(MeshContext *c, const char *id, const void *data, size_t size,
                                   MeshValue **out)
{
    if (strcmp(id, "geometry.affine3@1"))
        return MESH_UNSUPPORTED;
    if (!data || size != sizeof(MeshAffine3Input))
        return MESH_INVALID;
    const MeshAffine3Input *x = data;
    if (!domain_ok(x->domain))
        return MESH_UNSUPPORTED;
    MeshMetadata m;
    MeshApiStatus s = meta(x->domain, 0, &m);
    if (s == MESH_OK)
        s = mesh_api_charge(c, 12);
    MeshValue *v = NULL;
    if (s == MESH_OK)
        s = mesh_native_new(c, &m, m.info.stored_bytes, &v);
    size_t bits = 0, heap = 0;
    for (size_t i = 0; s == MESH_OK && i < AFFINE3_COEFFICIENTS; ++i) {
        s = mesh_num_import(c, x->domain, i < 9 ? &x->matrix[i] : &x->bias[i - 9], &coeff(v)[i]);
        if (s == MESH_OK) {
            size_t b = mesh_num_bits(x->domain, &coeff(v)[i]);
            if (b > bits)
                bits = b;
            if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&coeff(v)[i]), &heap))
                s = MESH_RANGE;
        }
    }
    if (s == MESH_OK) {
        v->meta.info.coefficient_bits_upper = bits;
        if (!mesh_api_add_size(v->meta.retained_bytes, heap, &v->meta.retained_bytes) ||
            !mesh_api_add_size(v->meta.info.stored_bytes, heap, &v->meta.info.stored_bytes))
            s = MESH_RANGE;
    }
    if (s == MESH_OK)
        s = mesh_api_check_metadata(c, &v->meta);
    if (s == MESH_OK)
        *out = v;
    else if (v)
        mesh_value_release(v);
    return s;
}

MeshApiStatus mesh_geometry_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                  const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count || in[0]->info.domain != in[1]->info.domain)
        return MESH_INVALID;
    bool eval = !strcmp(r->operation_id, "map.evaluate");
    if (!strcmp(r->operation_id, "geometry.aabb_transform")) {
        if (in[1]->layout[MESH_BOUNDS_ROWS] != 3 || in[1]->layout[MESH_BOUNDS_EMPTY])
            return MESH_INVALID;
        const MeshBuiltinRoute *br = bounds_route();
        MeshMetadata am;
        MeshApiStatus s = bounds_meta(in[0], &am);
        if (s != MESH_OK || !br)
            return s != MESH_OK ? s : MESH_INTERNAL;
        const MeshMetadata *args[] = {&am, in[1]};
        s = mesh_bounds_module.probe(br, args, req, out, bound);
        if (s == MESH_OK && (!mesh_api_add_size(bound->work, am.retained_bytes, &bound->work) ||
                             !mesh_api_add_size(bound->work, 512, &bound->work) ||
                             !mesh_api_add_size(bound->live_bytes, am.retained_bytes, &bound->live_bytes)))
            return MESH_RANGE;
        return s;
    }
    if (eval && in[1]->layout[MESH_VECTOR_LENGTH] != 3)
        return MESH_INVALID;
    size_t bits = 64, sw, ss, heap;
    MeshDomain d = in[0]->info.domain;
    if (d == MESH_DOMAIN_Q) {
        /* Lift three products and the outer bias to one denominator. The
         * sum of at most four lifted numerators adds no more than two bits. */
        const size_t left = in[0]->info.coefficient_bits_upper, right = in[1]->info.coefficient_bits_upper;
        if (!mesh_api_add_size(left, right, &bits) || !mesh_api_mul_size(bits, 3, &bits) ||
            !mesh_api_add_size(bits, left, &bits) || !mesh_api_add_size(bits, 2, &bits))
            return MESH_RANGE;
    }
    MeshApiStatus s = eval ? mesh_vector_metadata(d, 3, bits, out) : meta(d, bits, out);
    if (s != MESH_OK)
        return s;
    if (eval)
        out->info.stored_bytes = out->retained_bytes - sizeof(MeshValue);
    if (!mesh_num_bound(d, bits, &sw, &ss) || !mesh_api_mul_size(sw, 128, &bound->work) ||
        !mesh_api_add_size(bound->work, 4096, &bound->work) || !mesh_num_heap_bound(d, bits, 16, &heap) ||
        !mesh_api_add_size(out->retained_bytes, ss, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, heap, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_geometry_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, &in[1]->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_geometry_probe(r, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    bool eval = !strcmp(r->operation_id, "map.evaluate");
    if (!strcmp(r->operation_id, "geometry.aabb_transform")) {
        s = mesh_api_admit(c, b.work, b.live_bytes);
        if (s != MESH_OK)
            return s;
        MeshMetadata am;
        s = bounds_meta(im[0], &am);
        if (s != MESH_OK)
            return s;
        s = mesh_api_begin_kernel(c, am.retained_bytes + 512);
        if (s != MESH_OK)
            return s;
        MeshValue *map = NULL;
        s = mesh_native_new(c, &am, am.info.stored_bytes, &map);
        for (size_t i = 0; s == MESH_OK && i < 12; ++i)
            s = mesh_num_copy(c, &coeff(in[0])[i], &coeff(map)[i]);
        mesh_api_end_kernel(c);
        if (s == MESH_OK) {
            const MeshValue *args[] = {map, in[1]};
            s = mesh_bounds_module.run(c, bounds_route(), args, req, out);
        }
        if (map)
            mesh_value_release(map);
        return s;
    }
    const MeshNum *input = NULL;
    const uint64_t *ids = NULL;
    size_t n = 0;
    if (eval) {
        s = mesh_vector_view(in[1], &n, &ids, &input);
        if (s != MESH_OK)
            return s;
        for (size_t i = 0; i < 3; ++i)
            if (ids[i] != i)
                return MESH_INVALID;
    } else
        input = coeff(in[1]);
    s = mesh_api_admit(c, b.work, b.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(c, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    MeshNum *dst = NULL;
    uint64_t *labels = NULL;
    if (eval)
        s = mesh_vector_new(c, &m, &v, &labels, &dst);
    else {
        s = mesh_native_new(c, &m, AFFINE3_COEFFICIENTS * sizeof(MeshNum), &v);
        if (s == MESH_OK)
            dst = coeff(v);
    }
    MeshDomain d = im[0]->info.domain;
    for (size_t i = 0; s == MESH_OK && i < 3; ++i) {
        if (eval)
            labels[i] = i;
        size_t columns = eval ? 1 : 4;
        for (size_t j = 0; s == MESH_OK && j < columns; ++j) {
            size_t at = eval ? i : (j == 3 ? 9 + i : 3 * i + j);
            if (eval || j == 3)
                s = mesh_num_copy(c, &coeff(in[0])[9 + i], &dst[at]);
            else
                s = mesh_num_i64(c, d, 0, &dst[at]);
            for (size_t k = 0; s == MESH_OK && k < 3; ++k)
                s = add_product(c, d, &dst[at], &coeff(in[0])[3 * i + k],
                                &input[eval ? k : (j == 3 ? 9 + k : 3 * k + j)]);
        }
    }
    if (s == MESH_OK)
        s = publish_coefficients(v, dst, eval ? 3u : AFFINE3_COEFFICIENTS);
    mesh_api_end_kernel(c);
    if (s == MESH_OK)
        *out = v;
    else if (v)
        mesh_value_release(v);
    return s;
}
