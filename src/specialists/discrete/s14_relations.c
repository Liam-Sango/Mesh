/* S14 — semiring relation chains. */
/* Compose rectangular transition matrices over a semiring. Natural entries count weighted paths
 * with multiplicity. Match intermediate state labels in order. Power needs matching row and
 * column spaces. Use positive infinity for an absent min-plus edge. */
/* Multiplying m×n and n×p matrices uses O(mnp) scalar operations. Binary powering uses
 * O(log(T+1)) matrix products for exponent T. */

#include "specialists/discrete/discrete_module.h"

RelationView mesh_discrete_relation_view(const MeshValue *v)
{
    RelationView x = {0};
    x.m = v->meta.layout[MESH_RELATION_ROWS];
    x.n = v->meta.layout[MESH_RELATION_COLUMNS];
    x.rows = v->data.native.payload;
    x.cols = x.rows + x.m;
    x.a = (MeshNum *)(void *)(x.cols + x.n);
    return x;
}

static bool relation_size(size_t m, size_t n, size_t *bytes)
{
    size_t ids, cells;
    if (!mesh_api_add_size(m, n, &ids) || !mesh_api_mul_size(ids, 8, &ids) ||
        !mesh_api_mul_size(m, n, &cells) || !mesh_api_mul_size(cells, sizeof(MeshNum), &cells) ||
        !mesh_api_add_size(ids, cells, bytes) || !mesh_api_add_size(*bytes, 8, bytes))
        return false;
    return true;
}

static bool relation_domain(MeshDomain d)
{
    return d == MESH_DOMAIN_BOOL || d == MESH_DOMAIN_NAT || d == MESH_DOMAIN_Q || d == MESH_DOMAIN_MINPLUS;
}

MeshApiStatus mesh_discrete_import_relation(MeshContext *ctx, const void *arg, size_t size, MeshValue **out)
{
    if (size != sizeof(MeshRelationInput))
        return MESH_INVALID;
    const MeshRelationInput *x = arg;
    if (!relation_domain(x->domain))
        return MESH_UNSUPPORTED;
    size_t cells, bytes, scan, work, sw, ss, live, heap, bits = 1;
    if (!mesh_api_mul_size(x->rows, x->cols, &cells) || !relation_size(x->rows, x->cols, &bytes) ||
        !mesh_api_add_size(cells, x->rows, &scan) || !mesh_api_add_size(scan, x->cols, &scan))
        return MESH_RANGE;
    if ((x->rows && !x->row_ids) || (x->cols && !x->col_ids) || (cells && !x->entries))
        return MESH_INVALID;
    MeshApiStatus s = mesh_api_charge(ctx, scan);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < cells; i++) {
        const MeshNumberInput *v = &x->entries[i];
        if (v->positive_infinity) {
            if (x->domain != MESH_DOMAIN_MINPLUS)
                return MESH_INVALID;
            continue;
        }
        if (x->domain == MESH_DOMAIN_Q && v->numerator.sign < 0)
            return MESH_INVALID;
        const MeshIntegerInput *parts[] = {&v->numerator, &v->denominator};
        for (size_t part = 0; part < 2; part++) {
            size_t limbs = parts[part]->limb_count;
            if (limbs && !parts[part]->limbs)
                return MESH_INVALID;
            size_t b = 0;
            if (limbs) {
                if (!mesh_api_mul_size(limbs - 1, 32, &b))
                    return MESH_RANGE;
                uint32_t high = parts[part]->limbs[limbs - 1];
                while (high) {
                    if (!mesh_api_add_size(b, 1, &b))
                        return MESH_RANGE;
                    high >>= 1;
                }
            }
            if (b > bits)
                bits = b;
        }
    }
    if (!mesh_num_bound(x->domain, bits, &sw, &ss) || !mesh_api_mul_size(sw, cells + 1, &work) ||
        (x->domain == MESH_DOMAIN_Q && (!mesh_api_mul_size(cells, RELATION_DENOMINATOR_WORK, &scan) ||
                                        !mesh_api_add_size(work, scan, &work))) ||
        !mesh_api_add_size(work, bytes, &work) || !mesh_api_mul_size(x->rows, x->rows, &scan) ||
        !mesh_api_add_size(work, scan, &work) || !mesh_api_mul_size(x->cols, x->cols, &scan) ||
        !mesh_api_add_size(work, scan, &work) || !mesh_api_add_size(work, 4096, &work))
        return MESH_RANGE;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_RELATION, bytes, x->cols, 0);
    meta.layout[MESH_RELATION_ROWS] = x->rows;
    meta.layout[MESH_RELATION_COLUMNS] = x->cols;
    meta.info.domain = x->domain;
    meta.info.coefficient_bits_upper = bits;
    if ((s = mesh_api_check_metadata(ctx, &meta)) != MESH_OK)
        return s;
    if (!mesh_num_heap_bound(x->domain, bits, cells, &heap) ||
        !mesh_api_add_size(meta.retained_bytes, heap, &meta.retained_bytes) ||
        !mesh_api_add_size(heap, bytes, &live) || !mesh_api_add_size(live, ss, &live) ||
        !mesh_api_add_size(live, 4096, &live))
        return MESH_RANGE;
    if ((s = mesh_api_admit(ctx, work, live)) != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, work)) != MESH_OK)
        return s;
    if (!mesh_discrete_unique_ids(x->row_ids, x->rows) || !mesh_discrete_unique_ids(x->col_ids, x->cols)) {
        s = MESH_INVALID;
        goto done;
    }
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, bytes, &v);
    if (s != MESH_OK)
        goto done;
    RelationView z = mesh_discrete_relation_view(v);
    if (x->rows)
        memcpy(z.rows, x->row_ids, x->rows * 8);
    if (x->cols)
        memcpy(z.cols, x->col_ids, x->cols * 8);
    MeshDenominatorBound denominators = {.lcm = 1};
    size_t magnitude = 0;
    for (size_t i = 0; i < cells; i++) {
        s = mesh_num_import(ctx, x->domain, &x->entries[i], &z.a[i]);
        if (s == MESH_OK && x->domain == MESH_DOMAIN_Q) {
            /* At most two word-sized logarithms and one Euclidean GCD. */
            s = mesh_api_charge(ctx, RELATION_DENOMINATOR_WORK);
            if (s == MESH_OK) {
                const MeshNum numerator = {.numerator = z.a[i].numerator};
                const size_t width = mesh_num_bits(MESH_DOMAIN_Q, &numerator);
                if (width > magnitude)
                    magnitude = width;
                mesh_num_denominator_add(&denominators, &z.a[i]);
            }
        }
        if (s != MESH_OK) {
            mesh_value_release(v);
            goto done;
        }
    }
    if (x->domain == MESH_DOMAIN_Q) {
        v->meta.layout[RELATION_MAGNITUDE] = magnitude;
        v->meta.layout[RELATION_DENOMINATOR] = mesh_num_denominator_log2(denominators);
    }
    *out = v;
done:
    mesh_api_end_kernel(ctx);
    return s;
}

static bool relation_growth(MeshDomain d, size_t w, size_t a, size_t b, size_t *out)
{
    size_t t;
    if (d == MESH_DOMAIN_BOOL) {
        *out = 1;
        return true;
    }
    if (!mesh_api_add_size(a, b, &t))
        return false;
    /* Summing w integer products adds at most ceil(log2(w)) bits.
     * Min-plus adds two rationals per candidate and then selects one. */
    if (d == MESH_DOMAIN_NAT)
        return mesh_api_add_size(t, mesh_api_ceil_log2(w), out);
    if (d == MESH_DOMAIN_MINPLUS)
        return mesh_api_add_size(t, 1, out);
    return mesh_api_add_size(t, 2, &t) && mesh_api_mul_size(t, w ? w : 1, &t) &&
           mesh_api_mul_size(t, 2, &t) && mesh_api_add_size(t, 2, out);
}

static RelationWidth relation_width(const MeshMetadata *meta)
{
    return (RelationWidth){meta->info.coefficient_bits_upper, meta->layout[RELATION_MAGNITUDE],
                           meta->layout[RELATION_DENOMINATOR]};
}

static bool relation_product_width(MeshDomain domain, size_t inner, RelationWidth left, RelationWidth right,
                                   RelationWidth *out, size_t *work_bits)
{
    size_t generic;
    if (!relation_growth(domain, inner, left.bits, right.bits, &generic))
        generic = SIZE_MAX;
    *out = (RelationWidth){.bits = generic};
    size_t temporary = generic;
    if (domain == MESH_DOMAIN_Q) {
        size_t magnitude, denominator, common_bits, unreduced;
        if (!inner) {
            out->bits = temporary = 1;
        } else if (mesh_api_add_size(left.magnitude, right.magnitude, &magnitude) &&
                   mesh_api_add_size(magnitude, mesh_api_ceil_log2(inner), &magnitude) &&
                   mesh_api_add_size(left.denominator, right.denominator, &denominator) &&
                   mesh_api_add_size(magnitude ? magnitude : 1, denominator, &common_bits)) {
            out->magnitude = magnitude;
            out->denominator = denominator;
            if (common_bits < out->bits)
                out->bits = common_bits;
            /* Adding reduced partial operands can cross-multiply their
             * denominators before reducing the result. */
            if (mesh_api_add_size(common_bits, denominator, &unreduced) && unreduced < temporary)
                temporary = unreduced;
        } else {
            /* Preserve the independent per-product bound on overflow. */
            out->magnitude = out->bits;
            out->denominator = SIZE_MAX;
        }
    }
    if (temporary > *work_bits)
        *work_bits = temporary;
    return out->bits != SIZE_MAX && temporary != SIZE_MAX;
}

MeshApiStatus mesh_discrete_probe_relation(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    size_t m = in[0]->layout[MESH_RELATION_ROWS], n = in[0]->layout[MESH_RELATION_COLUMNS], cols = n,
           inner = n, bits = in[0]->info.coefficient_bits_upper, work_bits = 0, bytes, work, sw, ss, cells,
           ops = 1, heap, live;
    MeshDomain d = in[0]->info.domain;
    RelationWidth width = relation_width(in[0]);
    bool power = !strcmp(r->operation_id, "relation.power"),
         endpoint = !strcmp(r->operation_id, "relation.endpoint");
    uint64_t exponent = 1;
    if (power) {
        const MeshAttr *a = mesh_native_attr(req, "power", MESH_ATTR_U64);
        if (req->attr_count != 1 || !a || m != n)
            return MESH_INVALID;
        exponent = a->as.u64;
        RelationWidth base = width, result = {.bits = 1, .magnitude = 1};
        uint64_t t = exponent;
        while (t) {
            if (t & 1) {
                if (!relation_product_width(d, n, result, base, &result, &work_bits))
                    return MESH_RANGE;
                if (result.bits > bits)
                    bits = result.bits;
                ++ops;
            }
            t >>= 1;
            if (t) {
                if (!relation_product_width(d, n, base, base, &base, &work_bits))
                    return MESH_RANGE;
                if (base.bits > bits)
                    bits = base.bits;
                ++ops;
            }
        }
        width = result;
    } else if (endpoint && !req->attr_count) {
        *out = *in[0];
        bound->work = 1;
        bound->live_bytes = 0;
        return MESH_OK;
    } else if (endpoint) {
        const MeshAttr *a = mesh_native_attr(req, "row", MESH_ATTR_U64),
                       *b = mesh_native_attr(req, "col", MESH_ATTR_U64);
        if (req->attr_count != 2 || !a || !b || a->as.u64 >= m || b->as.u64 >= n)
            return MESH_INVALID;
    } else {
        if (req->attr_count || n != in[1]->layout[MESH_RELATION_ROWS] || d != in[1]->info.domain)
            return MESH_INVALID;
        cols = in[1]->layout[MESH_RELATION_COLUMNS];
        if (!relation_product_width(d, n, width, relation_width(in[1]), &width, &work_bits))
            return MESH_RANGE;
        bits = width.bits;
    }
    if (endpoint) {
        size_t words = bits / 32 + (bits % 32 != 0);
        if (!mesh_api_mul_size(words, 8, &bytes) || !mesh_api_add_size(bytes, sizeof(MeshNum), &bytes))
            return MESH_RANGE;
        *out = mesh_api_metadata(mesh_num_kind(d), bytes, 0, 0);
        out->info.domain = d;
        out->info.coefficient_bits_upper = bits;
        if (!mesh_num_heap_bound(d, bits, 1, &heap) ||
            !mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ||
            !mesh_num_bound(d, bits, &sw, &ss) || !mesh_api_mul_size(sw, 2, &work) ||
            !mesh_api_add_size(work, 4096, &work) || !mesh_api_add_size(ss, bytes, &live) ||
            !mesh_api_add_size(live, heap, &live) || !mesh_api_add_size(live, 4096, &live))
            return MESH_RANGE;
        bound->work = work;
        bound->live_bytes = live;
        return MESH_OK;
    } else {
        if (!relation_size(m, cols, &bytes))
            return MESH_RANGE;
        *out = mesh_api_metadata(MESH_KIND_RELATION, bytes, cols, 0);
        out->layout[MESH_RELATION_ROWS] = m;
        out->layout[MESH_RELATION_COLUMNS] = cols;
        out->info.domain = d;
        out->info.coefficient_bits_upper = bits;
        if (d == MESH_DOMAIN_Q) {
            out->layout[RELATION_MAGNITUDE] = width.magnitude;
            out->layout[RELATION_DENOMINATOR] = width.denominator;
        }
        if (!mesh_api_mul_size(m, cols, &cells) || !mesh_num_heap_bound(d, bits, cells, &heap) ||
            !mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes))
            return MESH_RANGE;
    }
    if (work_bits < bits)
        work_bits = bits;
    if (!mesh_api_mul_size(m, cols, &cells) || !mesh_api_mul_size(cells, inner ? inner : 1, &work) ||
        !mesh_api_mul_size(work, ops, &work) || !mesh_num_bound(d, work_bits, &sw, &ss) ||
        !mesh_api_mul_size(work, sw, &work) || !mesh_api_mul_size(work, 4, &work) ||
        !mesh_api_add_size(work, bytes, &work) || !mesh_api_add_size(work, 4096, &work) ||
        !mesh_num_heap_bound(d, bits, cells, &heap) || !mesh_api_mul_size(cells, sizeof(MeshNum), &live) ||
        !mesh_api_add_size(live, heap, &live) || !mesh_api_mul_size(live, 8, &live) ||
        !mesh_api_add_size(live, bytes, &live) || !mesh_api_add_size(live, ss, &live) ||
        !mesh_api_add_size(live, 4096, &live))
        return MESH_RANGE;
    bound->work = work;
    bound->live_bytes = live;
    return MESH_OK;
}

static MeshApiStatus relation_zero(MeshContext *ctx, MeshDomain d, MeshNum *out)
{
    if (d == MESH_DOMAIN_MINPLUS) {
        MeshNumberInput x = {.positive_infinity = true};
        return mesh_num_import(ctx, d, &x, out);
    }
    return mesh_num_u64(ctx, d, 0, out);
}

static MeshApiStatus relation_one(MeshContext *ctx, MeshDomain d, MeshNum *out)
{
    return mesh_num_u64(ctx, d, d == MESH_DOMAIN_MINPLUS ? 0 : 1, out);
}

static MeshApiStatus relation_mul(MeshContext *ctx, MeshDomain d, const MeshNum *a, const MeshNum *b,
                                  size_t m, size_t n, size_t p, MeshNum *out)
{
    MeshApiStatus s = MESH_OK;
    for (size_t i = 0; s == MESH_OK && i < m; i++)
        for (size_t j = 0; s == MESH_OK && j < p; j++) {
            MeshNum acc = {0};
            s = relation_zero(ctx, d, &acc);
            for (size_t k = 0; s == MESH_OK && k < n; k++) {
                MeshNum prod = {0}, next = {0};
                s = mesh_num_mul(ctx, d, &a[i * n + k], &b[k * p + j], &prod);
                if (s == MESH_OK)
                    s = mesh_num_add(ctx, d, &acc, &prod, &next);
                mesh_num_clear(ctx, &prod);
                mesh_num_clear(ctx, &acc);
                acc = next;
            }
            if (s == MESH_OK)
                out[i * p + j] = acc;
            else
                mesh_num_clear(ctx, &acc);
        }
    return s;
}

static void clear_cells(MeshContext *ctx, MeshNum *a, size_t n)
{
    for (size_t i = 0; i < n; i++)
        mesh_num_clear(ctx, &a[i]);
}

MeshApiStatus mesh_discrete_run_relation(MeshContext *ctx, const MeshBuiltinRoute *r,
                                         const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *mi[2] = {&in[0]->meta, NULL};
    if (r->input_count == 2)
        mi[1] = &in[1]->meta;
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_discrete_probe_relation(r, mi, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    if ((s = mesh_api_admit(ctx, bound.work, bound.live_bytes)) != MESH_OK)
        return s;
    if ((s = mesh_api_begin_kernel(ctx, bound.work)) != MESH_OK)
        return s;
    RelationView x = mesh_discrete_relation_view(in[0]);
    MeshDomain d = in[0]->meta.info.domain;
    bool endpoint = !strcmp(r->operation_id, "relation.endpoint"),
         power = !strcmp(r->operation_id, "relation.power");
    if (endpoint && !req->attr_count) {
        s = mesh_value_retain((MeshValue *)in[0]);
        if (s == MESH_OK)
            *out = (MeshValue *)in[0];
        goto done;
    }
    if (endpoint) {
        size_t row = (size_t)mesh_native_attr(req, "row", MESH_ATTR_U64)->as.u64,
               col = (size_t)mesh_native_attr(req, "col", MESH_ATTR_U64)->as.u64;
        s = mesh_native_number(ctx, d, &x.a[row * x.n + col], out);
        goto done;
    }
    RelationView y = power ? x : mesh_discrete_relation_view(in[1]);
    if (x.n && memcmp(x.cols, y.rows, x.n * 8)) {
        s = MESH_INVALID;
        goto done;
    }
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s != MESH_OK)
        goto done;
    RelationView z = mesh_discrete_relation_view(v);
    if (z.m)
        memcpy(z.rows, x.rows, z.m * 8);
    if (z.n)
        memcpy(z.cols, y.cols, z.n * 8);
    if (!power)
        s = relation_mul(ctx, d, x.a, y.a, x.m, x.n, y.n, z.a);
    else {
        size_t cells = x.m * x.n, bytes = cells * sizeof(MeshNum);
        MeshNum *base = NULL, *tmp = NULL;
        if (bytes) {
            base = mesh_api_alloc_storage(ctx, bytes, &s);
            if (s != MESH_OK)
                goto power_done;
        }
        if (bytes)
            memset(base, 0, bytes);
        if (bytes) {
            tmp = mesh_api_alloc_storage(ctx, bytes, &s);
            if (s != MESH_OK)
                goto power_done;
        }
        if (bytes)
            memset(tmp, 0, bytes);
        for (size_t i = 0; s == MESH_OK && i < cells; i++) {
            s = mesh_num_copy(ctx, &x.a[i], &base[i]);
            if (s == MESH_OK)
                s = (i / x.n == i % x.n) ? relation_one(ctx, d, &z.a[i]) : relation_zero(ctx, d, &z.a[i]);
        }
        uint64_t e = mesh_native_attr(req, "power", MESH_ATTR_U64)->as.u64;
        while (s == MESH_OK && e) {
            if (e & 1) {
                s = relation_mul(ctx, d, z.a, base, x.n, x.n, x.n, tmp);
                if (s != MESH_OK)
                    break;
                clear_cells(ctx, z.a, cells);
                if (bytes) {
                    memcpy(z.a, tmp, bytes);
                    memset(tmp, 0, bytes);
                }
            }
            e >>= 1;
            if (e) {
                s = relation_mul(ctx, d, base, base, x.n, x.n, x.n, tmp);
                if (s != MESH_OK)
                    break;
                clear_cells(ctx, base, cells);
                if (bytes) {
                    memcpy(base, tmp, bytes);
                    memset(tmp, 0, bytes);
                }
            }
        }
    power_done:
        if (tmp) {
            clear_cells(ctx, tmp, cells);
            mesh_api_free(ctx, tmp, bytes);
        }
        if (base) {
            clear_cells(ctx, base, cells);
            mesh_api_free(ctx, base, bytes);
        }
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
done:
    mesh_api_end_kernel(ctx);
    return s;
}
