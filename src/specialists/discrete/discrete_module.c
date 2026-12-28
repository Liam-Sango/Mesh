/* Dispatch discrete representations by kind. Packed bit storage is shared by several formats with
 * different axis meanings. */
#include "specialists/discrete/discrete_module.h"

static MeshApiStatus probe_discrete(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                    const MeshRequest *req, MeshMetadata *out, MeshApiBound *b);
static MeshApiStatus run_discrete(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                  const MeshRequest *req, MeshValue **out);
static void destroy_discrete(MeshValue *v);

bool mesh_discrete_unique_ids(const uint64_t *a, size_t n)
{
    for (size_t i = 0; i < n; i++)
        for (size_t j = 0; j < i; j++)
            if (a[i] == a[j])
                return false;
    return true;
}

bool mesh_discrete_words_for(size_t n, size_t *w)
{
    if (n > SIZE_MAX - 63)
        return false;
    *w = (n + 63) / 64;
    return true;
}

static MeshApiStatus import_discrete(MeshContext *ctx, const char *id, const void *arg, size_t size,
                                     MeshValue **out)
{
    if (!ctx || !id || !arg || !out)
        return MESH_INVALID;
    if (!strcmp(id, "set.product@1"))
        return mesh_discrete_import_product(ctx, arg, size, out);
    if (!strcmp(id, "relation.chain@1"))
        return mesh_discrete_import_relation(ctx, arg, size, out);
    if (!strcmp(id, "bool.control_xor@1"))
        return mesh_discrete_import_control(ctx, arg, size, out);
    bool unary = !strcmp(id, "bool.unary_product@1"), affine = !strcmp(id, "bool.affine@1"),
         constraints = !strcmp(id, "bool.constraints@1");
    if (!unary && !affine && !constraints)
        return MESH_UNSUPPORTED;
    size_t n, m, bytes, stride = 0, work, t;
    const MeshUnaryInput *u = arg;
    const MeshAffineGF2Input *a = arg;
    if (unary) {
        if (size != sizeof *u)
            return MESH_INVALID;
        n = m = u->n;
        if (n && (!u->axis_ids || !u->tables))
            return MESH_INVALID;
        if (!mesh_api_mul_size(n, sizeof(uint64_t) + 1, &bytes) || !mesh_api_add_size(bytes, 8, &bytes))
            return MESH_RANGE;
    } else {
        if (size != sizeof *a)
            return MESH_INVALID;
        m = a->rows;
        n = a->cols;
        if ((n && !a->input_ids) || (m && (!a->output_ids || !a->bias)) || (m && n && !a->matrix))
            return MESH_INVALID;
        if (!mesh_discrete_affine_bytes(m, n, &bytes, &stride))
            return MESH_RANGE;
    }
    if (!mesh_api_mul_size(n, n, &work) || !mesh_api_mul_size(m, m, &t) ||
        !mesh_api_add_size(work, t, &work) || !mesh_api_add_size(work, bytes, &work) ||
        !mesh_api_add_size(work, 256, &work))
        return MESH_RANGE;
    MeshMetadata meta = mesh_api_metadata(
        unary ? MESH_KIND_UNARY : (constraints ? MESH_KIND_CONSTRAINTS : MESH_KIND_AFFINE_GF2), bytes, n, 0);
    meta.layout[MESH_AFFINE_OUTPUTS] = m;
    meta.layout[MESH_AFFINE_INPUTS] = n;
    meta.layout[MESH_AFFINE_WORDS] = stride;
    MeshApiStatus s = mesh_api_check_metadata(ctx, &meta);
    if (s != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, work)) != MESH_OK)
        return s;
    if (unary) {
        if (!mesh_discrete_unique_ids(u->axis_ids, n)) {
            s = MESH_INVALID;
            goto done;
        }
        for (size_t i = 0; i < n; i++)
            if (u->tables[i] > 3) {
                s = MESH_INVALID;
                goto done;
            }
    } else {
        if (!mesh_discrete_unique_ids(a->input_ids, n) || !mesh_discrete_unique_ids(a->output_ids, m)) {
            s = MESH_INVALID;
            goto done;
        }
        if (n % 64)
            for (size_t i = 0; i < m; i++)
                if (a->matrix[i * stride + stride - 1] >> (n % 64)) {
                    s = MESH_INVALID;
                    goto done;
                }
        if (m % 64 && (a->bias[m / 64] >> (m % 64))) {
            s = MESH_INVALID;
            goto done;
        }
    }
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, bytes, &v);
    if (s != MESH_OK)
        goto done;
    if (unary) {
        uint64_t *p = v->data.native.payload;
        if (n)
            memcpy(p, u->axis_ids, n * 8);
        if (n)
            memcpy(p + n, u->tables, n);
    } else {
        uint64_t *p = v->data.native.payload;
        if (n)
            memcpy(p, a->input_ids, n * 8);
        p += n;
        if (m)
            memcpy(p, a->output_ids, m * 8);
        p += m;
        if (m && stride)
            memcpy(p, a->matrix, m * stride * 8);
        p += m * stride;
        size_t bw = 0;
        (void)mesh_discrete_words_for(m, &bw);
        if (bw)
            memcpy(p, a->bias, bw * 8);
    }
    *out = v;
done:
    mesh_api_end_kernel(ctx);
    return s;
}

#define ROUTE(id, impl, op, n, a, b, o)                                                                      \
    {id, impl, op, n, {a, b, 0}, o, MESH_PRECISION_EXACT, &mesh_discrete_module, false}
static const MeshBuiltinRoute routes[] = {
    {"S12",
     "F04.control.compare_composed.v1",
     "map.compare_composed",
     3,
     {MESH_KIND_CONTROL_XOR, MESH_KIND_CONTROL_XOR, MESH_KIND_CONTROL_XOR},
     MESH_KIND_TUPLE,
     MESH_PRECISION_EXACT,
     &mesh_discrete_module,
     false},
    {"S12",
     "S12.control.count_constraints.v1",
     "map.count_constraints",
     3,
     {MESH_KIND_CONTROL_XOR, MESH_KIND_CONSTRAINTS, MESH_KIND_CONSTRAINTS},
     MESH_KIND_NUM_NAT,
     MESH_PRECISION_EXACT,
     &mesh_discrete_module,
     false},
    {"S14",
     "S14.relation.compose.v1",
     "relation.compose",
     2,
     {MESH_KIND_RELATION, MESH_KIND_RELATION},
     MESH_KIND_RELATION,
     MESH_PRECISION_EXACT,
     &mesh_discrete_module,
     false},
    {"S14",
     "S14.relation.power.v1",
     "relation.power",
     1,
     {MESH_KIND_RELATION},
     MESH_KIND_RELATION,
     MESH_PRECISION_EXACT,
     &mesh_discrete_module,
     false},
    {"S14",
     "S14.relation.endpoint.v1",
     "relation.endpoint",
     1,
     {MESH_KIND_RELATION},
     MESH_KIND_NUM_Z,
     MESH_PRECISION_EXACT,
     &mesh_discrete_module,
     false},
    ROUTE("S12", "B02.legacy.control.v1", "convert.control_xor", 1, MESH_KIND_NONLINEAR, 0,
          MESH_KIND_CONTROL_XOR),
    ROUTE("S12", "S12.control.evaluate.v1", "map.evaluate", 1, MESH_KIND_CONTROL_XOR, 0,
          MESH_KIND_U64_VECTOR),
    ROUTE("S12", "S12.control.compare.v1", "map.compare", 2, MESH_KIND_CONTROL_XOR, MESH_KIND_CONTROL_XOR,
          MESH_KIND_TUPLE),
    ROUTE("S12", "S12.control.compose.v1", "map.compose", 2, MESH_KIND_CONTROL_XOR, MESH_KIND_CONTROL_XOR,
          MESH_KIND_CONTROL_XOR),
    ROUTE("S13", "B04.product.indicator.v1", "convert.indicator", 1, MESH_KIND_PRODUCT_SET, 0, MESH_KIND_CP),
    ROUTE("S13", "S13.product.intersect.v1", "set.intersect", 2, MESH_KIND_PRODUCT_SET, MESH_KIND_PRODUCT_SET,
          MESH_KIND_PRODUCT_SET),
    ROUTE("S13", "S13.product.contains.v1", "set.contains", 1, MESH_KIND_PRODUCT_SET, 0, MESH_KIND_NUM_BOOL),
    ROUTE("S13", "S13.product.count.v1", "set.count", 1, MESH_KIND_PRODUCT_SET, 0, MESH_KIND_NUM_NAT),
    ROUTE("S13", "S13.product.map.v1", "set.map_coordinatewise", 1, MESH_KIND_PRODUCT_SET, 0,
          MESH_KIND_PRODUCT_SET),
    ROUTE("S10", "S10.affine.evaluate.v1", "map.evaluate", 1, MESH_KIND_AFFINE_GF2, 0, MESH_KIND_U64_VECTOR),
    ROUTE("S10", "S10.affine.compose.v1", "map.compose", 2, MESH_KIND_AFFINE_GF2, MESH_KIND_AFFINE_GF2,
          MESH_KIND_AFFINE_GF2),
    ROUTE("S10", "S10.affine.image_count.v1", "map.image_count", 1, MESH_KIND_AFFINE_GF2, 0,
          MESH_KIND_COUNT_SPARSE),
    ROUTE("S10", "S10.affine.preimage_count.v1", "map.preimage_count", 1, MESH_KIND_AFFINE_GF2, 0,
          MESH_KIND_COUNT_SPARSE),
    ROUTE("S11", "S11.constraints.intersect.v1", "constraints.intersect", 2, MESH_KIND_CONSTRAINTS,
          MESH_KIND_CONSTRAINTS, MESH_KIND_CONSTRAINTS),
    ROUTE("S11", "S11.constraints.count.v1", "constraints.count", 1, MESH_KIND_CONSTRAINTS, 0,
          MESH_KIND_COUNT_SPARSE),
    ROUTE("S11", "S11.constraints.witness.v1", "constraints.witness", 1, MESH_KIND_CONSTRAINTS, 0,
          MESH_KIND_U64_VECTOR),
    ROUTE("S11", "S11.constraints.project.v1", "constraints.project", 1, MESH_KIND_CONSTRAINTS, 0,
          MESH_KIND_CONSTRAINTS),
    ROUTE("S09", "S09.unary.compose.v1", "map.compose", 2, MESH_KIND_UNARY, MESH_KIND_UNARY, MESH_KIND_UNARY),
    ROUTE("S09", "S09.unary.evaluate.v1", "map.evaluate", 1, MESH_KIND_UNARY, 0, MESH_KIND_U64_VECTOR),
    ROUTE("S09", "S09.unary.preimage_count.v1", "map.preimage_count", 1, MESH_KIND_UNARY, 0,
          MESH_KIND_COUNT_SPARSE),
    ROUTE("S09", "S09.unary.image_count.v1", "map.image_count", 1, MESH_KIND_UNARY, 0,
          MESH_KIND_COUNT_SPARSE),
    ROUTE("S09", "B03.unary.affine.v1", "convert.affine", 1, MESH_KIND_UNARY, 0, MESH_KIND_AFFINE_GF2)};
#undef ROUTE

static MeshApiStatus axis_discrete(const MeshValue *v, const char *space, size_t i, MeshAxisGroup *out)
{
    if (!v || !space || !out)
        return MESH_INVALID;
    size_t n = 0;
    const uint64_t *ids = NULL;
    if (v->meta.kind == MESH_KIND_UNARY) {
        if (strcmp(space, "input") && strcmp(space, "output") && strcmp(space, "domain"))
            return MESH_INVALID;
        n = v->meta.layout[MESH_AFFINE_INPUTS];
        ids = v->data.native.payload;
    } else if (v->meta.kind == MESH_KIND_CONTROL_XOR) {
        if (strcmp(space, "input") && strcmp(space, "output") && strcmp(space, "domain"))
            return MESH_INVALID;
        n = v->meta.layout[MESH_CONTROL_AXES];
        ids = v->data.native.payload;
    } else if (v->meta.kind == MESH_KIND_PRODUCT_SET) {
        if (strcmp(space, "domain"))
            return MESH_INVALID;
        n = v->meta.layout[MESH_SET_AXES];
        ids = v->data.native.payload;
        if (i >= n)
            return MESH_RANGE;
        const uint64_t *arities = ids + n;
        *out = (MeshAxisGroup){ids[i], 1, arities[i]};
        return MESH_OK;
    } else if (v->meta.kind == MESH_KIND_CONSTRAINTS) {
        if (strcmp(space, "domain") && strcmp(space, "input"))
            return MESH_INVALID;
        n = v->meta.layout[MESH_AFFINE_INPUTS];
        ids = v->data.native.payload;
    } else if (v->meta.kind == MESH_KIND_RELATION) {
        const uint64_t *labels = v->data.native.payload;
        if (!strcmp(space, "input")) {
            n = v->meta.layout[MESH_RELATION_ROWS];
        } else if (!strcmp(space, "output") || !strcmp(space, "domain")) {
            labels += v->meta.layout[MESH_RELATION_ROWS];
            n = v->meta.layout[MESH_RELATION_COLUMNS];
        } else {
            return MESH_INVALID;
        }
        if (i >= n)
            return MESH_RANGE;
        *out = (MeshAxisGroup){labels[i], 1, 1};
        return MESH_OK;
    } else if (v->meta.kind == MESH_KIND_AFFINE_GF2) {
        size_t rows, cols;
        const uint64_t *in, *outputs, *matrix, *bias;
        MeshApiStatus s = mesh_discrete_affine_view(v, &rows, &cols, &in, &outputs, &matrix, &bias);
        if (s != MESH_OK)
            return s;
        if (!strcmp(space, "input")) {
            ids = in;
            n = cols;
        } else if (!strcmp(space, "output")) {
            ids = outputs;
            n = rows;
        } else
            return MESH_INVALID;
    } else
        return MESH_UNSUPPORTED;
    if (i >= n)
        return MESH_RANGE;
    *out = (MeshAxisGroup){ids[i], 1, 2};
    return MESH_OK;
}

const MeshNativeModule mesh_discrete_module = {routes,
                                               sizeof routes / sizeof routes[0],
                                               import_discrete,
                                               probe_discrete,
                                               run_discrete,
                                               axis_discrete,
                                               NULL,
                                               destroy_discrete, NULL};

/* Both affine maps and equation sets have the same packed payload layout. */

static void destroy_discrete(MeshValue *v)
{
    if (v->meta.kind == MESH_KIND_RELATION) {
        RelationView x = mesh_discrete_relation_view(v);
        for (size_t i = 0; i < x.m * x.n; i++)
            mesh_num_clear(v->context, &x.a[i]);
    }
}

static MeshApiStatus probe_discrete(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                    const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    if (!r || !in || !req || !out || !b || (req->attr_count && !req->attrs))
        return MESH_INVALID;
    for (size_t i = 0; i < req->attr_count; i++)
        if (!req->attrs[i].key)
            return MESH_INVALID;
    if (r->inputs[0] == MESH_KIND_NONLINEAR)
        return mesh_discrete_probe_legacy_control(r, in, req, out, b);
    if (r->inputs[0] == MESH_KIND_RELATION)
        return mesh_discrete_probe_relation(r, in, req, out, b);
    if (r->inputs[0] == MESH_KIND_CONTROL_XOR)
        return mesh_discrete_probe_control(r, in, req, out, b);
    if (r->inputs[0] == MESH_KIND_PRODUCT_SET)
        return mesh_discrete_probe_product(r, in, req, out, b);
    if (r->inputs[0] != MESH_KIND_UNARY)
        return mesh_discrete_probe_linear(r, in, req, out, b);
    return mesh_discrete_probe_unary(r, in, req, out, b);
}

static MeshApiStatus run_discrete(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                  const MeshRequest *req, MeshValue **out)
{
    if (r->inputs[0] == MESH_KIND_NONLINEAR)
        return mesh_discrete_run_legacy_control(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_RELATION)
        return mesh_discrete_run_relation(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_CONTROL_XOR)
        return mesh_discrete_run_control(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_PRODUCT_SET)
        return mesh_discrete_run_product(ctx, r, in, req, out);
    if (r->inputs[0] != MESH_KIND_UNARY)
        return mesh_discrete_run_linear(ctx, r, in, req, out);
    return mesh_discrete_run_unary(ctx, r, in, req, out);
}
