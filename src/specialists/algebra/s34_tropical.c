/* S34 — separated tropical optimization. */
/* Minimize a sum of independent local costs within each term and take the best term. Use the
 * positive infinity sentinel for infeasible choices. A witness requires a finite optimum. */
/* For at least one axis, R terms take O(R Σ d_i) comparisons and additions. A witness includes a
 * term index and one coordinate per axis. */

#include "specialists/algebra/separated_module.h"

MeshApiStatus mesh_separated_probe_tropical(const MeshBuiltinRoute *r, const MeshMetadata *in,
                                            const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    size_t n = in->layout[MESH_PRODUCT_AXES], rank = in->layout[MESH_PRODUCT_TERMS],
           sum = in->layout[MESH_PRODUCT_STRIDE], bits, work, sw, ss;
    bool eval = !strcmp(r->operation_id, "function.evaluate"), witness = false;
    if (eval) {
        const MeshAttr *a = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
        if (!a || req->attr_count != 1 || a->as.u64_list.length != n || (n && !a->as.u64_list.data))
            return MESH_INVALID;
    } else {
        const MeshAttr *mode = mesh_native_attr(req, "mode", MESH_ATTR_STRING);
        if (!mode || req->attr_count != 1 || !mode->as.string)
            return MESH_INVALID;
        if (!strcmp(mode->as.string, "min_with_witness"))
            witness = true;
        else if (strcmp(mode->as.string, "min"))
            return MESH_UNSUPPORTED;
    }
    /* A term sums one rational per axis, or one scalar on an axisless
     * input. A common denominator uses at most one factor per entry. */
    const size_t factor_count = n ? n : 1;
    if (!mesh_api_mul_size(in->info.coefficient_bits_upper, factor_count, &bits) ||
        !mesh_api_add_size(bits, mesh_api_ceil_log2(factor_count), &bits) ||
        !mesh_num_bound(MESH_DOMAIN_MINPLUS, bits, &sw, &ss) || !mesh_api_add_size(sum, n + 1, &work) ||
        !mesh_api_mul_size(work, rank + 1, &work) || !mesh_api_mul_size(work, sw, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_api_mul_size(n, 2 * sizeof(uint64_t), &n) ||
        !mesh_api_add_size(ss, n, &ss) || !mesh_api_add_size(ss, 4096, &ss))
        return MESH_RANGE;
    *out = mesh_api_metadata(witness ? MESH_KIND_TUPLE : MESH_KIND_NUM_MINPLUS, 0, 0, 0);
    /* A witness is a heterogeneous tuple. Only its first child is min-plus. */
    if (!witness)
        out->info.domain = MESH_DOMAIN_MINPLUS;
    out->info.coefficient_bits_upper = witness && bits < 64 ? 64 : bits;
    b->work = work;
    b->live_bytes = ss;
    return MESH_OK;
}

MeshApiStatus mesh_separated_run_tropical(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *v,
                                          const MeshRequest *req, MeshValue **out)
{
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_separated_probe_tropical(route, &v->meta, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    size_t n = v->meta.layout[MESH_PRODUCT_AXES], rank = v->meta.layout[MESH_PRODUCT_TERMS],
           sum = v->meta.layout[MESH_PRODUCT_STRIDE], bytes = 0, bestrow = 0;
    bool eval = !strcmp(route->operation_id, "function.evaluate"), have = false;
    const MeshAttr *ind = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
    const bool v2 = mesh_api_v2(ctx);
    s = mesh_api_admit_phase(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    if (!v2)
        s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    uint64_t *coords = NULL;
    MeshNum best = {0}, term = {0};
    MeshValue *scalar = NULL, *vector = NULL, *row = NULL;
    if (!eval && n) {
        if (!mesh_api_mul_size(n, 2 * sizeof(uint64_t), &bytes)) {
            s = MESH_RANGE;
            goto done;
        }
        s = mesh_api_alloc(ctx, bytes, (void **)&coords);
        if (s != MESH_OK)
            goto done;
    }
    mesh_api_work_stage(ctx, "tropical coordinates");
    if (eval)
        for (size_t k = 0; k < n; k++) {
            if (v2 && (s = mesh_api_charge(ctx, 2)) != MESH_OK)
                goto done;
            if (ind->as.u64_list.data[k] >= mesh_separated_arities(v)[k]) {
                s = MESH_INVALID;
                goto done;
            }
        }
    mesh_api_work_stage(ctx, "tropical terms");
    for (size_t r = 0; r < rank; r++) {
        if (v2 && (s = mesh_api_charge(ctx, 1)) != MESH_OK)
            goto done;
        s = mesh_num_i64(ctx, MESH_DOMAIN_MINPLUS, 0, &term);
        if (s != MESH_OK)
            goto done;
        size_t off = 0;
        if (!n) {
            s = mesh_separated_accumulate(ctx, MESH_DOMAIN_MINPLUS, &term,
                                          &mesh_separated_factors(v)[r * sum], true);
            if (s != MESH_OK)
                goto done;
        }
        for (size_t k = 0; k < n; k++) {
            if (v2 && (s = mesh_api_charge(ctx, 1)) != MESH_OK)
                goto done;
            size_t chosen = eval ? (size_t)ind->as.u64_list.data[k] : 0;
            if (!eval)
                for (size_t j = 1; j < (size_t)mesh_separated_arities(v)[k]; j++) {
                    if (v2 && (s = mesh_api_charge(ctx, 1)) != MESH_OK)
                        goto done;
                    int cmp;
                    s = mesh_num_compare(ctx, MESH_DOMAIN_MINPLUS,
                                         &mesh_separated_factors(v)[r * sum + off + j],
                                         &mesh_separated_factors(v)[r * sum + off + chosen], &cmp);
                    if (s != MESH_OK)
                        goto done;
                    if (cmp < 0)
                        chosen = j;
                }
            if (!eval)
                coords[n + k] = chosen;
            s = mesh_separated_accumulate(ctx, MESH_DOMAIN_MINPLUS, &term,
                                          &mesh_separated_factors(v)[r * sum + off + chosen], true);
            if (s != MESH_OK)
                goto done;
            off += (size_t)mesh_separated_arities(v)[k];
        }
        int cmp = -1;
        if (have) {
            s = mesh_num_compare(ctx, MESH_DOMAIN_MINPLUS, &term, &best, &cmp);
            if (s != MESH_OK)
                goto done;
        }
        if (!have || cmp < 0) {
            mesh_num_clear(ctx, &best);
            best = term;
            term = (MeshNum){0};
            bestrow = r;
            have = true;
            if (!eval && n) {
#ifdef MESH_BENCH_RECOUNT
                if (v2)
                    mesh_recount_expected(n * (sizeof *coords / 4));
#endif
                if (v2 && (s = mesh_api_charge(ctx, mesh_api_byte_work(bytes / 2))) != MESH_OK)
                    goto done;
                memcpy(coords, coords + n, n * sizeof(uint64_t));
            }
        }
        mesh_num_clear(ctx, &term);
    }
    if (!have) {
        MeshNumberInput inf = {.positive_infinity = true};
        s = mesh_num_import(ctx, MESH_DOMAIN_MINPLUS, &inf, &best);
        if (s != MESH_OK)
            goto done;
    }
    if (meta.kind == MESH_KIND_TUPLE && best.positive_infinity) {
        s = MESH_INVALID;
        goto done;
    }
    s = mesh_native_number(ctx, MESH_DOMAIN_MINPLUS, &best, &scalar);
    if (s != MESH_OK)
        goto done;
    if (meta.kind == MESH_KIND_TUPLE) {
        MeshNum rownum = {0};
        s = mesh_num_u64(ctx, MESH_DOMAIN_NAT, bestrow, &rownum);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, MESH_DOMAIN_NAT, &rownum, &row);
        mesh_num_clear(ctx, &rownum);
        if (s != MESH_OK)
            goto done;
        s = mesh_native_u64_vector(ctx, coords, n, &vector);
        if (s != MESH_OK)
            goto done;
        MeshValue *items[] = {scalar, row, vector};
        s = mesh_native_tuple(ctx, items, 3, out);
    } else {
        *out = scalar;
        scalar = NULL;
        s = MESH_OK;
    }
done:
    if (scalar)
        mesh_value_release(scalar);
    if (row)
        mesh_value_release(row);
    if (vector)
        mesh_value_release(vector);
    mesh_num_clear(ctx, &best);
    mesh_num_clear(ctx, &term);
    if (coords)
        mesh_api_free(ctx, coords, bytes);
    if (!v2)
        mesh_api_end_kernel(ctx);
    return s;
}
