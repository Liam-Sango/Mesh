/* S43 — interval box and affine bounds. */
/* Intersect boxes, bound a dot product or take a coordinatewise hull of an affine image. Use
 * ordered endpoints. Interval inputs must be finite singletons. A box can lose correlations
 * between output coordinates. */
/* A box needs O(n) entries. Bounding an m×n affine transform takes O(mn) scalar operations. */

#include "api/native.h"
#include "core/numeric.h"
#include <mesh/formats/bounds.h>
#include <string.h>

extern const MeshNativeModule mesh_bounds_module;
static MeshNum *nums(const MeshValue *v)
{
    return v->data.native.payload;
}
static void bounds_destroy(MeshValue *v)
{
    if (!v->data.native.payload)
        return;
    for (size_t i = 0; i < v->meta.layout[MESH_BOUNDS_CELLS]; i++)
        mesh_num_clear(v->context, &nums(v)[i]);
}
static bool domain_ok(MeshDomain d)
{
    return d == MESH_DOMAIN_Q || d == MESH_DOMAIN_INTERVAL;
}
static MeshApiStatus metadata(MeshKind k, MeshDomain d, size_t n, size_t m, size_t bits, MeshMetadata *out)
{
    size_t count, bytes, heap;
    if (k == MESH_KIND_BOX) {
        if (!mesh_api_mul_size(n, 2, &count))
            return MESH_RANGE;
    } else if (!mesh_api_mul_size(n, m, &count) || !mesh_api_add_size(count, n, &count))
        return MESH_RANGE;
    if (!mesh_api_mul_size(count, sizeof(MeshNum), &bytes) || !mesh_num_heap_bound(d, bits, count, &heap))
        return MESH_RANGE;
    *out = mesh_api_metadata(k, bytes, 0, 0);
    out->layout[MESH_BOUNDS_ROWS] = n;
    out->layout[MESH_BOUNDS_COLUMNS] = m;
    out->layout[MESH_BOUNDS_CELLS] = count;
    out->info.domain = d;
    out->info.guarantee = d == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    out->info.coefficient_bits_upper = bits;
    if (!mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes))
        return MESH_RANGE;
    return MESH_OK;
}
static MeshApiStatus compare(MeshContext *ctx, MeshDomain d, const MeshNum *a, const MeshNum *b, int *cmp)
{
    if (d == MESH_DOMAIN_INTERVAL) {
        *cmp = (a->interval.lower > b->interval.lower) - (a->interval.lower < b->interval.lower);
        return MESH_OK;
    }
    return mesh_num_compare(ctx, d, a, b, cmp);
}
static MeshApiStatus bounds_import(MeshContext *ctx, const char *id, const void *input, size_t sz,
                                   MeshValue **out)
{
    bool box = !strcmp(id, "bounds.box@1"), map = !strcmp(id, "bounds.affine_map@1");
    if (!box && !map)
        return MESH_UNSUPPORTED;
    if (!input)
        return MESH_INVALID;
    MeshDomain d;
    size_t n, m, count;
    const MeshNumberInput *a, *b;
    MeshMetadata meta;
    if (box) {
        if (sz != sizeof(MeshBoxInput))
            return MESH_INVALID;
        const MeshBoxInput *p = input;
        d = p->domain;
        n = p->length;
        m = 0;
        a = p->lower;
        b = p->upper;
        if (n && (!a || !b))
            return MESH_INVALID;
    } else {
        if (sz != sizeof(MeshAffineBoundsInput))
            return MESH_INVALID;
        const MeshAffineBoundsInput *p = input;
        d = p->domain;
        n = p->rows;
        m = p->columns;
        a = p->coefficients;
        b = p->bias;
        size_t nm;
        if (!mesh_api_mul_size(n, m, &nm))
            return MESH_RANGE;
        if (p->coefficient_count != nm || p->bias_count != n || (nm && !a) || (n && !b))
            return MESH_INVALID;
    }
    if (!domain_ok(d))
        return MESH_UNSUPPORTED;
    MeshApiStatus s = metadata(box ? MESH_KIND_BOX : MESH_KIND_AFFINE_BOUNDS, d, n, m, 1, &meta);
    if (s != MESH_OK)
        return s;
    count = meta.layout[MESH_BOUNDS_CELLS];
    size_t work;
    if (!mesh_api_add_size(count, 1, &work))
        return MESH_RANGE;
    s = mesh_api_charge(ctx, work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s != MESH_OK)
        return s;
    size_t split = box ? n : n * m, bits = 1, heap = 0;
    for (size_t i = 0; i < count; i++) {
        const MeshNumberInput *src = i < split ? &a[i] : &b[i - split];
        s = mesh_num_import(ctx, d, src, &nums(v)[i]);
        if (s != MESH_OK)
            goto fail;
        if (d == MESH_DOMAIN_INTERVAL && nums(v)[i].interval.lower != nums(v)[i].interval.upper) {
            s = MESH_INVALID;
            goto fail;
        }
        size_t width = mesh_num_bits(d, &nums(v)[i]);
        if (width > bits)
            bits = width;
        if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&nums(v)[i]), &heap)) {
            s = MESH_RANGE;
            goto fail;
        }
    }
    if (box)
        for (size_t i = 0; i < n; i++) {
            int cmp;
            s = compare(ctx, d, &nums(v)[i], &nums(v)[n + i], &cmp);
            if (s != MESH_OK)
                goto fail;
            if (cmp > 0) {
                s = MESH_INVALID;
                goto fail;
            }
        }
    v->meta.info.coefficient_bits_upper = bits;
    if (!mesh_api_add_size(v->meta.retained_bytes, heap, &v->meta.retained_bytes)) {
        s = MESH_RANGE;
        goto fail;
    }
    s = mesh_api_check_metadata(ctx, &v->meta);
    if (s != MESH_OK)
        goto fail;
    *out = v;
    return MESH_OK;
fail:
    mesh_value_release(v);
    return s;
}
static const MeshBuiltinRoute routes[] = {{"S43",
                                           "S43.box.intersect.v1",
                                           "bounds.intersect",
                                           2,
                                           {MESH_KIND_BOX, MESH_KIND_BOX},
                                           MESH_KIND_BOX,
                                           MESH_PRECISION_EXACT,
                                           &mesh_bounds_module,
                                           false},
                                          {"S43",
                                           "S43.box.dot.v1",
                                           "bounds.dot",
                                           2,
                                           {MESH_KIND_BOX, MESH_KIND_BOX},
                                           MESH_KIND_BOX,
                                           MESH_PRECISION_EXACT,
                                           &mesh_bounds_module,
                                           false},
                                          {"S43",
                                           "S43.box.affine.v1",
                                           "bounds.affine",
                                           2,
                                           {MESH_KIND_AFFINE_BOUNDS, MESH_KIND_BOX},
                                           MESH_KIND_BOX,
                                           MESH_PRECISION_EXACT,
                                           &mesh_bounds_module,
                                           false},
                                          {"S43",
                                           "S43.box.endpoint.v1",
                                           "bounds.endpoint",
                                           1,
                                           {MESH_KIND_BOX},
                                           MESH_KIND_NUM_Q,
                                           MESH_PRECISION_EXACT,
                                           &mesh_bounds_module,
                                           false},
                                          {"S43",
                                           "S43.box.empty.v1",
                                           "bounds.is_empty",
                                           1,
                                           {MESH_KIND_BOX},
                                           MESH_KIND_NUM_BOOL,
                                           MESH_PRECISION_EXACT,
                                           &mesh_bounds_module,
                                           false}};
static MeshApiStatus bounds_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                  const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    bool empty = !strcmp(r->operation_id, "bounds.is_empty"),
         endpoint = !strcmp(r->operation_id, "bounds.endpoint"), dot = !strcmp(r->operation_id, "bounds.dot"),
         affine = !strcmp(r->operation_id, "bounds.affine"),
         intersect = !strcmp(r->operation_id, "bounds.intersect");
    size_t n = affine ? in[0]->layout[MESH_BOUNDS_COLUMNS] : in[0]->layout[MESH_BOUNDS_ROWS],
           rows = affine ? in[0]->layout[MESH_BOUNDS_ROWS]
                  : dot  ? 1
                         : n,
           bits = in[0]->info.coefficient_bits_upper, ops;
    MeshDomain d = in[0]->info.domain;
    if (empty) {
        if (req->attr_count)
            return MESH_INVALID;
        *out = mesh_native_scalar_metadata(MESH_DOMAIN_BOOL, 1);
    } else if (endpoint) {
        const MeshAttr *a = mesh_native_attr(req, "axis", MESH_ATTR_U64),
                       *u = mesh_native_attr(req, "upper", MESH_ATTR_BOOL);
        if (req->attr_count != 2 || !a || !u || a->as.u64 >= n)
            return MESH_INVALID;
        *out = mesh_native_scalar_metadata(d, bits);
    } else {
        if (req->attr_count || in[1]->layout[MESH_BOUNDS_ROWS] != n || in[1]->info.domain != d)
            return MESH_INVALID;
        size_t result_bits;
        if (d == MESH_DOMAIN_INTERVAL) {
            result_bits = bits = 64;
        } else if (intersect) {
            /* Intersection copies endpoints. Rational comparisons may
             * cross-multiply, so keep a separate bound for their work. */
            const size_t other_bits = in[1]->info.coefficient_bits_upper;
            result_bits = bits > other_bits ? bits : other_bits;
            if (!mesh_api_mul_size(result_bits, 2, &bits))
                return MESH_RANGE;
        } else {
            if (!mesh_api_add_size(bits, in[1]->info.coefficient_bits_upper, &bits) ||
                !mesh_api_add_size(bits, 2, &bits) || !mesh_api_add_size(n, 1, &ops) ||
                !mesh_api_mul_size(bits, ops, &bits))
                return MESH_RANGE;
            result_bits = bits;
        }
        MeshApiStatus s = metadata(MESH_KIND_BOX, d, rows, 0, result_bits, out);
        if (s != MESH_OK)
            return s;
    }
    size_t sw, ss, heap;
    if (!mesh_num_bound(d, bits, &sw, &ss) || !mesh_api_add_size(n, 1, &ops) ||
        !mesh_api_add_size(rows, 1, &heap) || !mesh_api_mul_size(ops, heap, &ops) ||
        !mesh_api_mul_size(ops, sw, &bound->work) || !mesh_api_mul_size(bound->work, 32, &bound->work) ||
        !mesh_api_add_size(bound->work, 4096, &bound->work) || !mesh_num_heap_bound(d, bits, 16, &heap) ||
        !mesh_api_add_size(out->retained_bytes, ss, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, heap, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}
/* Choose extrema of an enclosing interval product; Q comparison is exact. */
static MeshApiStatus extreme(MeshContext *ctx, MeshDomain d, MeshNum *current, const MeshNum *candidate,
                             bool lower, bool first)
{
    int cmp = 0;
    MeshApiStatus s = MESH_OK;
    if (!first) {
        if (d == MESH_DOMAIN_INTERVAL) {
            double x = lower ? candidate->interval.lower : candidate->interval.upper,
                   y = lower ? current->interval.lower : current->interval.upper;
            cmp = (x > y) - (x < y);
        } else
            s = compare(ctx, d, candidate, current, &cmp);
    }
    if (s == MESH_OK && (first || (lower ? cmp < 0 : cmp > 0))) {
        MeshNum x = {0};
        s = mesh_num_copy(ctx, candidate, &x);
        if (s == MESH_OK) {
            mesh_num_clear(ctx, current);
            *current = x;
        }
    }
    return s;
}
static MeshApiStatus sum_inplace(MeshContext *ctx, MeshDomain d, MeshNum *a, const MeshNum *b)
{
    MeshNum tmp = {0};
    MeshApiStatus s = mesh_num_add(ctx, d, a, b, &tmp);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, a);
        *a = tmp;
    }
    return s;
}
static MeshApiStatus bounds_run(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = bounds_probe(r, im, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    bool endpoint = !strcmp(r->operation_id, "bounds.endpoint"),
         empty = !strcmp(r->operation_id, "bounds.is_empty");
    bool intersect = !strcmp(r->operation_id, "bounds.intersect"),
         affine = !strcmp(r->operation_id, "bounds.affine");
    if (endpoint && im[0]->layout[MESH_BOUNDS_EMPTY])
        return MESH_INVALID;
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    MeshNum lo = {0}, hi = {0}, prod = {0}, emin = {0}, emax = {0};
    MeshDomain d = im[0]->info.domain;
    if (endpoint) {
        const MeshAttr *axis = mesh_native_attr(req, "axis", MESH_ATTR_U64),
                       *upper = mesh_native_attr(req, "upper", MESH_ATTR_BOOL);
        size_t i = (size_t)axis->as.u64 + (upper->as.boolean ? im[0]->layout[MESH_BOUNDS_ROWS] : 0);
        s = mesh_native_number(ctx, d, &nums(in[0])[i], &v);
        goto done;
    }
    if (empty) {
        s = mesh_num_i64(ctx, MESH_DOMAIN_BOOL, im[0]->layout[MESH_BOUNDS_EMPTY] ? 1 : 0, &lo);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, MESH_DOMAIN_BOOL, &lo, &v);
        goto done;
    }
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s != MESH_OK)
        goto done;
    size_t n = affine ? im[0]->layout[MESH_BOUNDS_COLUMNS] : im[0]->layout[MESH_BOUNDS_ROWS],
           rows = meta.layout[MESH_BOUNDS_ROWS];
    if (im[0]->layout[MESH_BOUNDS_EMPTY] || im[1]->layout[MESH_BOUNDS_EMPTY]) {
        v->meta.layout[MESH_BOUNDS_EMPTY] = 1;
        goto done;
    }
    if (intersect) {
        for (size_t i = 0; i < n; i++) {
            int cmp;
            s = compare(ctx, d, &nums(in[0])[i], &nums(in[1])[i], &cmp);
            if (s != MESH_OK)
                goto done;
            const MeshNum *l = cmp >= 0 ? &nums(in[0])[i] : &nums(in[1])[i];
            s = compare(ctx, d, &nums(in[0])[n + i], &nums(in[1])[n + i], &cmp);
            if (s != MESH_OK)
                goto done;
            const MeshNum *h = cmp <= 0 ? &nums(in[0])[n + i] : &nums(in[1])[n + i];
            s = compare(ctx, d, l, h, &cmp);
            if (s != MESH_OK)
                goto done;
            if (cmp > 0) {
                v->meta.layout[MESH_BOUNDS_EMPTY] = 1;
                goto done;
            }
            s = mesh_num_copy(ctx, l, &nums(v)[i]);
            if (s == MESH_OK)
                s = mesh_num_copy(ctx, h, &nums(v)[n + i]);
            if (s != MESH_OK)
                goto done;
        }
        goto done;
    }
    for (size_t i = 0; i < rows; i++) {
        if (affine) {
            s = mesh_num_copy(ctx, &nums(in[0])[rows * n + i], &lo);
            if (s == MESH_OK)
                s = mesh_num_copy(ctx, &nums(in[0])[rows * n + i], &hi);
        } else {
            s = mesh_num_i64(ctx, d, 0, &lo);
            if (s == MESH_OK)
                s = mesh_num_i64(ctx, d, 0, &hi);
        }
        if (s != MESH_OK)
            goto done;
        for (size_t j = 0; j < n; j++) {
            const MeshNum *al = affine ? &nums(in[0])[i * n + j] : &nums(in[0])[j];
            const MeshNum *ah = affine ? al : &nums(in[0])[n + j];
            const MeshNum *bl = &nums(in[1])[j], *bh = &nums(in[1])[n + j];
            const MeshNum *aa[] = {al, al, ah, ah}, *bb[] = {bl, bh, bl, bh};
            for (size_t k = 0; k < 4; k++) {
                s = mesh_num_mul(ctx, d, aa[k], bb[k], &prod);
                if (s != MESH_OK)
                    goto done;
                s = extreme(ctx, d, &emin, &prod, true, k == 0);
                if (s == MESH_OK)
                    s = extreme(ctx, d, &emax, &prod, false, k == 0);
                mesh_num_clear(ctx, &prod);
                if (s != MESH_OK)
                    goto done;
            }
            s = sum_inplace(ctx, d, &lo, &emin);
            if (s == MESH_OK)
                s = sum_inplace(ctx, d, &hi, &emax);
            mesh_num_clear(ctx, &emin);
            mesh_num_clear(ctx, &emax);
            if (s != MESH_OK)
                goto done;
        }
        if (d == MESH_DOMAIN_INTERVAL) {
            lo.interval.upper = lo.interval.lower;
            hi.interval.lower = hi.interval.upper;
        }
        nums(v)[i] = lo;
        memset(&lo, 0, sizeof lo);
        nums(v)[rows + i] = hi;
        memset(&hi, 0, sizeof hi);
    }
done:
    mesh_num_clear(ctx, &lo);
    mesh_num_clear(ctx, &hi);
    mesh_num_clear(ctx, &prod);
    mesh_num_clear(ctx, &emin);
    mesh_num_clear(ctx, &emax);
    if (s == MESH_OK) {
        *out = v;
        v = NULL;
    }
    if (v)
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}
const MeshNativeModule mesh_bounds_module = {
    routes, sizeof routes / sizeof routes[0], bounds_import, bounds_probe, bounds_run, NULL, NULL, bounds_destroy, NULL};
