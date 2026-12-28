/* S18 — tensor train functions. */
/* Evaluate a chain of matrix slices G₁[x₁] … Gₙ[xₙ] with scalar boundaries. Use positive bond
 * ranks with both boundary ranks equal to one. Match axes and arities for paired operations. */
/* Core storage is Σ d_i r_(i−1) r_i. Summation scans the cores. Multiplication multiplies
 * corresponding bond ranks. */

#include "specialists/linear/tensor_module.h"
#include "specialists/linear/tensor_work.h"

bool mesh_tensor_local_bond_pairs(const MeshMetadata *meta, size_t *pairs)
{
    const size_t rank = meta->layout[MESH_TRAIN_MAX_RANK];
    if (meta->layout[MESH_TRAIN_AXES] <= 2) {
        /* Every core in a train this short abuts a rank-one boundary. */
        *pairs = rank;
        return true;
    }
    return mesh_api_mul_size(rank, rank, pairs);
}

static bool tt_product_bits(const MeshMetadata *left, const MeshMetadata *right, size_t *bits)
{
    size_t left_bits, right_bits;
    return mesh_tensor_tt_effective_bits(left, &left_bits) &&
           mesh_tensor_tt_effective_bits(right, &right_bits) &&
           mesh_api_add_size(left_bits, right_bits, bits);
}

static size_t paired_cell_visits(const MeshMetadata *left, const MeshMetadata *right)
{
    size_t visits = SIZE_MAX, candidate, local_pairs;
    /* Each cell pairs only with cells at the same coordinate and core. */
    if (mesh_api_mul_size(left->layout[MESH_TRAIN_CELLS], right->layout[MESH_TRAIN_CELLS], &candidate))
        visits = candidate;
    if (mesh_tensor_local_bond_pairs(right, &local_pairs) &&
        mesh_api_mul_size(left->layout[MESH_TRAIN_CELLS], local_pairs, &candidate) && candidate < visits)
        visits = candidate;
    if (mesh_tensor_local_bond_pairs(left, &local_pairs) &&
        mesh_api_mul_size(right->layout[MESH_TRAIN_CELLS], local_pairs, &candidate) && candidate < visits)
        visits = candidate;
    return visits;
}

MeshApiStatus mesh_tensor_probe_transform(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                          const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count || in[0]->layout[MESH_TRAIN_AXES] != in[1]->layout[MESH_TRAIN_AXES] ||
        in[0]->info.domain != in[1]->info.domain)
        return MESH_INVALID;
    bool mul = !strcmp(route->operation_id, "function.multiply");
    size_t n = in[0]->layout[MESH_TRAIN_AXES], rank, count, bytes, tmp, bits, sw, scratch, heap, work;
    const MeshDomain domain = in[0]->info.domain;
    if (domain == MESH_DOMAIN_BOOL)
        bits = 1;
    else if (domain == MESH_DOMAIN_INTERVAL)
        bits = 64;
    else if (!mul && n > 1) {
        /* A block sum copies coefficients and fills the gaps with zeros. */
        const size_t left = in[0]->info.coefficient_bits_upper, right = in[1]->info.coefficient_bits_upper;
        bits = left > right ? left : right;
    } else if (!mesh_api_add_size(in[0]->info.coefficient_bits_upper, in[1]->info.coefficient_bits_upper,
                                &bits) ||
             (!mul && !mesh_api_add_size(bits, 64, &bits)))
        return MESH_RANGE;
    rank = 1;
    if (n > 1 && (mul ? !mesh_api_mul_size(in[0]->layout[MESH_TRAIN_MAX_RANK],
                                           in[1]->layout[MESH_TRAIN_MAX_RANK], &rank)
                      : !mesh_api_add_size(in[0]->layout[MESH_TRAIN_MAX_RANK],
                                           in[1]->layout[MESH_TRAIN_MAX_RANK], &rank)))
        return MESH_RANGE;
    if (n <= 1)
        count = in[0]->layout[MESH_TRAIN_CELLS];
    else if (mul)
        count = paired_cell_visits(in[0], in[1]);
    else {
        const size_t left = in[0]->layout[MESH_TRAIN_CELLS], right = in[1]->layout[MESH_TRAIN_CELLS];
        if (!mesh_api_add_size(left, right, &count))
            return MESH_RANGE;
        if (n > 2) {
            /* Interior block diagonals also store both zero off-diagonal
             * blocks. Opposing rank profiles can make those blocks larger
             * than both inputs together. Each cross term is bounded by
             * either input's cells times the other input's largest bond. */
            size_t lr = SIZE_MAX, rl = SIZE_MAX;
            (void)mesh_api_mul_size(left, in[1]->layout[MESH_TRAIN_MAX_RANK], &lr);
            (void)mesh_api_mul_size(right, in[0]->layout[MESH_TRAIN_MAX_RANK], &rl);
            /* Per coordinate the product of the cross sizes equals the
             * product of the diagonal sizes. The smaller cross size is
             * at most their geometric mean, hence at most half their sum. */
            const size_t larger = lr < rl ? lr : rl;
            const size_t smaller = larger < count / 2 ? larger : count / 2;
            if (!mesh_api_add_size(count, larger, &count) || !mesh_api_add_size(count, smaller, &count))
                return MESH_RANGE;
        }
    }
    if (!mesh_api_mul_size(n, 3, &bytes) || !mesh_api_add_size(bytes, 1, &bytes) ||
        !mesh_api_mul_size(bytes, sizeof(uint64_t), &bytes) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &tmp) || !mesh_api_add_size(bytes, tmp, &bytes) ||
        !mesh_num_bound(domain, bits, &sw, &scratch) || !mesh_api_mul_size(count, sw, &work) ||
        !mesh_api_add_size(work, bytes, &work) || !mesh_api_add_size(work, count, &work) ||
        !mesh_api_add_size(work, 4096, &bound->work) ||
        !mesh_num_heap_bound(domain, bits, count, &heap))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_TT, bytes, n, n);
    out->layout[MESH_TRAIN_AXES] = n;
    out->layout[MESH_TRAIN_CELLS] = count;
    out->layout[MESH_TRAIN_MAX_RANK] = rank;
    out->info.domain = in[0]->info.domain;
    out->info.guarantee = in[0]->info.guarantee;
    out->info.rank_upper = rank;
    out->info.coefficient_bits_upper = bits;
    if (domain == MESH_DOMAIN_Q && mul) {
        /* A Kronecker core product lifts to the product of the two common
         * denominators and combines the two path bounds multiplicatively. */
        size_t lifted;
        if (tt_product_bits(in[0], in[1], &lifted))
            out->layout[MESH_TT_LIFTED_WIDTH] = lifted;
    }
    if (!mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ||
        !mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_tensor_probe_cp_to_tt(const MeshMetadata *in, const MeshRequest *req, MeshMetadata *out,
                                         MeshApiBound *bound)
{
    const size_t n = in->layout[MESH_PRODUCT_AXES], terms = in->layout[MESH_PRODUCT_TERMS];
    const size_t rank = n <= 1 || !terms ? 1 : terms;
    const MeshDomain domain = in->info.domain;
    size_t count = in->layout[MESH_PRODUCT_STRIDE], bits = in->info.coefficient_bits_upper;
    size_t bytes, tmp, work, sw, scratch, heap;
    if (req->attr_count)
        return MESH_INVALID;
    if (!mesh_tensor_supported(domain))
        return MESH_UNSUPPORTED;
    if (n > 1) {
        /* Each endpoint has at least one coordinate with only one rank bond. */
        size_t endpoints;
        if (count < 2 || !mesh_api_mul_size(rank, 2, &endpoints) || !mesh_api_mul_size(rank, rank, &tmp) ||
            !mesh_api_mul_size(count - 2, tmp, &count) || !mesh_api_add_size(count, endpoints, &count))
            return MESH_RANGE;
    }
    if (domain == MESH_DOMAIN_INTERVAL) {
        bits = 64;
    } else if (n <= 1) {
        /* The sole core is a coefficient-wise sum, with at most one numerator
         * and the other terms' denominators in each rational summand. */
        if ((domain == MESH_DOMAIN_Q && !mesh_api_mul_size(bits, terms, &bits)) ||
            !mesh_api_add_size(bits, mesh_api_ceil_log2(terms), &bits))
            return MESH_RANGE;
    }
    if (!mesh_api_add_size(n <= 1 ? terms : 0, 1, &work) || !mesh_api_mul_size(count, work, &work) ||
        !mesh_api_mul_size(n, 3, &bytes) || !mesh_api_add_size(bytes, 1, &bytes) ||
        !mesh_api_mul_size(bytes, sizeof(uint64_t), &bytes) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &tmp) || !mesh_api_add_size(bytes, tmp, &bytes) ||
        !mesh_num_bound(domain, bits, &sw, &scratch) || !mesh_api_mul_size(work, sw, &work) ||
        !mesh_api_add_size(work, 4096, &bound->work) || !mesh_num_heap_bound(domain, bits, count, &heap))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_TT, bytes, n, n);
    out->layout[MESH_TRAIN_AXES] = n;
    out->layout[MESH_TRAIN_CELLS] = count;
    out->layout[MESH_TRAIN_MAX_RANK] = rank;
    out->info.domain = domain;
    out->info.guarantee = in->info.guarantee;
    out->info.rank_upper = rank;
    out->info.coefficient_bits_upper = bits;
    if (!mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ||
        !mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

/* A transfer monomial selects one cell per core. For rational cores, lift
 * all monomials to the product of their denominators, using at most one
 * numerator or denominator per stored cell. The number of partial paths
 * is at most the product of the core sizes, including bond indices. */
bool mesh_tensor_lifted_tt_bits(const MeshMetadata *input, size_t *bits)
{
    const size_t axes = input->layout[MESH_TRAIN_AXES], cells = input->layout[MESH_TRAIN_CELLS];
    if (cells < axes)
        return false;
    const size_t selected = axes ? axes : 1;
    const size_t factors = input->info.domain == MESH_DOMAIN_Q ? cells : selected;
    size_t path_bits = axes ? cells - axes : 0;
    if (axes) {
        /* The arithmetic mean bounds the geometric mean of the core sizes. */
        const size_t core_size = cells / axes + (cells % axes != 0);
        size_t core_bits = 0, alternative;
        for (size_t n = core_size - 1; n; n >>= 1)
            ++core_bits;
        if (mesh_api_mul_size(axes, core_bits, &alternative) && alternative < path_bits)
            path_bits = alternative;
    }
    return mesh_api_mul_size(factors, input->info.coefficient_bits_upper, bits) &&
           mesh_api_add_size(*bits, path_bits, bits);
}

bool mesh_tensor_tt_effective_bits(const MeshMetadata *input, size_t *bits)
{
    const bool exact = input->info.domain == MESH_DOMAIN_Q || input->info.domain == MESH_DOMAIN_Z ||
                       input->info.domain == MESH_DOMAIN_NAT;
    const size_t lifted = input->kind == MESH_KIND_TT && exact ? input->layout[MESH_TT_LIFTED_WIDTH] : 0;
    if (mesh_tensor_lifted_tt_bits(input, bits)) {
        if (lifted && lifted < *bits)
            *bits = lifted;
        return true;
    }
    if (lifted) {
        *bits = lifted;
        return true;
    }
    return false;
}

bool mesh_tensor_tt_reduction_bits(const MeshMetadata *left, const MeshMetadata *right, size_t *bits)
{
    size_t left_bits, right_bits = 0;
    if (!mesh_tensor_lifted_tt_bits(left, &left_bits) ||
        (right && !mesh_tensor_lifted_tt_bits(right, &right_bits)))
        return false;
    return mesh_api_add_size(left_bits, right_bits, bits);
}

MeshApiStatus mesh_tensor_probe_contract(MeshContext *ctx, const MeshMetadata *const *in, const MeshRequest *req,
                                         MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count || !in[1] || in[0]->info.domain != in[1]->info.domain ||
        in[0]->layout[MESH_TRAIN_AXES] != in[1]->layout[MESH_TRAIN_AXES])
        return MESH_INVALID;
    const size_t left_rank = in[0]->layout[MESH_TRAIN_MAX_RANK],
                 right_rank = in[1]->layout[MESH_TRAIN_MAX_RANK];
    const size_t visits = paired_cell_visits(in[0], in[1]);
    size_t ops, bits, sw, scratch, pair, heap, twice;
    const MeshDomain domain = in[0]->info.domain;
    /* Two products and an accumulation per visit, plus at most one
     * destination initialization. Keep additional headroom for rational
     * reduction and interval enclosure operations. */
    const size_t per_visit = domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_INTERVAL ? 8 : 4;
    if (!mesh_api_mul_size(visits, per_visit, &ops))
        return MESH_RANGE;
    if (domain == MESH_DOMAIN_BOOL || domain == MESH_DOMAIN_INTERVAL) {
        bits = domain == MESH_DOMAIN_BOOL ? 1 : 64;
    } else {
        /* Matching coordinates select a subset of all pairs of paths.
         * A nonempty transfer seeds its first boundary with one. */
        if (!tt_product_bits(in[0], in[1], &bits))
            return MESH_RANGE;
        if (!bits && in[0]->layout[MESH_TRAIN_AXES])
            bits = 1;
    }
    if (!mesh_api_mul_size(left_rank, right_rank, &pair) || !mesh_api_mul_size(pair, 2, &twice) ||
        !mesh_num_bound(in[0]->info.domain, bits, &sw, &scratch) ||
        !mesh_api_mul_size(ops, sw, &bound->work) || !mesh_api_add_size(bound->work, 4096, &bound->work) ||
        !mesh_api_mul_size(twice, sizeof(MeshNum), &heap) || !mesh_api_add_size(scratch, heap, &scratch) ||
        !mesh_num_heap_bound(in[0]->info.domain, bits, twice, &heap) ||
        !mesh_api_add_size(scratch, heap, &scratch) || !mesh_api_add_size(scratch, 4096, &bound->live_bytes))
        return MESH_RANGE;
    /* Nonempty dimensions and bonds let every nested prefix and left
     * cleanup visit be bounded by the number of innermost visits. */
    if (mesh_api_v2(ctx) &&
        (!tensor_transfer_work(visits, 20, in[0]->layout[MESH_TRAIN_AXES], 14, &bound->work) ||
         !tensor_scratch_work(pair, &bound->work)))
        return MESH_RANGE;
    *out = mesh_native_scalar_metadata(in[0]->info.domain, bits);
    return MESH_OK;
}

bool mesh_tensor_is_tt_distribution(const MeshBuiltinRoute *route)
{
    return !strcmp(route->operation_id, "distribution.normalize") ||
           !strcmp(route->operation_id, "distribution.expectation") ||
           !strcmp(route->operation_id, MESH_UNIT_MASS_EXPECTATION);
}

bool mesh_tensor_tt_condition_attributes(const MeshRequest *req, size_t n, const MeshAttr **axes,
                                         const MeshAttr **indices)
{
    *axes = mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST);
    *indices = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
    return req->attr_count == 2 && *axes && *indices &&
           (*axes)->as.u64_list.length == (*indices)->as.u64_list.length &&
           (*axes)->as.u64_list.length <= n &&
           (!(*axes)->as.u64_list.length || ((*axes)->as.u64_list.data && (*indices)->as.u64_list.data));
}

MeshApiStatus mesh_tensor_publish_cell_bounds(MeshContext *ctx, MeshValue *value, const MeshNum *entries,
                                              size_t count)
{
    size_t bits = 0, retained;
    if (!mesh_api_add_size(sizeof *value, value->data.native.bytes, &retained))
        return MESH_RANGE;
#ifdef MESH_BENCH_RECOUNT
    const size_t header_bytes = (const unsigned char *)entries -
                                (const unsigned char *)value->data.native.payload;
    mesh_recount_expected((value->data.native.bytes - header_bytes) / sizeof *entries);
#endif
    MeshApiStatus status = mesh_api_charge(ctx, count);
    if (status != MESH_OK)
        return status;
    for (size_t i = 0; i < count; ++i) {
        const size_t width = mesh_num_bits(value->meta.info.domain, &entries[i]);
        if (width > bits)
            bits = width;
        if (!mesh_api_add_size(retained, mesh_num_heap_bytes(&entries[i]), &retained))
            return MESH_RANGE;
    }
    value->meta.info.coefficient_bits_upper = bits;
    value->meta.retained_bytes = retained;
    return MESH_OK;
}

MeshApiStatus mesh_tensor_run_transform(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *v,
                                        const MeshValue *w, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&v->meta, &w->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_tensor_probe_transform(route, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    size_t n = v->meta.layout[MESH_TRAIN_AXES];
    const bool mul = !strcmp(route->operation_id, "function.multiply");
    size_t count = n ? 0 : 1, rank = 1, left_rank = 1;
    for (size_t k = 0; k < n; k++) {
        if (mesh_tensor_ids(v)[k] != mesh_tensor_ids(w)[k] ||
            mesh_tensor_dims(v)[k] != mesh_tensor_dims(w)[k])
            return MESH_INVALID;
        size_t right_rank = 1, local;
        if (k + 1 < n && (mul ? !mesh_api_mul_size((size_t)mesh_tensor_ranks(v)[k + 1],
                                                   (size_t)mesh_tensor_ranks(w)[k + 1], &right_rank)
                              : !mesh_api_add_size((size_t)mesh_tensor_ranks(v)[k + 1],
                                                   (size_t)mesh_tensor_ranks(w)[k + 1], &right_rank)))
            return MESH_RANGE;
        if (!mesh_api_mul_size(left_rank, (size_t)mesh_tensor_dims(v)[k], &local) ||
            !mesh_api_mul_size(local, right_rank, &local) || !mesh_api_add_size(count, local, &count))
            return MESH_RANGE;
        if (right_rank > rank)
            rank = right_rank;
        left_rank = right_rank;
    }
    if (count > m.layout[MESH_TRAIN_CELLS] || rank > m.layout[MESH_TRAIN_MAX_RANK])
        return MESH_RANGE;
    const MeshDomain domain = m.info.domain;
    const size_t lifted = m.layout[MESH_TT_LIFTED_WIDTH];
    s = mesh_tensor_tt_metadata(domain, n, count, rank, m.info.coefficient_bits_upper, &m);
    if (s != MESH_OK)
        return s;
    m.layout[MESH_TT_LIFTED_WIDTH] = lifted;
    s = mesh_api_check_metadata(ctx, &m);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *z = NULL;
    MeshNum t = {0};
    s = mesh_native_new(ctx, &m, m.info.stored_bytes, &z);
    if (s != MESH_OK)
        goto done;
    memcpy(mesh_tensor_ids(z), mesh_tensor_ids(v), n * sizeof(uint64_t));
    memcpy(mesh_tensor_dims(z), mesh_tensor_dims(v), n * sizeof(uint64_t));
    mesh_tensor_ranks(z)[0] = mesh_tensor_ranks(z)[n] = 1;
    if (!n) {
        s = mul ? mesh_num_mul(ctx, domain, &mesh_tensor_cells(v)[0], &mesh_tensor_cells(w)[0],
                               &mesh_tensor_cells(z)[0])
                : mesh_num_add(ctx, domain, &mesh_tensor_cells(v)[0], &mesh_tensor_cells(w)[0],
                               &mesh_tensor_cells(z)[0]);
        if (s != MESH_OK)
            goto done;
    }
    for (size_t k = 1; k < n; k++)
        mesh_tensor_ranks(z)[k] = mul ? mesh_tensor_ranks(v)[k] * mesh_tensor_ranks(w)[k]
                                      : mesh_tensor_ranks(v)[k] + mesh_tensor_ranks(w)[k];
    size_t ov = 0, ow = 0, oz = 0;
    for (size_t k = 0; k < n; k++) {
        size_t lv = (size_t)mesh_tensor_ranks(v)[k], rv = (size_t)mesh_tensor_ranks(v)[k + 1],
               lw = (size_t)mesh_tensor_ranks(w)[k], rw = (size_t)mesh_tensor_ranks(w)[k + 1],
               l = (size_t)mesh_tensor_ranks(z)[k], r = (size_t)mesh_tensor_ranks(z)[k + 1],
               d = (size_t)mesh_tensor_dims(v)[k];
        for (size_t i = 0; i < l; i++)
            for (size_t x = 0; x < d; x++)
                for (size_t j = 0; j < r; j++) {
                    MeshNum *dst = &mesh_tensor_cells(z)[oz + (i * d + x) * r + j];
                    if (mul)
                        s = mesh_num_mul(ctx, domain,
                                         &mesh_tensor_cells(v)[ov + ((i / lw) * d + x) * rv + j / rw],
                                         &mesh_tensor_cells(w)[ow + ((i % lw) * d + x) * rw + j % rw], dst);
                    else if (n == 1)
                        s = mesh_num_add(ctx, domain, &mesh_tensor_cells(v)[ov + x],
                                         &mesh_tensor_cells(w)[ow + x], dst);
                    else if ((k == 0 || i < lv) && (k == n - 1 || j < rv))
                        s = mesh_num_copy(ctx, &mesh_tensor_cells(v)[ov + (i * d + x) * rv + j], dst);
                    else if ((k == 0 || i >= lv) && (k == n - 1 || j >= rv)) {
                        size_t ii = k == 0 ? 0 : i - lv, jj = k == n - 1 ? 0 : j - rv;
                        s = mesh_num_copy(ctx, &mesh_tensor_cells(w)[ow + (ii * d + x) * rw + jj], dst);
                    } else
                        s = mesh_num_i64(ctx, domain, 0, dst);
                    if (s != MESH_OK)
                        goto done;
                }
        ov += lv * d * rv;
        ow += lw * d * rw;
        oz += l * d * r;
    }
    s = mesh_tensor_publish_cell_bounds(ctx, z, mesh_tensor_cells(z), count);
    if (s != MESH_OK)
        goto done;
    *out = z;
    z = NULL;
done:
    mesh_num_clear(ctx, &t);
    if (z)
        mesh_value_release(z);
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_tensor_run_cp_to_tt(MeshContext *ctx, const MeshValue *cp, const MeshRequest *req,
                                       MeshValue **out)
{
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_tensor_probe_cp_to_tt(&cp->meta, req, &m, &b);
    if (s != MESH_OK)
        return s;
    size_t n, r, sum;
    const uint64_t *a, *d;
    const MeshNum *f;
    s = mesh_separated_cp_view(cp, &n, &r, &sum, &a, &d, &f);
    if (s != MESH_OK)
        return s;
    s = mesh_api_check_metadata(ctx, &m);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    MeshNum tmp = {0};
    MeshDomain domain = m.info.domain;
    s = mesh_native_new(ctx, &m, m.info.stored_bytes, &v);
    if (s != MESH_OK)
        goto done;
    if (n) {
        memcpy(mesh_tensor_ids(v), a, n * sizeof *a);
        memcpy(mesh_tensor_dims(v), d, n * sizeof *d);
    }
    mesh_tensor_ranks(v)[0] = mesh_tensor_ranks(v)[n] = 1;
    if (!n) {
        s = mesh_num_i64(ctx, domain, 0, &mesh_tensor_cells(v)[0]);
        if (s != MESH_OK)
            goto done;
        for (size_t z = 0; z < r; z++) {
            s = mesh_num_add(ctx, domain, &mesh_tensor_cells(v)[0], &f[z * sum], &tmp);
            if (s != MESH_OK)
                goto done;
            mesh_num_clear(ctx, &mesh_tensor_cells(v)[0]);
            mesh_tensor_cells(v)[0] = tmp;
            tmp = (MeshNum){0};
        }
    }
    for (size_t k = 1; k < n; k++)
        mesh_tensor_ranks(v)[k] = r ? r : 1;
    size_t off = 0, factoroff = 0;
    for (size_t k = 0; k < n; k++) {
        size_t left = (size_t)mesh_tensor_ranks(v)[k], right = (size_t)mesh_tensor_ranks(v)[k + 1],
               dim = (size_t)d[k];
        for (size_t i = 0; i < left; i++)
            for (size_t x = 0; x < dim; x++)
                for (size_t j = 0; j < right; j++) {
                    MeshNum *dst = &mesh_tensor_cells(v)[off + (i * dim + x) * right + j];
                    if (n == 1) {
                        s = mesh_num_i64(ctx, domain, 0, dst);
                        if (s != MESH_OK)
                            goto done;
                        for (size_t z = 0; z < r; z++) {
                            s = mesh_num_add(ctx, domain, dst, &f[z * sum + x], &tmp);
                            if (s != MESH_OK)
                                goto done;
                            mesh_num_clear(ctx, dst);
                            *dst = tmp;
                            tmp = (MeshNum){0};
                        }
                    } else if (r && (k == 0 || k == n - 1 || i == j)) {
                        size_t term = k == 0 ? j : i;
                        s = mesh_num_copy(ctx, &f[term * sum + factoroff + x], dst);
                        if (s != MESH_OK)
                            goto done;
                    } else {
                        s = mesh_num_i64(ctx, domain, 0, dst);
                        if (s != MESH_OK)
                            goto done;
                    }
                }
        off += left * dim * right;
        factoroff += dim;
    }
    *out = v;
    v = NULL;
done:
    mesh_num_clear(ctx, &tmp);
    if (v)
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_tensor_run_contract(MeshContext *ctx, const MeshValue *v, const MeshValue *w,
                                       const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&v->meta, &w->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_tensor_probe_contract(NULL, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    size_t n = v->meta.layout[MESH_TRAIN_AXES];
    if (mesh_api_v2(ctx))
        mesh_api_work_stage(ctx, "tensor transfer shape");
    for (size_t k = 0; k < n; k++) {
        s = tensor_step(ctx, 2);
        if (s != MESH_OK)
            return s;
        if (mesh_tensor_ids(v)[k] != mesh_tensor_ids(w)[k])
            return MESH_INVALID;
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if (mesh_tensor_dims(v)[k] != mesh_tensor_dims(w)[k])
            return MESH_INVALID;
    }
    const bool metered = mesh_api_v2(ctx);
    s = mesh_api_admit(ctx, metered ? 0 : b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    if (!metered) {
        s = mesh_api_begin_kernel(ctx, b.work);
        if (s != MESH_OK)
            return s;
    } else {
        mesh_api_work_stage(ctx, "tensor transfer setup");
    }
    size_t maxpair, bytes;
    MeshNum *a = NULL, *c = NULL, p = {0}, q = {0}, t = {0};
    MeshDomain d = v->meta.info.domain;
    s = tensor_step(ctx, 2);
    if (s != MESH_OK)
        goto done;
    if (!mesh_api_mul_size(v->meta.layout[MESH_TRAIN_MAX_RANK], w->meta.layout[MESH_TRAIN_MAX_RANK],
                           &maxpair) ||
        !mesh_api_mul_size(maxpair, sizeof(MeshNum), &bytes)) {
        s = MESH_RANGE;
        goto done;
    }
    s = tensor_zero_scratch(ctx, maxpair, bytes, &a);
    if (s != MESH_OK)
        goto done;
    s = tensor_zero_scratch(ctx, maxpair, bytes, &c);
    if (s != MESH_OK)
        goto done;
    s = tensor_step(ctx, 1);
    if (s != MESH_OK)
        goto done;
    s = n ? mesh_num_i64(ctx, d, 1, &a[0])
          : mesh_num_mul(ctx, d, &mesh_tensor_cells(v)[0], &mesh_tensor_cells(w)[0], &a[0]);
    if (s != MESH_OK)
        goto done;
    if (metered)
        mesh_api_work_stage(ctx, "tensor transfer cells");
    size_t ov = 0, ow = 0;
    for (size_t k = 0; k < n; k++) {
        s = tensor_step(ctx, 2);
        if (s != MESH_OK)
            goto done;
        size_t lv = (size_t)mesh_tensor_ranks(v)[k], lw = (size_t)mesh_tensor_ranks(w)[k],
               rv = (size_t)mesh_tensor_ranks(v)[k + 1], rw = (size_t)mesh_tensor_ranks(w)[k + 1],
               dim = (size_t)mesh_tensor_dims(v)[k];
        for (size_t j = 0; j < rv; j++) {
            s = tensor_step(ctx, 1);
            if (s != MESH_OK)
                goto done;
            for (size_t h = 0; h < rw; h++) {
                s = tensor_step(ctx, 3);
                if (s != MESH_OK)
                    goto done;
                size_t dest = j * rw + h;
                s = mesh_num_i64(ctx, d, 0, &c[dest]);
                if (s != MESH_OK)
                    goto done;
                for (size_t i = 0; i < lv; i++) {
                    s = tensor_step(ctx, 1);
                    if (s != MESH_OK)
                        goto done;
                    for (size_t g = 0; g < lw; g++) {
                        s = tensor_step(ctx, 1);
                        if (s != MESH_OK)
                            goto done;
                        for (size_t x = 0; x < dim; x++) {
                            s = tensor_step(ctx, 11);
                            if (s != MESH_OK)
                                goto done;
                            s = mesh_num_mul(ctx, d, &mesh_tensor_cells(v)[ov + (i * dim + x) * rv + j],
                                             &mesh_tensor_cells(w)[ow + (g * dim + x) * rw + h], &p);
                            if (s != MESH_OK)
                                goto done;
                            s = tensor_step(ctx, 2);
                            if (s != MESH_OK)
                                goto done;
                            s = mesh_num_mul(ctx, d, &a[i * lw + g], &p, &q);
                            mesh_num_clear(ctx, &p);
                            if (s != MESH_OK)
                                goto done;
                            s = mesh_num_add(ctx, d, &c[dest], &q, &t);
                            mesh_num_clear(ctx, &q);
                            if (s != MESH_OK)
                                goto done;
                            mesh_num_clear(ctx, &c[dest]);
                            c[dest] = t;
                            t = (MeshNum){0};
                        }
                    }
                }
            }
        }
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            goto done;
        const size_t used = lv * lw;
#ifdef MESH_BENCH_RECOUNT
        if (metered) {
            size_t slots = 0;
            for (size_t i = 0; i < mesh_tensor_ranks(v)[k]; ++i)
                slots += (size_t)mesh_tensor_ranks(w)[k];
            mesh_recount_expected(slots);
        }
#endif
        s = tensor_step(ctx, used);
        if (s != MESH_OK)
            goto done;
        for (size_t i = 0; i < used; i++)
            mesh_num_clear(ctx, &a[i]);
        MeshNum *swap = a;
        a = c;
        c = swap;
        s = tensor_step(ctx, 6);
        if (s != MESH_OK)
            goto done;
        ov += lv * dim * rv;
        ow += lw * dim * rw;
    }
    if (metered)
        mesh_api_work_stage(ctx, "tensor transfer result");
    s = mesh_native_number(ctx, d, &a[0], out);
done:
    mesh_num_clear(ctx, &p);
    mesh_num_clear(ctx, &q);
    mesh_num_clear(ctx, &t);
    if (a) {
        for (size_t i = 0; i < maxpair; i++)
            mesh_num_clear(ctx, &a[i]);
        mesh_api_free(ctx, a, bytes);
    }
    if (c) {
        for (size_t i = 0; i < maxpair; i++)
            mesh_num_clear(ctx, &c[i]);
        mesh_api_free(ctx, c, bytes);
    }
    if (!metered)
        mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus tt_condition_step_metadata(MeshContext *ctx, const MeshMetadata *in, size_t fixed,
                                                MeshMetadata *out)
{
    const size_t n = in->layout[MESH_TRAIN_AXES], cells = in->layout[MESH_TRAIN_CELLS],
                 rank = in->layout[MESH_TRAIN_MAX_RANK], remaining = n - fixed;
    const MeshDomain domain = in->info.domain;
    size_t count = 1, bits = in->info.coefficient_bits_upper;
    if (remaining) {
        /* A surviving core can gain a left bond of rank at most rank. Its
         * right bond keeps its original size or becomes the unit boundary.
         * A sole survivor has two unit boundaries. */
        if (cells < n || !mesh_api_mul_size(cells - fixed, remaining > 1 ? rank : 1, &count))
            return MESH_RANGE;
    }

    /* Each cell contracts a consecutive block of original cores. The last
     * removal, when present, only selects a scalar from the sole core. */
    const size_t bonds = remaining ? fixed : fixed - 1;
    if (bonds && domain != MESH_DOMAIN_BOOL && domain != MESH_DOMAIN_INTERVAL) {
        size_t factors = bonds + 1, path_bits;
        if (domain == MESH_DOMAIN_Q) {
            /* Lift every path to the product of the participating cells'
             * denominators. The two end cores contribute at most rank cells
             * each, and every interior core at most rank squared cells. */
            size_t ends, interior, local;
            factors = cells;
            if (mesh_api_mul_size(rank, 2, &ends) &&
                mesh_api_mul_size(bonds - 1, rank, &interior) &&
                mesh_api_mul_size(interior, rank, &interior) &&
                mesh_api_add_size(ends, interior, &local) && local < factors)
                factors = local;
        }
        size_t rank_bits = 0;
        for (size_t width = rank ? rank - 1 : 0; width; width >>= 1) {
            const MeshApiStatus status = tensor_condition_step(ctx, 3);
            if (status != MESH_OK)
                return status;
            ++rank_bits;
        }
        if (!mesh_api_mul_size(bonds, rank_bits, &path_bits) ||
            !mesh_api_mul_size(factors, bits, &bits) || !mesh_api_add_size(bits, path_bits, &bits))
            return MESH_RANGE;
    }
    return mesh_tensor_tt_metadata(domain, remaining, count, remaining > 1 ? rank : 1, bits, out) == MESH_OK
               ? MESH_OK
               : MESH_RANGE;
}

MeshApiStatus mesh_tensor_probe_condition_metered(MeshContext *ctx, const MeshMetadata *in,
                                                 const MeshRequest *req, MeshMetadata *out,
                                                 MeshApiBound *bound)
{
    const size_t n = in->layout[MESH_TRAIN_AXES], rank = in->layout[MESH_TRAIN_MAX_RANK];
    const MeshAttr *axes, *indices;
    if (!mesh_tensor_tt_condition_attributes(req, n, &axes, &indices))
        return MESH_INVALID;
    const size_t fixed = axes->as.u64_list.length;
    if (!fixed) {
        *out = *in;
        *bound = (MeshApiBound){.work = 1};
        return MESH_OK;
    }

    const MeshDomain domain = in->info.domain;
    size_t work, peak = 0, previous_retained = 0, previous_bits = in->info.coefficient_bits_upper;
    if (!mesh_api_mul_size(n, fixed, &work) || !mesh_api_mul_size(work, 3, &work) ||
        !mesh_api_add_size(work, 4096, &work))
        return MESH_RANGE;
    for (size_t k = 0; k < fixed; ++k) {
        MeshApiStatus status = tensor_condition_step(ctx, 2); /* Step visit and removal count. */
        if (status != MESH_OK)
            return status;
        status = tt_condition_step_metadata(ctx, in, k + 1, out);
        if (status != MESH_OK)
            return status;
        const size_t count = out->layout[MESH_TRAIN_CELLS];
        size_t ops = 1, bits = out->info.coefficient_bits_upper, sw, scratch, live, product_heap = 0;
        if (k + 1 < n) {
            size_t product_bits = bits;
            if (!mesh_api_mul_size(rank, 2, &ops) || !mesh_api_add_size(ops, 1, &ops))
                return MESH_RANGE;
            if (domain == MESH_DOMAIN_Q) {
                /* The unreduced sum may multiply both denominators. */
                if (!mesh_api_mul_size(previous_bits, 2, &product_bits) ||
                    !mesh_api_add_size(bits, product_bits, &bits) || !mesh_api_add_size(bits, 1, &bits))
                    return MESH_RANGE;
            }
            /* The current product stays live while the accumulator is added. */
            if (!mesh_num_heap_bound(domain, product_bits, 1, &product_heap))
                return MESH_RANGE;
        }
        if (!mesh_num_bound(domain, bits, &sw, &scratch) || !mesh_api_mul_size(count, ops, &ops) ||
            !mesh_api_mul_size(ops, sw, &ops) || !mesh_api_add_size(work, ops, &work) ||
            !mesh_api_add_size(work, out->info.stored_bytes, &work) || !mesh_api_add_size(work, count, &work) ||
            !mesh_api_add_size(previous_retained, out->retained_bytes, &live) ||
            !mesh_api_add_size(live, scratch, &live) || !mesh_api_add_size(live, product_heap, &live))
            return MESH_RANGE;
        if (live > peak)
            peak = live;
        previous_retained = out->retained_bytes;
        previous_bits = out->info.coefficient_bits_upper;
    }
    bound->work = work;
    if (!mesh_api_add_size(peak, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_tensor_probe_tt_condition(const MeshMetadata *in, const MeshRequest *req,
                                             MeshMetadata *out, MeshApiBound *bound)
{
    return mesh_tensor_probe_condition_metered(NULL, in, req, out, bound);
}

/* Remove one core, absorbing its selected matrix into the next core, or into
 * the previous core for the last axis.  The caller has admitted both values. */
static MeshApiStatus tt_remove_axis(MeshContext *ctx, const MeshValue *v, size_t pick, uint64_t index,
                                    const MeshMetadata *result_meta, MeshValue **out)
{
    size_t n = v->meta.layout[MESH_TRAIN_AXES], nn = n - 1, oldoff = 0, newoff = 0;
    MeshDomain d = v->meta.info.domain;
    size_t count = nn ? 0 : 1, rank = 1;
    for (size_t k = 0; k < n; ++k) {
        if (k == pick)
            continue;
        const size_t left = (size_t)mesh_tensor_ranks(v)[k == pick + 1 ? k - 1 : k];
        const size_t right = pick == n - 1 && k == n - 2 ? 1 : (size_t)mesh_tensor_ranks(v)[k + 1];
        size_t local;
        if (!mesh_api_mul_size(left, (size_t)mesh_tensor_dims(v)[k], &local) ||
            !mesh_api_mul_size(local, right, &local) || !mesh_api_add_size(count, local, &count))
            return MESH_RANGE;
        if (right > rank)
            rank = right;
    }
    if (count > result_meta->layout[MESH_TRAIN_CELLS] || rank > result_meta->layout[MESH_TRAIN_MAX_RANK])
        return MESH_RANGE;
    MeshMetadata exact;
    MeshApiStatus s =
        mesh_tensor_tt_metadata(d, nn, count, rank, result_meta->info.coefficient_bits_upper, &exact);
    if (s != MESH_OK)
        return s;
    MeshValue *z = NULL;
    MeshNum p = {0}, t = {0};
    s = mesh_native_new(ctx, &exact, exact.info.stored_bytes, &z);
    if (s != MESH_OK)
        return s;
    for (size_t k = 0, j = 0; k < n; k++)
        if (k != pick) {
            mesh_tensor_ids(z)[j] = mesh_tensor_ids(v)[k];
            mesh_tensor_dims(z)[j++] = mesh_tensor_dims(v)[k];
        }
    for (size_t k = 0, j = 0; k <= n; k++)
        if (k != pick + 1)
            mesh_tensor_ranks(z)[j++] = mesh_tensor_ranks(v)[k];
    if (n == 1) {
        mesh_tensor_ranks(z)[0] = 1;
        s = mesh_num_copy(ctx, &mesh_tensor_cells(v)[(size_t)index], &mesh_tensor_cells(z)[0]);
        if (s != MESH_OK)
            goto done;
        goto publish;
    }
    /* For a last-axis removal the preceding output boundary becomes one. */
    if (pick == n - 1)
        mesh_tensor_ranks(z)[nn] = 1;
    for (size_t k = 0; k < n; k++) {
        size_t l = (size_t)mesh_tensor_ranks(v)[k], r = (size_t)mesh_tensor_ranks(v)[k + 1],
               dim = (size_t)mesh_tensor_dims(v)[k], size = l * dim * r;
        if (k == pick && pick < n - 1) {
            size_t nd = (size_t)mesh_tensor_dims(v)[k + 1], rr = (size_t)mesh_tensor_ranks(v)[k + 2],
                   next = oldoff + size;
            for (size_t i = 0; i < l; i++)
                for (size_t x = 0; x < nd; x++)
                    for (size_t j = 0; j < rr; j++) {
                        MeshNum *dest = &mesh_tensor_cells(z)[newoff + (i * nd + x) * rr + j];
                        s = mesh_num_i64(ctx, d, 0, dest);
                        if (s != MESH_OK)
                            goto done;
                        for (size_t q = 0; q < r; q++) {
                            s = mesh_num_mul(
                                ctx, d, &mesh_tensor_cells(v)[oldoff + (i * dim + (size_t)index) * r + q],
                                &mesh_tensor_cells(v)[next + (q * nd + x) * rr + j], &p);
                            if (s != MESH_OK)
                                goto done;
                            s = mesh_num_add(ctx, d, dest, &p, &t);
                            mesh_num_clear(ctx, &p);
                            if (s != MESH_OK)
                                goto done;
                            mesh_num_clear(ctx, dest);
                            *dest = t;
                            t = (MeshNum){0};
                        }
                    }
            oldoff = next + r * nd * rr;
            newoff += l * nd * rr;
            k++;
        } else if (pick == n - 1 && k == n - 2) {
            size_t last = oldoff + size, lastdim = (size_t)mesh_tensor_dims(v)[n - 1];
            for (size_t i = 0; i < l; i++)
                for (size_t x = 0; x < dim; x++) {
                    MeshNum *dest = &mesh_tensor_cells(z)[newoff + i * dim + x];
                    s = mesh_num_i64(ctx, d, 0, dest);
                    if (s != MESH_OK)
                        goto done;
                    for (size_t q = 0; q < r; q++) {
                        s = mesh_num_mul(ctx, d, &mesh_tensor_cells(v)[oldoff + (i * dim + x) * r + q],
                                         &mesh_tensor_cells(v)[last + q * lastdim + (size_t)index], &p);
                        if (s != MESH_OK)
                            goto done;
                        s = mesh_num_add(ctx, d, dest, &p, &t);
                        mesh_num_clear(ctx, &p);
                        if (s != MESH_OK)
                            goto done;
                        mesh_num_clear(ctx, dest);
                        *dest = t;
                        t = (MeshNum){0};
                    }
                }
            oldoff = last + r * lastdim;
            newoff += l * dim;
            k++;
        } else {
            for (size_t i = 0; i < size; i++) {
                s = mesh_num_copy(ctx, &mesh_tensor_cells(v)[oldoff + i], &mesh_tensor_cells(z)[newoff + i]);
                if (s != MESH_OK)
                    goto done;
            }
            oldoff += size;
            newoff += size;
        }
    }
publish:
    s = mesh_tensor_publish_cell_bounds(ctx, z, mesh_tensor_cells(z), count);
    if (s != MESH_OK)
        goto done;
    *out = z;
    z = NULL;
done:
    mesh_num_clear(ctx, &p);
    mesh_num_clear(ctx, &t);
    if (z)
        mesh_value_release(z);
    return s;
}

/* At most n axis comparisons and fixed duplicate comparisons per index.
 * Each condition probe visits fixed steps, and each rank width fits size_t. */
MeshApiStatus mesh_tensor_condition_outer_bound(const MeshMetadata *in, size_t fixed, size_t *work)
{
    const size_t n = in->layout[MESH_TRAIN_AXES];
    size_t scan, duplicates, probes;
    if (!mesh_api_mul_size(n, fixed, &scan) || !mesh_api_mul_size(scan, 2, &scan) ||
        !mesh_api_mul_size(fixed, fixed, &duplicates) || !mesh_api_mul_size(duplicates, 2, &duplicates) ||
        !mesh_api_mul_size(fixed, 2 * (2 + 3 * sizeof(size_t) * CHAR_BIT) + 3, &probes) ||
        !mesh_api_add_size(scan, duplicates, work) || !mesh_api_add_size(*work, probes, work))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_tensor_run_tt_condition(MeshContext *ctx, const MeshValue *v, const MeshRequest *req,
                                           MeshValue **out)
{
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_tensor_probe_condition_metered(ctx, &v->meta, req, &m, &b);
    if (s != MESH_OK)
        return s;
    const MeshAttr *axes = mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST),
                   *indices = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
    size_t fixed = axes->as.u64_list.length;
    if (!fixed) {
        s = mesh_value_retain((MeshValue *)v);
        if (s == MESH_OK)
            *out = (MeshValue *)v;
        return s;
    }
    if (mesh_api_v2(ctx))
        mesh_api_work_stage(ctx, "tensor condition shape");
    for (size_t i = 0; i < fixed; i++) {
        s = tensor_condition_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        size_t k = 0;
        for (; k < v->meta.layout[MESH_TRAIN_AXES]; k++) {
            s = tensor_condition_step(ctx, 2);
            if (s != MESH_OK)
                return s;
            if (mesh_tensor_ids(v)[k] == axes->as.u64_list.data[i])
                break;
        }
        s = tensor_condition_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if (k == v->meta.layout[MESH_TRAIN_AXES])
            return MESH_INVALID;
        s = tensor_condition_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if (indices->as.u64_list.data[i] >= mesh_tensor_dims(v)[k])
            return MESH_INVALID;
        for (size_t j = 0; j < i; j++) {
            s = tensor_condition_step(ctx, 2);
            if (s != MESH_OK)
                return s;
            if (axes->as.u64_list.data[j] == axes->as.u64_list.data[i])
                return MESH_INVALID;
        }
    }
    s = mesh_api_check_metadata(ctx, &m);
    if (s != MESH_OK)
        return s;
    if (mesh_api_v2(ctx)) {
        size_t width_work;
        if (!mesh_api_mul_size(fixed, 3 * sizeof(size_t) * CHAR_BIT, &width_work) ||
            !mesh_api_add_size(b.work, width_work, &b.work))
            return MESH_RANGE;
    }
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *current = NULL, *next = NULL;
    const MeshValue *src = v;
    for (size_t i = 0; i < fixed; i++) {
        size_t k = 0;
        for (;;) {
            s = tensor_condition_step(ctx, 2);
            if (s != MESH_OK)
                goto done;
            if (mesh_tensor_ids(src)[k] == axes->as.u64_list.data[i])
                break;
            k++;
        }
        MeshMetadata step = m;
        if (i + 1 < fixed) {
            s = tt_condition_step_metadata(ctx, &v->meta, i + 1, &step);
            if (s != MESH_OK)
                goto done;
        }
        s = tt_remove_axis(ctx, src, k, indices->as.u64_list.data[i], &step, &next);
        if (s != MESH_OK)
            goto done;
        if (current)
            mesh_value_release(current);
        current = next;
        next = NULL;
        src = current;
    }
    *out = current;
    current = NULL;
done:
    if (current)
        mesh_value_release(current);
    if (next)
        mesh_value_release(next);
    mesh_api_end_kernel(ctx);
    return s;
}

static bool distribution_exact_domain(MeshDomain d)
{
    return d == MESH_DOMAIN_Z || d == MESH_DOMAIN_NAT || d == MESH_DOMAIN_Q;
}

static bool tt_distribution_transfer_work(MeshDomain domain, size_t bits, size_t axes, size_t visits,
                                          size_t pairs, bool paired, size_t *work)
{
    size_t calls, scalar, scratch;
    /* Every destination has one initializer and at least one visit.
     * Each visit multiplies and adds, with one extra multiply when paired.
     * The added call covers the initial boundary or the empty train. */
    /* Boundary initialization costs one unit in exact domains. In the
     * interval domain, use the full scalar tariff for that operation. */
    const size_t grant = domain == MESH_DOMAIN_INTERVAL ? 256 : 1;
    return mesh_api_mul_size(visits, paired ? 3 : 2, &calls) &&
           mesh_api_add_size(calls, 1, &calls) &&
           mesh_num_bound(domain, bits, &scalar, &scratch) && mesh_api_mul_size(calls, scalar, work) &&
           tensor_transfer_work(visits, 19 + grant, axes, 4, work) && tensor_scratch_work(pairs, work) &&
           mesh_api_add_size(*work, 16, work);
}

MeshApiStatus mesh_tensor_probe_tt_distribution(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                                const MeshRequest *req, MeshMetadata *out,
                                                MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    const bool metered = mesh_api_v2(ctx);
    bool expectation = route->input_count == 2;
    MeshDomain d = in[0]->info.domain, od = expectation ? in[1]->info.domain : d;
    const bool reuse_mass = !strcmp(route->operation_id, MESH_UNIT_MASS_EXPECTATION);
    if (reuse_mass && !mesh_api_certified_unit_mass(in[0]))
        return MESH_UNSUPPORTED;
    if (!(distribution_exact_domain(d) || d == MESH_DOMAIN_INTERVAL) ||
        (expectation && ((d == MESH_DOMAIN_INTERVAL && od != MESH_DOMAIN_INTERVAL) ||
                         (d != MESH_DOMAIN_INTERVAL && !distribution_exact_domain(od)))))
        return MESH_UNSUPPORTED;
    if (expectation && in[0]->layout[MESH_TRAIN_AXES] != in[1]->layout[MESH_TRAIN_AXES])
        return MESH_INVALID;
    MeshDomain result = d == MESH_DOMAIN_INTERVAL ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    size_t n = in[0]->layout[MESH_TRAIN_AXES], c = in[0]->layout[MESH_TRAIN_CELLS],
           rank = in[0]->layout[MESH_TRAIN_MAX_RANK],
           orank = expectation ? in[1]->layout[MESH_TRAIN_MAX_RANK] : 1, bits = 64, transfer_bits = 64,
           mass_bits = 0, numerator_bits = 64, ops, sw, scratch, heap, tmp;
    if (result == MESH_DOMAIN_Q) {
        numerator_bits = in[0]->info.coefficient_bits_upper;
        if ((!reuse_mass && !mesh_tensor_tt_effective_bits(in[0], &mass_bits)) ||
            (expectation && !tt_product_bits(in[0], in[1], &numerator_bits)) ||
            !mesh_api_add_size(mass_bits, numerator_bits, &bits))
            return MESH_RANGE;
        transfer_bits = mass_bits > numerator_bits ? mass_bits : numerator_bits;
        if (n && !transfer_bits)
            transfer_bits = 1;
        /* Both transfers are bounded by their lifted path expansions.
         * mesh_num_bound accounts for unreduced cross-products. */
    }
    if (n && !bits)
        bits = 1; /* Initial transfer boundary. */
    const size_t scan = reuse_mass && d == MESH_DOMAIN_INTERVAL ? 0 : c;
    /* Each paired transfer visits shared coordinates. Its visit bound also
     * dominates the single-train mass pass, for which only one rank pair
     * per left-train cell is needed. */
    const size_t visits = expectation ? paired_cell_visits(in[0], in[1]) : c;
    if (!mesh_num_bound(result, transfer_bits, &sw, &scratch) ||
        !mesh_api_mul_size(rank, orank, &tmp))
        return MESH_RANGE;
    if (metered) {
        size_t mass = 0, paired = 0, extra, scalar, result_scratch, structural;
        if (!mesh_num_bound(result, bits, &scalar, &result_scratch) ||
            (!reuse_mass && !tt_distribution_transfer_work(result, mass_bits, n, c, rank, false, &mass)) ||
            (expectation && !tt_distribution_transfer_work(result, numerator_bits, n, visits, tmp, true, &paired)) ||
            !mesh_api_add_size(expectation ? 0 : c, 6, &extra) ||
            !mesh_api_mul_size(extra, scalar, &extra) ||
            !mesh_api_add_size(mass, paired, &bound->work) ||
            !mesh_api_add_size(bound->work, extra, &bound->work) ||
            !mesh_api_mul_size(n, 4, &structural) ||
            !mesh_api_add_size(structural, expectation ? 0 : in[0]->info.stored_bytes, &structural) ||
            !mesh_api_add_size(structural, scan, &structural) ||
            !mesh_api_add_size(structural, expectation ? 0 : c, &structural) ||
            !mesh_api_add_size(structural, expectation ? 0 : c, &structural) ||
            !mesh_api_add_size(bound->work, structural, &bound->work) ||
            !mesh_api_add_size(bound->work, 4096, &bound->work) ||
            !mesh_api_add_size(scratch, result_scratch, &scratch))
            return MESH_RANGE;
    } else if (!mesh_api_mul_size(visits, expectation ? 4 : 3, &ops) ||
               (!reuse_mass && expectation && !mesh_api_mul_size(c, 3, &heap)) ||
               (!reuse_mass && expectation && !mesh_api_add_size(ops, heap, &ops)) ||
               (!expectation && !mesh_api_add_size(ops, c, &ops)) ||
               !mesh_api_add_size(ops, 8, &ops) ||
               !mesh_api_mul_size(ops, sw, &bound->work) ||
               !mesh_api_add_size(bound->work, scan, &bound->work) ||
               !mesh_api_add_size(bound->work, 4096, &bound->work))
        return MESH_RANGE;
    if (!mesh_api_mul_size(tmp, 2, &tmp) || !mesh_api_add_size(tmp, 12, &tmp) ||
        !mesh_api_mul_size(tmp, sizeof(MeshNum), &heap) || !mesh_api_add_size(scratch, heap, &scratch) ||
        !mesh_num_heap_bound(result, transfer_bits, tmp, &heap) ||
        !mesh_api_add_size(scratch, heap, &scratch))
        return MESH_RANGE;
    if (expectation)
        *out = mesh_native_scalar_metadata(result, bits);
    else {
        *out = mesh_api_metadata(MESH_KIND_TT, in[0]->info.stored_bytes, n, n);
        memcpy(out->layout, in[0]->layout, sizeof out->layout);
        out->layout[MESH_TT_LIFTED_WIDTH] = 0;
        /* Dividing the first core scales every nonempty path by one
         * common factor. Its numerator and denominator each add at
         * most the mass width to the lifted transfer bound. */
        if (result == MESH_DOMAIN_Q) {
            if (metered && (d == MESH_DOMAIN_Z || d == MESH_DOMAIN_NAT))
                out->layout[MESH_TT_LIFTED_WIDTH] = mass_bits;
            else
                (void)mesh_api_add_size(mass_bits, mass_bits, &out->layout[MESH_TT_LIFTED_WIDTH]);
        }
        out->info.domain = result;
        out->info.guarantee = result == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
        out->info.rank_upper = rank;
        out->info.coefficient_bits_upper = bits;
        out->unit_mass = result == MESH_DOMAIN_Q;
        out->normalized_enclosure = result == MESH_DOMAIN_INTERVAL;
        if (!mesh_num_heap_bound(result, bits, c, &heap) ||
            !mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ||
            !mesh_api_add_size(scratch, out->retained_bytes, &scratch))
            return MESH_RANGE;
    }
    if (!mesh_api_add_size(scratch, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

/* Direct transfer chain. A NULL second tensor denotes total mass. */
static MeshApiStatus tt_distribution_reduce(MeshContext *ctx, MeshDomain d, const MeshValue *v,
                                            const MeshValue *w, MeshNum *out)
{
    size_t n = v->meta.layout[MESH_TRAIN_AXES], rank, bytes,
           other = w ? w->meta.layout[MESH_TRAIN_MAX_RANK] : 1;
    if (!mesh_api_mul_size(v->meta.layout[MESH_TRAIN_MAX_RANK], other, &rank) ||
        !mesh_api_mul_size(rank, sizeof(MeshNum), &bytes))
        return MESH_RANGE;
    const bool metered = mesh_api_v2(ctx);
    MeshNum *a = NULL, *b = NULL, p = {0}, q = {0}, t = {0};
    MeshApiStatus s;
    if (!n)
        return w ? mesh_num_mul(ctx, d, &mesh_tensor_cells(v)[0], &mesh_tensor_cells(w)[0], out)
                 : mesh_num_copy(ctx, &mesh_tensor_cells(v)[0], out);
    s = tensor_zero_scratch(ctx, rank, bytes, &a);
    if (s != MESH_OK)
        goto done;
    s = tensor_zero_scratch(ctx, rank, bytes, &b);
    if (s != MESH_OK)
        goto done;
    s = mesh_num_i64(ctx, d, 1, &a[0]);
    if (s != MESH_OK)
        goto done;
    size_t vo = 0, wo = 0;
    for (size_t k = 0; k < n; k++) {
        if (metered) {
            s = mesh_api_charge(ctx, 4);
            if (s != MESH_OK)
                goto done;
        }
        size_t lv = (size_t)mesh_tensor_ranks(v)[k], rv = (size_t)mesh_tensor_ranks(v)[k + 1],
               lw = w ? (size_t)mesh_tensor_ranks(w)[k] : 1, rw = w ? (size_t)mesh_tensor_ranks(w)[k + 1] : 1,
               dim = (size_t)mesh_tensor_dims(v)[k];
        for (size_t j = 0; j < rv; j++)
            for (size_t h = 0; h < rw; h++) {
                if (metered) {
                    s = mesh_api_charge(ctx, 6);
                    if (s != MESH_OK)
                        goto done;
                }
                MeshNum *dest = &b[j * rw + h];
                s = mesh_num_i64(ctx, d, 0, dest);
                if (s != MESH_OK)
                    goto done;
                for (size_t i = 0; i < lv; i++)
                    for (size_t g = 0; g < lw; g++)
                        for (size_t x = 0; x < dim; x++) {
                            if (metered) {
                                s = mesh_api_charge(ctx, 12);
                                if (s != MESH_OK)
                                    goto done;
                            }
                            const MeshNum *factor = &mesh_tensor_cells(v)[vo + (i * dim + x) * rv + j];
                            if (w) {
                                s = mesh_num_mul(ctx, d, factor,
                                                 &mesh_tensor_cells(w)[wo + (g * dim + x) * rw + h], &p);
                                if (s != MESH_OK)
                                    goto done;
                                factor = &p;
                            }
                            s = mesh_num_mul(ctx, d, &a[i * lw + g], factor, &q);
                            mesh_num_clear(ctx, &p);
                            if (s != MESH_OK)
                                goto done;
                            s = mesh_num_add(ctx, d, dest, &q, &t);
                            mesh_num_clear(ctx, &q);
                            if (s != MESH_OK)
                                goto done;
                            mesh_num_clear(ctx, dest);
                            *dest = t;
                            t = (MeshNum){0};
                        }
            }
        for (size_t i = 0; i < lv * lw; i++) {
            if (metered) {
                s = mesh_api_charge(ctx, 1);
                if (s != MESH_OK)
                    goto done;
            }
            mesh_num_clear(ctx, &a[i]);
        }
        MeshNum *swap = a;
        a = b;
        b = swap;
        vo += lv * dim * rv;
        if (w)
            wo += lw * dim * rw;
    }
    *out = a[0];
    a[0] = (MeshNum){0};
    s = MESH_OK;
done:
    mesh_num_clear(ctx, &p);
    mesh_num_clear(ctx, &q);
    mesh_num_clear(ctx, &t);
    if (a) {
        for (size_t i = 0; i < rank; i++)
            mesh_num_clear(ctx, &a[i]);
        mesh_api_free(ctx, a, bytes);
    }
    if (b) {
        for (size_t i = 0; i < rank; i++)
            mesh_num_clear(ctx, &b[i]);
        mesh_api_free(ctx, b, bytes);
    }
    return s;
}

MeshApiStatus mesh_tensor_run_tt_distribution(MeshContext *ctx, const MeshBuiltinRoute *route,
                                              const MeshValue *const *in, const MeshRequest *req,
                                              MeshValue **out)
{
    bool expectation = route->input_count == 2;
    const MeshValue *v = in[0], *w = expectation ? in[1] : NULL;
    const MeshMetadata *im[] = {&v->meta, w ? &w->meta : NULL};
    MeshMetadata m;
    MeshApiBound b;
    const bool metered = mesh_api_v2(ctx);
    MeshApiStatus s = mesh_tensor_probe_tt_distribution(ctx, route, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    size_t n = v->meta.layout[MESH_TRAIN_AXES], count = v->meta.layout[MESH_TRAIN_CELLS];
    MeshDomain input = v->meta.info.domain, d = m.info.domain;
    if (metered)
        mesh_api_work_stage(ctx, "TT distribution validation");
    if (w)
        for (size_t k = 0; k < n; k++) {
            s = tensor_step(ctx, 4);
            if (s != MESH_OK)
                return s;
            if (mesh_tensor_ids(v)[k] != mesh_tensor_ids(w)[k] ||
                mesh_tensor_dims(v)[k] != mesh_tensor_dims(w)[k])
                return MESH_INVALID;
        }
    s = mesh_api_check_metadata(ctx, &m);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, metered ? 0 : b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = metered ? MESH_OK : mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *z = NULL;
    MeshNum total = {0}, zero = {0}, numerator = {0}, quotient = {0};
    if (!strcmp(route->operation_id, MESH_UNIT_MASS_EXPECTATION)) {
        if (metered)
            mesh_api_work_stage(ctx, "TT distribution paired transfer");
        s = tt_distribution_reduce(ctx, d, v, w, &numerator);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, d, &numerator, out);
        goto done;
    }
    for (size_t i = 0; i < count; i++) {
        if (metered) {
            s = mesh_api_charge(ctx, 1);
            if (s != MESH_OK)
                goto done;
        }
        if (input == MESH_DOMAIN_INTERVAL ? mesh_tensor_cells(v)[i].interval.lower < 0
                                          : mesh_tensor_cells(v)[i].numerator.sign < 0) {
            s = MESH_GUARANTEE;
            goto done;
        }
    }
    if (metered)
        mesh_api_work_stage(ctx, "TT distribution mass transfer");
    s = tt_distribution_reduce(ctx, d, v, NULL, &total);
    if (s != MESH_OK)
        goto done;
    if (d == MESH_DOMAIN_INTERVAL) {
        if (total.interval.lower <= 0) {
            s = MESH_GUARANTEE;
            goto done;
        }
    } else {
        int cmp;
        s = mesh_num_i64(ctx, d, 0, &zero);
        if (s != MESH_OK)
            goto done;
        s = mesh_num_compare(ctx, d, &total, &zero, &cmp);
        if (s != MESH_OK)
            goto done;
        if (cmp <= 0) {
            s = MESH_GUARANTEE;
            goto done;
        }
    }
    if (expectation) {
        if (metered)
            mesh_api_work_stage(ctx, "TT distribution paired transfer");
        s = tt_distribution_reduce(ctx, d, v, w, &numerator);
        if (s != MESH_OK)
            goto done;
        s = mesh_num_div(ctx, d, &numerator, &total, &quotient);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, d, &quotient, out);
        goto done;
    }
    if (metered)
        mesh_api_work_stage(ctx, "TT distribution result");
#ifdef MESH_BENCH_RECOUNT
    if (metered) {
        size_t slots = 0;
        for (size_t k = 0; k < n; ++k)
            slots += mesh_tensor_dims(v)[k] * mesh_tensor_ranks(v)[k] * mesh_tensor_ranks(v)[k + 1];
        const size_t words = 1 + n + n + n;
        mesh_recount_expected((n ? slots : 1) + words * (sizeof(uint64_t) / 4));
    }
#endif
    s = tensor_step(ctx, count + mesh_api_byte_work((n * 3 + 1) * sizeof(uint64_t)));
    if (s != MESH_OK)
        goto done;
    s = mesh_native_new(ctx, &m, m.info.stored_bytes, &z);
    if (s != MESH_OK)
        goto done;
    if (n) {
        memcpy(mesh_tensor_ids(z), mesh_tensor_ids(v), n * sizeof(uint64_t));
        memcpy(mesh_tensor_dims(z), mesh_tensor_dims(v), n * sizeof(uint64_t));
    }
    memcpy(mesh_tensor_ranks(z), mesh_tensor_ranks(v), (n + 1) * sizeof(uint64_t));
    size_t first = n ? (size_t)mesh_tensor_dims(v)[0] * (size_t)mesh_tensor_ranks(v)[1] : 1;
    for (size_t i = 0; i < count; i++) {
        if (metered) {
            s = mesh_api_charge(ctx, 1);
            if (s != MESH_OK)
                goto done;
        }
        s = i < first ? mesh_num_div(ctx, d, &mesh_tensor_cells(v)[i], &total, &mesh_tensor_cells(z)[i])
                      : mesh_num_copy(ctx, &mesh_tensor_cells(v)[i], &mesh_tensor_cells(z)[i]);
        if (s != MESH_OK)
            goto done;
    }
    *out = z;
    z = NULL;
done:
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &zero);
    mesh_num_clear(ctx, &numerator);
    mesh_num_clear(ctx, &quotient);
    if (z)
        mesh_value_release(z);
    if (!metered)
        mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_tensor_tt_view(const MeshValue *value, MeshTensorTrainView *out)
{
    if (value->meta.kind != MESH_KIND_TT)
        return MESH_INVALID;
    *out = (MeshTensorTrainView){
        value->meta.layout[MESH_TRAIN_AXES],
        value->meta.layout[MESH_TRAIN_CELLS],
        mesh_tensor_ids(value),
        mesh_tensor_dims(value),
        mesh_tensor_ranks(value),
        mesh_tensor_cells(value),
    };
    return MESH_OK;
}

MeshApiStatus mesh_tensor_cell_metadata(MeshKind kind, MeshDomain domain, size_t axes, size_t words,
                                        size_t count, size_t bits, MeshMetadata *out)
{
    size_t bytes, names, heap;
    if (!mesh_api_mul_size(words, sizeof(uint64_t), &names) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) || !mesh_api_add_size(names, bytes, &bytes) ||
        !mesh_num_heap_bound(domain, bits, count, &heap))
        return MESH_BUDGET;
    *out = mesh_api_metadata(kind, bytes, axes, axes);
    out->info.domain = domain;
    out->info.guarantee = domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    out->info.coefficient_bits_upper = bits;
    out->layout[MESH_TRAIN_AXES] = axes;
    return mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ? MESH_OK : MESH_BUDGET;
}

MeshApiStatus mesh_tensor_tt_metadata(MeshDomain domain, size_t axes, size_t count, size_t max_rank,
                                      size_t bits, MeshMetadata *out)
{
    size_t words;
    if (!mesh_api_mul_size(axes, 3, &words) || !mesh_api_add_size(words, 1, &words))
        return MESH_BUDGET;
    MeshApiStatus status = mesh_tensor_cell_metadata(MESH_KIND_TT, domain, axes, words, count, bits, out);
    if (status == MESH_OK) {
        out->layout[MESH_TRAIN_CELLS] = count;
        out->layout[MESH_TRAIN_MAX_RANK] = max_rank;
        out->info.rank_upper = max_rank;
    }
    return status;
}

MeshApiStatus mesh_tensor_tt_new(MeshContext *ctx, const MeshMetadata *meta, const uint64_t *axis_ids,
                                 const uint64_t *arities, const uint64_t *bounds, MeshValue **out,
                                 MeshNum **coefficients)
{
    if (meta->kind != MESH_KIND_TT)
        return MESH_INVALID;
    MeshApiStatus status = mesh_native_new(ctx, meta, meta->info.stored_bytes, out);
    if (status == MESH_OK) {
        size_t n = meta->layout[MESH_TRAIN_AXES];
        if (n) {
            memcpy(mesh_tensor_ids(*out), axis_ids, n * sizeof *axis_ids);
            memcpy(mesh_tensor_dims(*out), arities, n * sizeof *arities);
        }
        memcpy(mesh_tensor_ranks(*out), bounds, (n + 1) * sizeof *bounds);
        *coefficients = mesh_tensor_cells(*out);
    }
    return status;
}
