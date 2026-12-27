/* S16 — repeated product factors. */
/* Store one local table for each range of identical axes. Evaluate using coordinate
 * multiplicities. Counts in each group must sum to its repeat count. Contraction requires
 * aligned groups. An empty product equals one. */
/* For g groups of arity at most d and repeat count at most m, powering costs O(g d (1+log(m+1)))
 * scalar operations. Exact coefficients can grow with m. */

#include "specialists/algebra/separated_module.h"

enum { MESH_GROUPED_ENTRIES = 1 };

MeshApiStatus mesh_separated_import_grouped(MeshContext *ctx, const void *p, size_t sz, MeshValue **out)
{
    MeshDomain domain = MESH_DOMAIN_Z;
    const MeshAxisGroup *input_groups;
    const int64_t *ic = NULL;
    const MeshNumberInput *nc = NULL;
    size_t g, c;
    if (sz == sizeof(MeshGroupedProductI64Input)) {
        const MeshGroupedProductI64Input *x = p;
        g = x->group_count;
        c = x->coefficient_count;
        input_groups = x->groups;
        ic = x->coefficients;
    } else if (sz == sizeof(MeshGroupedProductInput)) {
        const MeshGroupedProductInput *x = p;
        domain = x->domain;
        g = x->group_count;
        c = x->coefficient_count;
        input_groups = x->groups;
        nc = x->coefficients;
    } else
        return MESH_INVALID;
    size_t sum = 0, gb, fb, bytes, scan;
    uint64_t axes = 0;
    if ((!mesh_separated_supported(domain) || domain == MESH_DOMAIN_MINPLUS) || (g && !input_groups) ||
        (c && !ic && !nc))
        return MESH_INVALID;
    if (!mesh_api_mul_size(g, g, &scan) || !mesh_api_add_size(scan, c, &scan) ||
        !mesh_api_add_size(scan, 1, &scan))
        return MESH_RANGE;
    MeshValue *v = NULL;
    MeshApiStatus s = mesh_api_charge(ctx, scan);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < g; i++) {
        MeshAxisGroup a = input_groups[i];
        if (!a.arity || a.arity > SIZE_MAX || (a.count && a.count - 1 > UINT64_MAX - a.id_base) ||
            axes > UINT64_MAX - a.count || !mesh_api_add_size(sum, (size_t)a.arity, &sum)) {
            s = MESH_INVALID;
            goto done;
        }
        axes += a.count;
        for (size_t j = 0; j < i; j++) {
            MeshAxisGroup b = input_groups[j];
            /* The final axis may be UINT64_MAX, so compare inclusive ends. */
            if (a.count && b.count && a.id_base <= b.id_base + (b.count - 1) &&
                b.id_base <= a.id_base + (a.count - 1)) {
                s = MESH_INVALID;
                goto done;
            }
        }
    }
    if (sum != c) {
        s = MESH_INVALID;
        goto done;
    }
    if (!mesh_api_mul_size(g, sizeof(MeshAxisGroup), &gb) || !mesh_api_mul_size(sum, sizeof(MeshNum), &fb) ||
        !mesh_api_add_size(gb, fb, &bytes)) {
        s = MESH_RANGE;
        goto done;
    }
    MeshMetadata m = mesh_api_metadata(MESH_KIND_GROUPED_PRODUCT, bytes, axes, g);
    m.layout[MESH_AXIS_GROUP_COUNT] = g;
    m.layout[MESH_GROUPED_ENTRIES] = sum;
    m.layout[MESH_PRODUCT_CAPACITY] = 1;
    m.layout[MESH_PRODUCT_STRIDE] = sum;
    m.info.domain = domain;
    m.info.guarantee = domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    m.info.coefficient_bits_upper = 0;
    s = mesh_api_check_metadata(ctx, &m);
    if (s != MESH_OK)
        goto done;
    s = mesh_native_new(ctx, &m, bytes, &v);
    if (s != MESH_OK)
        goto done;
    if (g)
        memcpy(mesh_separated_groups(v), input_groups, gb);
    for (size_t i = 0; i < sum; i++) {
        s = ic ? mesh_num_i64(ctx, domain, ic[i], &mesh_separated_group_factors(v)[i])
               : mesh_num_import(ctx, domain, &nc[i], &mesh_separated_group_factors(v)[i]);
        if (s != MESH_OK)
            goto done;
        size_t bit = mesh_num_bits(domain, &mesh_separated_group_factors(v)[i]);
        if (bit > v->meta.info.coefficient_bits_upper)
            v->meta.info.coefficient_bits_upper = bit;
    }
    s = mesh_separated_actual_retained(v, mesh_separated_group_factors(v), sum);
    if (s != MESH_OK)
        goto done;
    *out = v;
    v = NULL;
done:
    if (v)
        mesh_value_release(v);
    return s;
}

MeshApiStatus mesh_separated_probe_grouped(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    size_t g = in[0]->layout[MESH_AXIS_GROUP_COUNT], sum = in[0]->layout[MESH_GROUPED_ENTRIES],
           bits, work, sw, ss;
    const MeshDomain domain = in[0]->info.domain;
    const bool contract = r->input_count == 2;
    const bool evaluate = !strcmp(r->operation_id, "function.evaluate_counts");
    if (evaluate) {
        const MeshAttr *a = mesh_native_attr(req, "counts", MESH_ATTR_U64_LIST);
        if (!a || req->attr_count != 1 || a->as.u64_list.length != sum || (sum && !a->as.u64_list.data))
            return MESH_INVALID;
    } else if (req->attr_count)
        return MESH_INVALID;
    if (contract && (g != in[1]->layout[MESH_AXIS_GROUP_COUNT] ||
                     sum != in[1]->layout[MESH_GROUPED_ENTRIES] || domain != in[1]->info.domain))
        return MESH_INVALID;
    if (domain == MESH_DOMAIN_BOOL)
        bits = 1;
    else if (domain == MESH_DOMAIN_INTERVAL)
        bits = 64;
    else if (evaluate) {
        const uint64_t axes = in[0]->info.logical_axis_count;
        const size_t factor_bits = in[0]->info.coefficient_bits_upper;
        /* Each valid count list selects exactly one factor per axis.
         * Products of signed units and zeros retain one-bit width. */
        bits = 1;
        if (axes && factor_bits > 1 &&
            (axes > SIZE_MAX || !mesh_api_mul_size((size_t)axes, factor_bits, &bits)))
            return MESH_RANGE;
    } else {
        size_t factor_bits = in[0]->info.coefficient_bits_upper;
        /* A local contraction multiplies coefficients from both operands. */
        if (in[0]->info.logical_axis_count > SIZE_MAX ||
            (contract && !mesh_api_add_size(factor_bits, in[1]->info.coefficient_bits_upper, &factor_bits)) ||
            !mesh_api_add_size(factor_bits, 65 * r->input_count, &bits) ||
            !mesh_api_mul_size(bits, (size_t)in[0]->info.logical_axis_count, &bits) ||
            !mesh_api_add_size(bits, 64 * r->input_count, &bits))
            return MESH_RANGE;
    }
    if (domain == MESH_DOMAIN_Q && !evaluate &&
        (!mesh_api_add_size(sum, 1, &sw) || !mesh_api_mul_size(bits, sw, &bits)))
        return MESH_RANGE;
    size_t power_ops = 2;
    uint64_t repeats = domain == MESH_DOMAIN_BOOL ? 0 : in[0]->info.logical_axis_count;
    while (repeats) {
        power_ops += 2;
        repeats >>= 1;
    }
    if (!mesh_num_bound(domain, bits, &sw, &ss) || !mesh_api_add_size(sum, g, &work) ||
        !mesh_api_mul_size(work, power_ops + 4, &work) || !mesh_api_mul_size(work, sw, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_api_add_size(ss, 4096, &ss))
        return MESH_RANGE;
    *out = mesh_api_metadata(mesh_num_kind(domain), 0, 0, 0);
    out->info.domain = domain;
    out->info.guarantee = in[0]->info.guarantee;
    out->info.coefficient_bits_upper = bits;
    b->work = work;
    b->live_bytes = ss;
    return MESH_OK;
}

MeshApiStatus mesh_separated_run_grouped(MeshContext *ctx, const MeshBuiltinRoute *r,
                                         const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_separated_probe_grouped(r, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    const MeshValue *v = in[0], *w = r->input_count == 2 ? in[1] : NULL;
    size_t g = v->meta.layout[MESH_AXIS_GROUP_COUNT], off = 0;
    MeshDomain d = v->meta.info.domain;
    const MeshAttr *counts = mesh_native_attr(req, "counts", MESH_ATTR_U64_LIST);
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshNum total = {0}, local = {0}, power = {0}, tmp = {0};
    s = mesh_num_i64(ctx, d, 1, &total);
    if (s != MESH_OK)
        goto done;
    for (size_t i = 0; i < g; i++) {
        MeshAxisGroup a = mesh_separated_groups(v)[i];
        if (w) {
            MeshAxisGroup q = mesh_separated_groups(w)[i];
            if (a.id_base != q.id_base || a.count != q.count || a.arity != q.arity) {
                s = MESH_INVALID;
                goto done;
            }
        }
        if (counts) {
            uint64_t used = 0;
            for (size_t j = 0; j < (size_t)a.arity; j++) {
                uint64_t k = counts->as.u64_list.data[off + j];
                if (k > a.count - used) {
                    s = MESH_INVALID;
                    goto done;
                }
                used += k;
                s = mesh_num_pow(ctx, d, &mesh_separated_group_factors(v)[off + j], k, &power);
                if (s != MESH_OK)
                    goto done;
                s = mesh_separated_accumulate(ctx, d, &total, &power, true);
                mesh_num_clear(ctx, &power);
                if (s != MESH_OK)
                    goto done;
            }
            if (used != a.count) {
                s = MESH_INVALID;
                goto done;
            }
        } else {
            s = mesh_separated_identity(ctx, d, false, &local);
            if (s != MESH_OK)
                goto done;
            for (size_t j = 0; j < (size_t)a.arity; j++) {
                const MeshNum *x = &mesh_separated_group_factors(v)[off + j];
                if (w) {
                    s = mesh_num_mul(ctx, d, x, &mesh_separated_group_factors(w)[off + j], &tmp);
                    if (s != MESH_OK)
                        goto done;
                    x = &tmp;
                }
                s = mesh_separated_accumulate(ctx, d, &local, x, false);
                mesh_num_clear(ctx, &tmp);
                if (s != MESH_OK)
                    goto done;
            }
            s = mesh_num_pow(ctx, d, &local, a.count, &power);
            mesh_num_clear(ctx, &local);
            if (s != MESH_OK)
                goto done;
            s = mesh_separated_accumulate(ctx, d, &total, &power, true);
            mesh_num_clear(ctx, &power);
            if (s != MESH_OK)
                goto done;
        }
        off += (size_t)a.arity;
    }
    s = mesh_native_number(ctx, d, &total, out);
done:
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &local);
    mesh_num_clear(ctx, &power);
    mesh_num_clear(ctx, &tmp);
    mesh_api_end_kernel(ctx);
    return s;
}
