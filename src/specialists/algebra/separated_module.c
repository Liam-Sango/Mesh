/* Validate and pack separable functions. Certified dense inputs must pass their structural checks
 * before the compact factors can be used. */
#include "api/blob.h"
#include "specialists/algebra/separated_module.h"

static MeshApiStatus separated_axis(const MeshValue *v, const char *space, size_t i, MeshAxisGroup *out);

static void separated_destroy(MeshValue *v)
{
    size_t n = v->meta.layout[MESH_PRODUCT_CAPACITY] * v->meta.layout[MESH_PRODUCT_STRIDE];
    MeshNum *f = v->meta.kind == MESH_KIND_GROUPED_PRODUCT ? mesh_separated_group_factors(v)
                                                           : mesh_separated_factors(v);
    for (size_t i = 0; i < n; i++)
        mesh_num_clear(v->context, &f[i]);
}

static MeshApiStatus separated_axis(const MeshValue *v, const char *space, size_t i, MeshAxisGroup *out)
{
    if (!v || !space || strcmp(space, "domain") || !out || i >= v->meta.layout[MESH_AXIS_GROUP_COUNT])
        return MESH_INVALID;
    if (v->meta.kind == MESH_KIND_GROUPED_PRODUCT) {
        *out = mesh_separated_groups(v)[i];
        return MESH_OK;
    }
    *out = (MeshAxisGroup){mesh_separated_ids(v)[i], 1, mesh_separated_arities(v)[i]};
    return MESH_OK;
}

bool mesh_separated_bound_retained(MeshMetadata *m, MeshDomain d, size_t bits, size_t count, size_t *heap)
{
    if (!mesh_num_heap_bound(d, bits, count, heap) ||
        !mesh_api_add_size(m->retained_bytes, *heap, &m->retained_bytes))
        return false;
    return true;
}

MeshApiStatus mesh_separated_actual_retained(MeshValue *v, MeshNum *f, size_t count)
{
    size_t heap = 0;
    for (size_t i = 0; i < count; i++)
        if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&f[i]), &heap))
            return MESH_RANGE;
    if (!mesh_api_add_size(v->meta.retained_bytes, heap, &v->meta.retained_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

bool mesh_separated_supported(MeshDomain d)
{
    return d == MESH_DOMAIN_Z || d == MESH_DOMAIN_NAT || d == MESH_DOMAIN_BOOL || d == MESH_DOMAIN_Q ||
           d == MESH_DOMAIN_INTERVAL || d == MESH_DOMAIN_MINPLUS;
}

static MeshApiStatus import_cp(MeshContext *ctx, const char *id, const void *p, size_t sz, MeshValue **out)
{
    if (!ctx || !id || !p || !out)
        return MESH_INVALID;
    if (!strcmp(id, "function.grouped_product@1"))
        return mesh_separated_import_grouped(ctx, p, sz, out);
    if (!strcmp(id, "function.dense_constant_certified@1"))
        return mesh_separated_import_constant(ctx, p, sz, out);
    if (!strcmp(id, "function.dense_product_certified@1")) {
        if (sz != sizeof(MeshCertifiedProductI64Input))
            return MESH_INVALID;
        const MeshCertifiedProductI64Input *input = p;
        const MeshApiStatus status = mesh_separated_verify_certified_product(ctx, input);
        if (status != MESH_OK)
            return status;
        id = "function.cp@1";
        p = &input->factors;
        sz = sizeof input->factors;
    }
    const bool tropical = !strcmp(id, "function.cp_tropical@1");
    const bool integer_only = !strcmp(id, "function.cp@1/i64-input");
    if (!tropical && !integer_only && strcmp(id, "function.cp@1"))
        return MESH_UNSUPPORTED;
    MeshDomain domain = tropical ? MESH_DOMAIN_MINPLUS : MESH_DOMAIN_Z;
    const uint64_t *a, *d;
    size_t n, r, c;
    const int64_t *ic = NULL;
    const MeshNumberInput *nc = NULL;
    const bool *inf = NULL;
    if (tropical) {
        if (sz == sizeof(MeshTropicalI64Input)) {
            const MeshTropicalI64Input *t = p;
            const MeshCpI64Input *x = &t->cp;
            a = x->axis_ids;
            d = x->arities;
            n = x->axis_count;
            r = x->term_count;
            c = x->coefficient_count;
            ic = x->coefficients;
            inf = t->infinity;
            if (inf && t->infinity_count != c)
                return MESH_INVALID;
            if (!inf && t->infinity_count)
                return MESH_INVALID;
        } else if (sz == sizeof(MeshCpInput)) {
            const MeshCpInput *x = p;
            if (x->domain != MESH_DOMAIN_MINPLUS)
                return MESH_INVALID;
            a = x->axis_ids;
            d = x->arities;
            n = x->axis_count;
            r = x->term_count;
            c = x->coefficient_count;
            nc = x->coefficients;
        } else
            return MESH_INVALID;
    } else if (sz == sizeof(MeshCpI64Input)) {
        const MeshCpI64Input *x = p;
        a = x->axis_ids;
        d = x->arities;
        n = x->axis_count;
        r = x->term_count;
        c = x->coefficient_count;
        ic = x->coefficients;
    } else if (!integer_only && sz == sizeof(MeshCpInput)) {
        const MeshCpInput *x = p;
        domain = x->domain;
        a = x->axis_ids;
        d = x->arities;
        n = x->axis_count;
        r = x->term_count;
        c = x->coefficient_count;
        nc = x->coefficients;
    } else
        return MESH_INVALID;
    if (!p || !out || (!tropical && !mesh_separated_supported(domain)) || (n && (!a || !d)) ||
        (c && !ic && !nc))
        return MESH_INVALID;
    size_t sum = n ? 0 : 1, count, ab, cb, bytes, scan;
    if (!mesh_api_mul_size(n, n, &scan) || !mesh_api_add_size(scan, c, &scan) ||
        !mesh_api_add_size(scan, 1, &scan))
        return MESH_RANGE;
    MeshValue *v = NULL;
    MeshApiStatus s = mesh_api_charge(ctx, scan);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < n; i++) {
        if (!d[i] || d[i] > SIZE_MAX || !mesh_api_add_size(sum, (size_t)d[i], &sum)) {
            s = MESH_INVALID;
            goto done;
        }
        for (size_t j = 0; j < i; j++)
            if (a[i] == a[j]) {
                s = MESH_INVALID;
                goto done;
            }
    }
    if (!mesh_api_mul_size(r, sum, &count) || !mesh_api_mul_size(n, 2 * sizeof(uint64_t), &ab) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &cb) || !mesh_api_add_size(ab, cb, &bytes)) {
        s = MESH_RANGE;
        goto done;
    }
    if (count != c) {
        s = MESH_INVALID;
        goto done;
    }
    MeshMetadata m = mesh_api_metadata(tropical ? MESH_KIND_CP_TROPICAL : MESH_KIND_CP, bytes, n, n);
    m.layout[MESH_PRODUCT_AXES] = n;
    m.layout[MESH_PRODUCT_TERMS] = r;
    m.layout[MESH_PRODUCT_CAPACITY] = r;
    m.layout[MESH_PRODUCT_STRIDE] = sum;
    m.info.domain = domain;
    m.info.guarantee = domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    m.info.rank_upper = r;
    m.info.terms_upper = r;
    m.info.coefficient_bits_upper = 0;
    s = mesh_api_check_metadata(ctx, &m);
    if (s != MESH_OK)
        goto done;
    s = mesh_native_new(ctx, &m, bytes, &v);
    if (s != MESH_OK)
        goto done;
    if (n) {
        memcpy(mesh_separated_ids(v), a, n * sizeof *a);
        memcpy(mesh_separated_arities(v), d, n * sizeof *d);
    }
    for (size_t i = 0; i < count; i++) {
        if (inf && inf[i]) {
            MeshNumberInput infinity = {.positive_infinity = true};
            s = mesh_num_import(ctx, domain, &infinity, &mesh_separated_factors(v)[i]);
        } else
            s = ic ? mesh_num_i64(ctx, domain, ic[i], &mesh_separated_factors(v)[i])
                   : mesh_num_import(ctx, domain, &nc[i], &mesh_separated_factors(v)[i]);
        if (s != MESH_OK)
            goto done;
        size_t b = mesh_num_bits(domain, &mesh_separated_factors(v)[i]);
        if (b > v->meta.info.coefficient_bits_upper)
            v->meta.info.coefficient_bits_upper = b;
    }
    s = mesh_separated_actual_retained(v, mesh_separated_factors(v), count);
    if (s != MESH_OK)
        goto done;
    *out = v;
    v = NULL;
done:
    if (v)
        mesh_value_release(v);
    return s;
}

#define ROUTE(id, op, n, a, b)                                                                               \
    {"S15", id, op, n, {a, b, 0}, MESH_KIND_NUM_Z, MESH_PRECISION_EXACT, &mesh_separated_module, false}
static const MeshBuiltinRoute routes[] = {
    ROUTE("S15.cp.evaluate.v1", "function.evaluate", 1, MESH_KIND_CP, 0),
    ROUTE("S15.cp.sum.v1", "function.sum", 1, MESH_KIND_CP, 0),
    ROUTE("S15.cp.sum_conditioned.v1", "function.sum_conditioned", 1, MESH_KIND_CP, 0),
    ROUTE("S15.cp.contract.v1", "function.contract", 2, MESH_KIND_CP, MESH_KIND_CP),
    {"S16",
     "S16.grouped.sum.v1",
     "function.sum",
     1,
     {MESH_KIND_GROUPED_PRODUCT, 0, 0},
     MESH_KIND_NUM_Z,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S16",
     "S16.grouped.evaluate_counts.v1",
     "function.evaluate_counts",
     1,
     {MESH_KIND_GROUPED_PRODUCT, 0, 0},
     MESH_KIND_NUM_Z,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S16",
     "S16.grouped.contract.v1",
     "function.contract",
     2,
     {MESH_KIND_GROUPED_PRODUCT, MESH_KIND_GROUPED_PRODUCT, 0},
     MESH_KIND_NUM_Z,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S15",
     "S15.cp.control_pullback.v1",
     "function.pullback",
     2,
     {MESH_KIND_CP, MESH_KIND_CONTROL_XOR, 0},
     MESH_KIND_CP,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S15",
     "S15.cp.expectation.v1",
     "distribution.expectation",
     2,
     {MESH_KIND_CP, MESH_KIND_CP, 0},
     MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S15",
     "S15.cp.expectation_unit_mass.v1",
     MESH_UNIT_MASS_EXPECTATION,
     2,
     {MESH_KIND_CP, MESH_KIND_CP, 0},
     MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S15",
     "S15.cp.normalize.v1",
     "distribution.normalize",
     1,
     {MESH_KIND_CP, 0, 0},
     MESH_KIND_CP,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S34",
     "S34.tropical.evaluate.v1",
     "function.evaluate",
     1,
     {MESH_KIND_CP_TROPICAL, 0, 0},
     MESH_KIND_NUM_MINPLUS,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S34",
     "S34.tropical.extrema.v1",
     "function.extrema",
     1,
     {MESH_KIND_CP_TROPICAL, 0, 0},
     MESH_KIND_TUPLE,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S34",
     "S34.tropical.condition.v1",
     "function.condition",
     1,
     {MESH_KIND_CP_TROPICAL, 0, 0},
     MESH_KIND_CP_TROPICAL,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S15",
     "S15.cp.condition.v1",
     "function.condition",
     1,
     {MESH_KIND_CP, 0, 0},
     MESH_KIND_CP,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S15",
     "S15.cp.add.v1",
     "function.add",
     2,
     {MESH_KIND_CP, MESH_KIND_CP, 0},
     MESH_KIND_CP,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false},
    {"S15",
     "S15.cp.multiply.v1",
     "function.multiply",
     2,
     {MESH_KIND_CP, MESH_KIND_CP, 0},
     MESH_KIND_CP,
     MESH_PRECISION_EXACT,
     &mesh_separated_module,
     false}};
#undef ROUTE

static MeshApiStatus separated_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (!strcmp(route->operation_id, "function.pullback"))
        return mesh_separated_probe_pullback(in, req, out, bound);
    if (mesh_separated_distribution(route))
        return mesh_separated_probe_distribution(route, in, req, out, bound);
    if (!strcmp(route->operation_id, "function.condition"))
        return mesh_separated_probe_condition(in[0], req, out, bound);
    if (route->inputs[0] == MESH_KIND_CP_TROPICAL)
        return mesh_separated_probe_tropical(route, in[0], req, out, bound);
    if (route->inputs[0] == MESH_KIND_GROUPED_PRODUCT)
        return mesh_separated_probe_grouped(route, in, req, out, bound);
    if (mesh_separated_transform(route))
        return mesh_separated_probe_transform(route, in, req, out, bound);
    size_t n = in[0]->layout[MESH_PRODUCT_AXES], r = in[0]->layout[MESH_PRODUCT_TERMS],
           sum = in[0]->layout[MESH_PRODUCT_STRIDE], pairs = r, ops, bits, sw, ss, work, extra;
    bool eval = !strcmp(route->operation_id, "function.evaluate");
    if (eval) {
        const MeshAttr *a = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
        if (!a || req->attr_count != 1 || a->as.u64_list.length != n || (n && !a->as.u64_list.data))
            return MESH_INVALID;
    } else if (!strcmp(route->operation_id, "function.sum_conditioned")) {
        const MeshAttr *a = mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST),
                       *b = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
        if (!a || !b || req->attr_count != 2 || a->as.u64_list.length != b->as.u64_list.length ||
            (a->as.u64_list.length && (!a->as.u64_list.data || !b->as.u64_list.data)) ||
            a->as.u64_list.length > n)
            return MESH_INVALID;
    } else if (req->attr_count)
        return MESH_INVALID;
    if (route->input_count == 2) {
        if (in[0]->info.domain != in[1]->info.domain || n != in[1]->layout[MESH_PRODUCT_AXES] ||
            sum != in[1]->layout[MESH_PRODUCT_STRIDE])
            return MESH_INVALID;
        if (!mesh_api_mul_size(r, in[1]->layout[MESH_PRODUCT_TERMS], &pairs))
            return MESH_RANGE;
    }
    size_t axis_work;
    if (!mesh_api_add_size(n, 2, &axis_work) ||
        !mesh_api_add_size(eval ? (size_t)(n == 0) : sum, axis_work, &ops) ||
        !mesh_api_mul_size(ops, pairs, &ops) || !mesh_api_mul_size(ops, 4, &ops))
        return MESH_RANGE;
    const MeshDomain domain = in[0]->info.domain;
    bits = mesh_separated_fixed_cp_width(domain);
    if (!bits) {
        const MeshMetadata *right = route->input_count == 2 ? in[1] : NULL;
        /* Integer reductions use one coefficient per axis, including
         * contractions. No denominator or per-axis machine-word padding
         * is needed for a signed sum of bounded magnitudes. */
        if (domain == MESH_DOMAIN_Q ||
            ((right || eval) && (domain == MESH_DOMAIN_Z || domain == MESH_DOMAIN_NAT)) ||
            (domain == MESH_DOMAIN_Z && in[0]->factor_table_bits_upper)) {
            if (!mesh_separated_reduction_width(in[0], right, eval, &bits))
                return MESH_RANGE;
        } else {
            bits = in[0]->info.coefficient_bits_upper;
            if ((right && !mesh_api_add_size(bits, right->info.coefficient_bits_upper, &bits)) ||
                !mesh_api_add_size(bits, 64, &bits) || !mesh_api_mul_size(bits, axis_work, &bits))
                return MESH_RANGE;
        }
    }
    if (!mesh_num_bound(domain, bits, &sw, &ss) || !mesh_api_mul_size(ops, sw, &work) ||
        (eval && !mesh_api_add_size(work, n, &work)) || !mesh_api_add_size(work, 1024, &work) ||
        !mesh_api_add_size(ss, 4096, &extra))
        return MESH_RANGE;
    *out = mesh_api_metadata(mesh_num_kind(domain), 0, 0, 0);
    out->info.domain = domain;
    out->info.guarantee = in[0]->info.guarantee;
    out->info.coefficient_bits_upper = bits;
    bound->work = work;
    bound->live_bytes = extra;
    return MESH_OK;
}

MeshApiStatus mesh_separated_identity(MeshContext *ctx, MeshDomain d, bool product, MeshNum *out)
{
    if (d == MESH_DOMAIN_MINPLUS && !product) {
        MeshNumberInput inf = {.positive_infinity = true};
        return mesh_num_import(ctx, d, &inf, out);
    }
    return mesh_num_i64(ctx, d, product ? (d == MESH_DOMAIN_MINPLUS ? 0 : 1) : 0, out);
}

MeshApiStatus mesh_separated_accumulate(MeshContext *ctx, MeshDomain d, MeshNum *a, const MeshNum *b,
                                        bool mul)
{
    MeshNum t = {0};
    MeshApiStatus s = mul ? mesh_num_mul(ctx, d, a, b, &t) : mesh_num_add(ctx, d, a, b, &t);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, a);
        *a = t;
    }
    return s;
}

static MeshApiStatus separated_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                   const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    if (!strcmp(route->operation_id, "function.pullback"))
        return mesh_separated_run_pullback(ctx, in, req, out);
    if (mesh_separated_distribution(route))
        return mesh_separated_run_distribution(ctx, route, in, req, out);
    if (!strcmp(route->operation_id, "function.condition"))
        return mesh_separated_run_condition(ctx, in[0], req, out);
    if (route->inputs[0] == MESH_KIND_CP_TROPICAL)
        return mesh_separated_run_tropical(ctx, route, in[0], req, out);
    if (route->inputs[0] == MESH_KIND_GROUPED_PRODUCT)
        return mesh_separated_run_grouped(ctx, route, in, req, out);
    if (mesh_separated_transform(route))
        return mesh_separated_run_transform(ctx, route, in, req, out);
    const MeshMetadata *im[2] = {&in[0]->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = separated_probe(route, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    const MeshValue *v = in[0], *w = route->input_count == 2 ? in[1] : NULL;
    size_t n = v->meta.layout[MESH_PRODUCT_AXES], r = v->meta.layout[MESH_PRODUCT_TERMS],
           sum = v->meta.layout[MESH_PRODUCT_STRIDE];
    MeshDomain d = v->meta.info.domain;
    if (w) {
        for (size_t i = 0; i < n; i++)
            if (mesh_separated_ids(v)[i] != mesh_separated_ids(w)[i] ||
                mesh_separated_arities(v)[i] != mesh_separated_arities(w)[i])
                return MESH_INVALID;
    }
    const MeshAttr *ind = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
    const MeshAttr *sel = mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST);
    if (sel)
        for (size_t i = 0; i < sel->as.u64_list.length; i++) {
            size_t k = 0;
            for (; k < n && mesh_separated_ids(v)[k] != sel->as.u64_list.data[i]; k++)
                ;
            if (k == n || ind->as.u64_list.data[i] >= mesh_separated_arities(v)[k])
                return MESH_INVALID;
            for (size_t j = 0; j < i; j++)
                if (sel->as.u64_list.data[j] == sel->as.u64_list.data[i])
                    return MESH_INVALID;
        }
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshNum total = {0}, prod = {0}, local = {0}, tmp = {0};
    if (ind && !sel) {
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(ctx))
            mesh_recount_expected(ind->as.u64_list.length);
#endif
        s = mesh_api_charge(ctx, n);
        if (s != MESH_OK)
            goto done;
        for (size_t i = 0; i < n; i++) {
            if (ind->as.u64_list.data[i] >= mesh_separated_arities(v)[i]) {
                s = MESH_INVALID;
                goto done;
            }
        }
    }
    s = mesh_separated_identity(ctx, d, false, &total);
    if (s != MESH_OK)
        goto done;
    for (size_t i = 0; i < r; i++)
        for (size_t j = 0; j < (w ? w->meta.layout[MESH_PRODUCT_TERMS] : 1); j++) {
            s = mesh_separated_identity(ctx, d, true, &prod);
            if (s != MESH_OK)
                goto done;
            if (!n) {
                s = mesh_separated_accumulate(ctx, d, &prod, &mesh_separated_factors(v)[i * sum], true);
                if (s != MESH_OK)
                    goto done;
                if (w) {
                    s = mesh_separated_accumulate(ctx, d, &prod, &mesh_separated_factors(w)[j * sum], true);
                    if (s != MESH_OK)
                        goto done;
                }
            }
            size_t off = 0;
            for (size_t k = 0; k < n; k++) {
                size_t pick = SIZE_MAX;
                if (ind && !sel)
                    pick = (size_t)ind->as.u64_list.data[k];
                if (sel)
                    for (size_t z = 0; z < sel->as.u64_list.length; z++)
                        if (sel->as.u64_list.data[z] == mesh_separated_ids(v)[k]) {
                            pick = (size_t)ind->as.u64_list.data[z];
                            break;
                        }
                if (pick != SIZE_MAX) {
                    s = mesh_separated_accumulate(ctx, d, &prod,
                                                  &mesh_separated_factors(v)[i * sum + off + pick], true);
                    if (s != MESH_OK)
                        goto done;
                } else {
                    s = mesh_separated_identity(ctx, d, false, &local);
                    if (s != MESH_OK)
                        goto done;
                    for (size_t x = 0; x < (size_t)mesh_separated_arities(v)[k]; x++) {
                        const MeshNum *f = &mesh_separated_factors(v)[i * sum + off + x];
                        if (w) {
                            s = mesh_num_mul(ctx, d, f, &mesh_separated_factors(w)[j * sum + off + x], &tmp);
                            if (s != MESH_OK)
                                goto done;
                            f = &tmp;
                        }
                        s = mesh_separated_accumulate(ctx, d, &local, f, false);
                        mesh_num_clear(ctx, &tmp);
                        if (s != MESH_OK)
                            goto done;
                    }
                    s = mesh_separated_accumulate(ctx, d, &prod, &local, true);
                    mesh_num_clear(ctx, &local);
                    if (s != MESH_OK)
                        goto done;
                }
                off += (size_t)mesh_separated_arities(v)[k];
            }
            s = mesh_separated_accumulate(ctx, d, &total, &prod, false);
            mesh_num_clear(ctx, &prod);
            if (s != MESH_OK)
                goto done;
        }
    s = mesh_native_number(ctx, d, &total, out);
done:
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &prod);
    mesh_num_clear(ctx, &local);
    mesh_num_clear(ctx, &tmp);
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus separated_export_value(MeshContext *ctx, const MeshValue *v, const char *target,
                                  const MeshAttr *attrs, size_t ac, MeshBlob *out)
{
    const bool floating = strcmp(target, "array/row-major-f64") == 0;
    if (v->meta.kind != MESH_KIND_CP || (!floating && strcmp(target, "array/row-major-i64")))
        return MESH_UNSUPPORTED;
    MeshDomain d = v->meta.info.domain;
    if (d != MESH_DOMAIN_Z && d != MESH_DOMAIN_NAT && d != MESH_DOMAIN_Q &&
        !(floating && d == MESH_DOMAIN_INTERVAL))
        return MESH_UNSUPPORTED;
    if (ac != (floating ? 3u : 2u))
        return MESH_INVALID;
    MeshRequest req = {"export", attrs, ac};
    const MeshAttr *start = mesh_native_attr(&req, "offset", MESH_ATTR_U64),
                   *length = mesh_native_attr(&req, "length", MESH_ATTR_U64);
    if (!start || !length || (floating && !mesh_native_nearest_even(&req)) || length->as.u64 > SIZE_MAX ||
        (length->as.u64 && length->as.u64 - 1 > UINT64_MAX - start->as.u64))
        return MESH_INVALID;
    size_t count = (size_t)length->as.u64, n = v->meta.layout[MESH_PRODUCT_AXES],
           rank = v->meta.layout[MESH_PRODUCT_TERMS], sum = v->meta.layout[MESH_PRODUCT_STRIDE], bytes, bits,
           work, sw, ss, growth, rows;
    if (!mesh_api_add_size(n, 2, &growth))
        return MESH_RANGE;
    if (d == MESH_DOMAIN_Q) {
        if (!mesh_separated_reduction_width(&v->meta, NULL, true, &bits))
            return MESH_RANGE;
    } else if (!mesh_api_add_size(v->meta.info.coefficient_bits_upper, 64, &bits) ||
               !mesh_api_mul_size(bits, growth, &bits)) {
        return MESH_RANGE;
    }
    if (!mesh_api_mul_size(count, floating ? sizeof(double) : sizeof(int64_t), &bytes) ||
        !mesh_num_bound(d, bits, &sw, &ss) || !mesh_api_add_size(n, 3, &work) ||
        !mesh_api_add_size(rank, 1, &rows) || !mesh_api_mul_size(work, rows, &work) ||
        !mesh_api_mul_size(work, count, &work) || !mesh_api_mul_size(work, sw, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_api_add_size(ss, bytes, &ss) ||
        !mesh_api_add_size(ss, bytes, &ss) || !mesh_api_mul_size(n, sizeof(uint64_t), &sw) ||
        !mesh_api_add_size(ss, sw, &ss) || !mesh_api_add_size(ss, 4096, &ss))
        return MESH_RANGE;
    if (floating && (!mesh_num_f64_bound(bits, &sw, &growth) || !mesh_api_mul_size(sw, count, &sw) ||
                     !mesh_api_add_size(work, sw, &work) || !mesh_api_add_size(ss, growth, &ss)))
        return MESH_RANGE;
    if (bytes > ctx->config.budget.output_bytes - ctx->emitted_bytes)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_admit(ctx, work, ss);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    void *values = NULL;
    uint64_t *idx = NULL;
    size_t ib = 0;
    MeshNum total = {0}, prod = {0};
    if (bytes) {
        s = mesh_api_alloc(ctx, bytes, &values);
        if (s != MESH_OK)
            goto done;
    }
    if (!mesh_api_mul_size(n, sizeof(uint64_t), &ib)) {
        s = MESH_RANGE;
        goto done;
    }
    if (ib) {
        s = mesh_api_alloc(ctx, ib, (void **)&idx);
        if (s != MESH_OK)
            goto done;
    }
    for (size_t x = 0; x < count; x++) {
        uint64_t q = start->as.u64 + (uint64_t)x;
        for (size_t k = n; k > 0; k--) {
            idx[k - 1] = q % mesh_separated_arities(v)[k - 1];
            q /= mesh_separated_arities(v)[k - 1];
        }
        if (q) {
            s = MESH_INVALID;
            goto done;
        }
        s = mesh_separated_identity(ctx, d, false, &total);
        if (s != MESH_OK)
            goto done;
        for (size_t r = 0; r < rank; r++) {
            s = mesh_separated_identity(ctx, d, true, &prod);
            if (s != MESH_OK)
                goto done;
            if (!n) {
                s = mesh_separated_accumulate(ctx, d, &prod, &mesh_separated_factors(v)[r * sum], true);
                if (s != MESH_OK)
                    goto done;
            }
            size_t off = 0;
            for (size_t k = 0; k < n; k++) {
                s = mesh_separated_accumulate(
                    ctx, d, &prod, &mesh_separated_factors(v)[r * sum + off + (size_t)idx[k]], true);
                if (s != MESH_OK)
                    goto done;
                off += (size_t)mesh_separated_arities(v)[k];
            }
            s = mesh_separated_accumulate(ctx, d, &total, &prod, false);
            mesh_num_clear(ctx, &prod);
            if (s != MESH_OK)
                goto done;
        }
        if (floating)
            s = mesh_num_to_f64(ctx, d, &total, &((double *)values)[x]);
        else
            s = mesh_num_get_i64(d, &total, &((int64_t *)values)[x]);
        mesh_num_clear(ctx, &total);
        if (s != MESH_OK)
            goto done;
    }
    s = mesh_api_make_blob(ctx, values, bytes, false, out);
done:
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &prod);
    if (values)
        mesh_api_free(ctx, values, bytes);
    if (idx)
        mesh_api_free(ctx, idx, ib);
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus separated_probe_metered(MeshContext *ctx, const MeshBuiltinRoute *route,
                                              const MeshMetadata *const *in, const MeshRequest *req,
                                              MeshMetadata *out, MeshApiBound *bound)
{
    if (mesh_separated_distribution(route))
        return mesh_separated_probe_distribution_metered(ctx, route, in, req, out, bound);
    return separated_probe(route, in, req, out, bound);
}

const MeshNativeModule mesh_separated_module = {
    routes, sizeof routes / sizeof routes[0], import_cp, separated_probe, separated_run,
    separated_axis, separated_export_value, separated_destroy, separated_probe_metered};
