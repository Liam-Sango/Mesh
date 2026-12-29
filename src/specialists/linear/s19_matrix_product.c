/* S19 — matrix product operators. */
/* Represent an operator as cores ordered by previous bond, output coordinate, input coordinate
 * and next bond. Boundary ranks must be one. Match physical axes for composition. Trace needs
 * matching row and column labels and dimensions on each axis. */
/* Store Σ m_i n_i r_(i−1) r_i coefficients. Application and composition contract local
 * coordinates and multiply bond ranks. */

#include "specialists/linear/tensor_module.h"
#include "specialists/linear/tensor_work.h"

MeshApiStatus mesh_tensor_import_mpo(MeshContext *ctx, const void *p, size_t sz, MeshValue **out)
{
    if (!p || !out)
        return MESH_INVALID;
    const uint64_t *oa, *ia, *od, *id, *r;
    const int64_t *ic = NULL;
    const MeshNumberInput *nc = NULL;
    size_t n, count;
    MeshDomain domain;
    if (sz == sizeof(MeshMpoInput)) {
        const MeshMpoInput *x = p;
        oa = x->output_axis_ids;
        ia = x->input_axis_ids;
        od = x->output_arities;
        id = x->input_arities;
        r = x->ranks;
        n = x->axis_count;
        count = x->coefficient_count;
        nc = x->coefficients;
        domain = x->domain;
    } else if (sz == sizeof(MeshMpoI64Input)) {
        const MeshMpoI64Input *x = p;
        oa = x->output_axis_ids;
        ia = x->input_axis_ids;
        od = x->output_arities;
        id = x->input_arities;
        r = x->ranks;
        n = x->axis_count;
        count = x->coefficient_count;
        ic = x->coefficients;
        domain = MESH_DOMAIN_Z;
    } else
        return MESH_INVALID;
    if (!n || !oa || !ia || !od || !id || !r || (count && !ic && !nc) ||
        (domain != MESH_DOMAIN_Z && domain != MESH_DOMAIN_Q && domain != MESH_DOMAIN_INTERVAL))
        return MESH_INVALID;
    size_t scan, expected = 0, maxrank = 1, max_input = 0, max_output = 0, tmp, bytes;
    if (!mesh_api_mul_size(n, n, &scan) || !mesh_api_add_size(scan, count, &scan) ||
        !mesh_api_add_size(scan, 1, &scan))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_charge(ctx, scan);
    if (s != MESH_OK)
        return s;
    if (r[0] != 1 || r[n] != 1)
        return MESH_INVALID;
    for (size_t k = 0; k < n; k++) {
        if (!od[k] || !id[k] || !r[k] || !r[k + 1] || od[k] > SIZE_MAX || id[k] > SIZE_MAX ||
            r[k] > SIZE_MAX || r[k + 1] > SIZE_MAX)
            return MESH_INVALID;
        for (size_t j = 0; j < k; j++)
            if (oa[k] == oa[j] || ia[k] == ia[j])
                return MESH_INVALID;
        if (!mesh_api_mul_size((size_t)r[k], (size_t)od[k], &tmp) ||
            !mesh_api_mul_size(tmp, (size_t)id[k], &tmp) || !mesh_api_mul_size(tmp, (size_t)r[k + 1], &tmp) ||
            !mesh_api_add_size(expected, tmp, &expected))
            return MESH_RANGE;
        if (r[k + 1] > maxrank)
            maxrank = (size_t)r[k + 1];
        if (id[k] > max_input)
            max_input = (size_t)id[k];
        if (od[k] > max_output)
            max_output = (size_t)od[k];
    }
    if (expected != count)
        return MESH_INVALID;
    if (!mesh_api_mul_size(n, 5, &bytes) || !mesh_api_add_size(bytes, 1, &bytes) ||
        !mesh_api_mul_size(bytes, sizeof(uint64_t), &bytes) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &tmp) || !mesh_api_add_size(bytes, tmp, &bytes))
        return MESH_RANGE;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_MPO, bytes, n, n);
    m.layout[MESH_TRAIN_AXES] = n;
    m.layout[MESH_TRAIN_CELLS] = count;
    m.layout[MESH_TRAIN_MAX_RANK] = maxrank;
    m.axis_count_high = max_input;
    m.exponent_upper = max_output;
    m.info.domain = domain;
    m.info.rank_upper = maxrank;
    m.info.coefficient_bits_upper = 0;
    m.info.guarantee = domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    s = mesh_api_check_metadata(ctx, &m);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &m, bytes, &v);
    if (s != MESH_OK)
        return s;
    memcpy(mesh_tensor_mpo_output_ids(v), oa, n * sizeof(uint64_t));
    memcpy(mesh_tensor_mpo_input_ids(v), ia, n * sizeof(uint64_t));
    memcpy(mesh_tensor_mpo_rows(v), od, n * sizeof(uint64_t));
    memcpy(mesh_tensor_mpo_columns(v), id, n * sizeof(uint64_t));
    memcpy(mesh_tensor_mpo_ranks(v), r, (n + 1) * sizeof(uint64_t));
    for (size_t i = 0; i < count; i++) {
        s = ic ? mesh_num_i64(ctx, domain, ic[i], &mesh_tensor_mpo_cells(v)[i])
               : mesh_num_import(ctx, domain, &nc[i], &mesh_tensor_mpo_cells(v)[i]);
        if (s != MESH_OK)
            goto done;
        size_t b = mesh_num_bits(domain, &mesh_tensor_mpo_cells(v)[i]);
        if (b > v->meta.info.coefficient_bits_upper)
            v->meta.info.coefficient_bits_upper = b;
        if (!mesh_api_add_size(v->meta.retained_bytes, mesh_num_heap_bytes(&mesh_tensor_mpo_cells(v)[i]),
                               &v->meta.retained_bytes)) {
            s = MESH_RANGE;
            goto done;
        }
    }
    *out = v;
    return MESH_OK;
done:
    mesh_value_release(v);
    return s;
}

static MeshApiStatus mpo_storage_metadata(MeshDomain domain, size_t n, size_t count, size_t rank, size_t bits,
                                          MeshMetadata *out)
{
    size_t words;
    if (!mesh_api_mul_size(n, 5, &words) || !mesh_api_add_size(words, 1, &words))
        return MESH_RANGE;
    const MeshApiStatus status = mesh_tensor_cell_metadata(MESH_KIND_MPO, domain, n, words, count, bits, out);
    if (status == MESH_OK) {
        out->layout[MESH_TRAIN_CELLS] = count;
        out->layout[MESH_TRAIN_MAX_RANK] = rank;
        out->info.rank_upper = rank;
    }
    return status;
}

static void limit_mpo_visits(const MeshMetadata *local, const MeshMetadata *other, uint64_t outer_arity,
                             size_t *visits)
{
    size_t choices, candidate;
    if (outer_arity && outer_arity <= SIZE_MAX && mesh_tensor_local_bond_pairs(local, &choices) &&
        mesh_api_mul_size(choices, (size_t)outer_arity, &choices) &&
        mesh_api_mul_size(other->layout[MESH_TRAIN_CELLS], choices, &candidate) && candidate < *visits)
        *visits = candidate;
}

static size_t mpo_binary_visits(const MeshMetadata *left, const MeshMetadata *right, bool apply)
{
    size_t visits = SIZE_MAX, full;
    if (mesh_api_mul_size(left->layout[MESH_TRAIN_CELLS], right->layout[MESH_TRAIN_CELLS], &full))
        visits = full;
    /* One cell fixes its axis and shared coordinate. Only the two local
     * bonds and the nonshared physical coordinate remain on the other side. */
    limit_mpo_visits(left, right, left->exponent_upper, &visits);
    limit_mpo_visits(right, left, apply ? 1 : right->axis_count_high, &visits);
    return visits;
}

MeshApiStatus mesh_tensor_probe_mpo(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                    const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    size_t n = in[0]->layout[MESH_TRAIN_AXES], count = in[0]->layout[MESH_TRAIN_CELLS],
           rank = in[0]->layout[MESH_TRAIN_MAX_RANK], bits, tmp, sw, scratch, heap, work;
    bool binary = route->input_count == 2, trace = !strcmp(route->operation_id, "linear.trace"),
         apply = !strcmp(route->operation_id, "linear.apply");
    const MeshDomain domain = in[0]->info.domain;
    if (binary && (!in[1] || n != in[1]->layout[MESH_TRAIN_AXES] || domain != in[1]->info.domain))
        return MESH_INVALID;
    bits = in[0]->info.coefficient_bits_upper;
    if (binary) {
        size_t shared = in[0]->layout[MESH_TRAIN_CELLS] < in[1]->layout[MESH_TRAIN_CELLS]
                            ? in[0]->layout[MESH_TRAIN_CELLS]
                            : in[1]->layout[MESH_TRAIN_CELLS];
        if (in[0]->axis_count_high && in[0]->axis_count_high < shared)
            shared = (size_t)in[0]->axis_count_high;
        /* Each local dot product lifts at most one numerator or denominator
         * per entry in the two shared-axis slices, rather than over all cores. */
        if (!mesh_api_add_size(bits, in[1]->info.coefficient_bits_upper, &bits) ||
            (domain == MESH_DOMAIN_Q && !mesh_api_mul_size(bits, shared, &bits)) ||
            !mesh_api_add_size(bits, mesh_api_ceil_log2(shared), &bits) ||
            !mesh_api_mul_size(rank, in[1]->layout[MESH_TRAIN_MAX_RANK], &rank))
            return MESH_RANGE;
        /* Each output cell has at least one visit. This also bounds its
         * initialization and the scan that publishes the final cell widths. */
        count = mpo_binary_visits(in[0], in[1], apply);
    }
    if (domain == MESH_DOMAIN_INTERVAL) {
        bits = 64;
    } else if (trace) {
        /* An MPO trace is a TT sum over diagonal slices. The full stored
         * core sizes safely bound the number of paths and denominator slots. */
        if (!mesh_tensor_lifted_tt_bits(in[0], &bits))
            return MESH_RANGE;
    }
    if (!mesh_num_bound(in[0]->info.domain, bits, &sw, &scratch) || !mesh_api_add_size(count, 1, &work) ||
        !mesh_api_mul_size(work, 4, &work) || !mesh_api_mul_size(work, sw, &work) ||
        !mesh_api_add_size(work, 4096, &bound->work))
        return MESH_RANGE;
    if (trace) {
        *out = mesh_native_scalar_metadata(in[0]->info.domain, bits);
        if (!mesh_api_mul_size(rank, 2, &tmp) || !mesh_api_mul_size(tmp, sizeof(MeshNum), &heap) ||
            !mesh_api_add_size(scratch, heap, &scratch) ||
            !mesh_num_heap_bound(in[0]->info.domain, bits, tmp, &heap) ||
            !mesh_api_add_size(scratch, heap, &scratch))
            return MESH_RANGE;
    } else {
        const MeshApiStatus status = apply ? mesh_tensor_tt_metadata(domain, n, count, rank, bits, out)
                                           : mpo_storage_metadata(domain, n, count, rank, bits, out);
        if (status != MESH_OK)
            return status;
        if (!apply) {
            out->axis_count_high = binary ? in[1]->axis_count_high : in[0]->exponent_upper;
            out->exponent_upper = binary ? in[0]->exponent_upper : in[0]->axis_count_high;
        }
        if (!mesh_api_add_size(scratch, out->retained_bytes, &scratch))
            return MESH_RANGE;
    }
    if (!mesh_api_add_size(scratch, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

/* Validate physical axes and refine the conservative shape using actual
 * adjacent bond products. Do this before reserving the kernel's work. */
static MeshApiStatus mpo_shape(const MeshValue *v, const MeshValue *w, size_t n, bool trace, bool trans,
                               bool apply, size_t *count, size_t *rank)
{
    size_t actual_count = 0, actual_rank = 1, left_rank = 1;
    for (size_t k = 0; k < n; k++) {
        if (trace && (mesh_tensor_mpo_rows(v)[k] != mesh_tensor_mpo_columns(v)[k] ||
                      mesh_tensor_mpo_output_ids(v)[k] != mesh_tensor_mpo_input_ids(v)[k]))
            return MESH_INVALID;
        if (w &&
            (mesh_tensor_mpo_input_ids(v)[k] !=
                 (apply ? mesh_tensor_ids(w)[k] : mesh_tensor_mpo_output_ids(w)[k]) ||
             mesh_tensor_mpo_columns(v)[k] != (apply ? mesh_tensor_dims(w)[k] : mesh_tensor_mpo_rows(w)[k])))
            return MESH_INVALID;
        if (!trace) {
            const size_t columns = trans   ? (size_t)mesh_tensor_mpo_columns(v)[k]
                                   : apply ? 1
                                           : (size_t)mesh_tensor_mpo_columns(w)[k];
            const size_t right =
                w ? (size_t)(apply ? mesh_tensor_ranks(w)[k + 1] : mesh_tensor_mpo_ranks(w)[k + 1]) : 1;
            size_t right_rank, local;
            if (!mesh_api_mul_size((size_t)mesh_tensor_mpo_ranks(v)[k + 1], right, &right_rank) ||
                !mesh_api_mul_size(left_rank, (size_t)mesh_tensor_mpo_rows(v)[k], &local) ||
                !mesh_api_mul_size(local, columns, &local) || !mesh_api_mul_size(local, right_rank, &local) ||
                !mesh_api_add_size(actual_count, local, &actual_count))
                return MESH_RANGE;
            if (right_rank > actual_rank)
                actual_rank = right_rank;
            left_rank = right_rank;
        }
    }
    *count = actual_count;
    *rank = actual_rank;
    return MESH_OK;
}

/* Swap physical coordinates within each core. The bond order stays fixed. */
static MeshApiStatus transpose_cores(MeshContext *ctx, const MeshValue *v, MeshValue *z, size_t n)
{
    MeshApiStatus s;
    memcpy(mesh_tensor_mpo_output_ids(z), mesh_tensor_mpo_input_ids(v), n * sizeof(uint64_t));
    memcpy(mesh_tensor_mpo_input_ids(z), mesh_tensor_mpo_output_ids(v), n * sizeof(uint64_t));
    memcpy(mesh_tensor_mpo_rows(z), mesh_tensor_mpo_columns(v), n * sizeof(uint64_t));
    memcpy(mesh_tensor_mpo_columns(z), mesh_tensor_mpo_rows(v), n * sizeof(uint64_t));
    memcpy(mesh_tensor_mpo_ranks(z), mesh_tensor_mpo_ranks(v), (n + 1) * sizeof(uint64_t));
    size_t off = 0;
    for (size_t k = 0; k < n; k++) {
        size_t l = (size_t)mesh_tensor_mpo_ranks(v)[k], r = (size_t)mesh_tensor_mpo_ranks(v)[k + 1],
               rows = (size_t)mesh_tensor_mpo_rows(v)[k], cols = (size_t)mesh_tensor_mpo_columns(v)[k];
        for (size_t i = 0; i < l; i++)
            for (size_t x = 0; x < rows; x++)
                for (size_t y = 0; y < cols; y++)
                    for (size_t j = 0; j < r; j++) {
                        s = mesh_num_copy(
                            ctx, &mesh_tensor_mpo_cells(v)[off + ((i * rows + x) * cols + y) * r + j],
                            &mesh_tensor_mpo_cells(z)[off + ((i * cols + y) * rows + x) * r + j]);
                        if (s != MESH_OK)
                            return s;
                    }
        off += l * rows * cols * r;
    }
    return MESH_OK;
}

MeshApiStatus mesh_tensor_run_mpo(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                                  const MeshRequest *req, MeshValue **out)
{
    const MeshValue *v = in[0], *w = route->input_count == 2 ? in[1] : NULL;
    const MeshMetadata *im[] = {&v->meta, w ? &w->meta : NULL};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_tensor_probe_mpo(route, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    size_t n = v->meta.layout[MESH_TRAIN_AXES];
    bool trace = !strcmp(route->operation_id, "linear.trace"),
         trans = !strcmp(route->operation_id, "linear.transpose"),
         apply = !strcmp(route->operation_id, "linear.apply");
    size_t actual_count, actual_rank;
    s = mpo_shape(v, w, n, trace, trans, apply, &actual_count, &actual_rank);
    if (s != MESH_OK)
        return s;
    const MeshDomain domain = m.info.domain;
    if (!trace) {
        if (actual_count > m.layout[MESH_TRAIN_CELLS] || actual_rank > m.layout[MESH_TRAIN_MAX_RANK])
            return MESH_RANGE;
        const uint64_t max_input = m.axis_count_high, max_output = m.exponent_upper;
        const size_t bits = m.info.coefficient_bits_upper;
        s = apply ? mesh_tensor_tt_metadata(domain, n, actual_count, actual_rank, bits, &m)
                  : mpo_storage_metadata(domain, n, actual_count, actual_rank, bits, &m);
        if (s != MESH_OK)
            return s;
        m.axis_count_high = max_input;
        m.exponent_upper = max_output;
    }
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
    MeshNum *a = NULL, *c = NULL, p = {0}, t = {0};
    size_t scratch = 0;
    if (trace) {
        size_t maxrank = v->meta.layout[MESH_TRAIN_MAX_RANK];
        if (!mesh_api_mul_size(maxrank, sizeof(MeshNum), &scratch)) {
            s = MESH_RANGE;
            goto done;
        }
        s = mesh_api_alloc(ctx, scratch, (void **)&a);
        if (s != MESH_OK)
            goto done;
        memset(a, 0, scratch);
        s = mesh_api_alloc(ctx, scratch, (void **)&c);
        if (s != MESH_OK)
            goto done;
        memset(c, 0, scratch);
        s = mesh_num_i64(ctx, domain, 1, &a[0]);
        if (s != MESH_OK)
            goto done;
        size_t off = 0;
        for (size_t k = 0; k < n; k++) {
            size_t l = (size_t)mesh_tensor_mpo_ranks(v)[k], r = (size_t)mesh_tensor_mpo_ranks(v)[k + 1],
                   d = (size_t)mesh_tensor_mpo_rows(v)[k];
            for (size_t j = 0; j < r; j++) {
                s = mesh_num_i64(ctx, domain, 0, &c[j]);
                if (s != MESH_OK)
                    goto done;
                for (size_t i = 0; i < l; i++)
                    for (size_t x = 0; x < d; x++) {
                        s = mesh_num_mul(ctx, domain, &a[i],
                                         &mesh_tensor_mpo_cells(v)[off + ((i * d + x) * d + x) * r + j], &p);
                        if (s != MESH_OK)
                            goto done;
                        s = mesh_num_add(ctx, domain, &c[j], &p, &t);
                        mesh_num_clear(ctx, &p);
                        if (s != MESH_OK)
                            goto done;
                        mesh_num_clear(ctx, &c[j]);
                        c[j] = t;
                        t = (MeshNum){0};
                    }
            }
            for (size_t i = 0; i < l; i++)
                mesh_num_clear(ctx, &a[i]);
            MeshNum *swap = a;
            a = c;
            c = swap;
            off += l * d * d * r;
        }
        s = mesh_native_number(ctx, domain, &a[0], out);
        goto done;
    }
    s = mesh_native_new(ctx, &m, m.info.stored_bytes, &z);
    if (s != MESH_OK)
        goto done;
    if (trans) {
        s = transpose_cores(ctx, v, z, n);
        if (s != MESH_OK)
            goto done;
    } else {
        if (apply) {
            memcpy(mesh_tensor_ids(z), mesh_tensor_mpo_output_ids(v), n * sizeof(uint64_t));
            memcpy(mesh_tensor_dims(z), mesh_tensor_mpo_rows(v), n * sizeof(uint64_t));
        } else {
            memcpy(mesh_tensor_mpo_output_ids(z), mesh_tensor_mpo_output_ids(v), n * sizeof(uint64_t));
            memcpy(mesh_tensor_mpo_input_ids(z), mesh_tensor_mpo_input_ids(w), n * sizeof(uint64_t));
            memcpy(mesh_tensor_mpo_rows(z), mesh_tensor_mpo_rows(v), n * sizeof(uint64_t));
            memcpy(mesh_tensor_mpo_columns(z), mesh_tensor_mpo_columns(w), n * sizeof(uint64_t));
        }
        uint64_t *zr = apply ? mesh_tensor_ranks(z) : mesh_tensor_mpo_ranks(z);
        for (size_t k = 0; k <= n; k++)
            zr[k] =
                mesh_tensor_mpo_ranks(v)[k] * (apply ? mesh_tensor_ranks(w)[k] : mesh_tensor_mpo_ranks(w)[k]);
        size_t ov = 0, ow = 0, oz = 0;
        for (size_t k = 0; k < n; k++) {
            size_t lv = (size_t)mesh_tensor_mpo_ranks(v)[k], rv = (size_t)mesh_tensor_mpo_ranks(v)[k + 1],
                   lw = (size_t)(apply ? mesh_tensor_ranks(w)[k] : mesh_tensor_mpo_ranks(w)[k]),
                   rw = (size_t)(apply ? mesh_tensor_ranks(w)[k + 1] : mesh_tensor_mpo_ranks(w)[k + 1]),
                   rows = (size_t)mesh_tensor_mpo_rows(v)[k], shared = (size_t)mesh_tensor_mpo_columns(v)[k],
                   cols = apply ? 1 : (size_t)mesh_tensor_mpo_columns(w)[k], l = lv * lw, r = rv * rw;
            MeshNum *dst = apply ? mesh_tensor_cells(z) : mesh_tensor_mpo_cells(z);
            const MeshNum *wc = apply ? mesh_tensor_cells(w) : mesh_tensor_mpo_cells(w);
            for (size_t i = 0; i < l; i++)
                for (size_t x = 0; x < rows; x++)
                    for (size_t y = 0; y < cols; y++)
                        for (size_t j = 0; j < r; j++) {
                            MeshNum *cell = &dst[oz + ((i * rows + x) * cols + y) * r + j];
                            s = mesh_num_i64(ctx, domain, 0, cell);
                            if (s != MESH_OK)
                                goto done;
                            for (size_t h = 0; h < shared; h++) {
                                const MeshNum *left = &mesh_tensor_mpo_cells(
                                    v)[ov + (((i / lw) * rows + x) * shared + h) * rv + j / rw];
                                const MeshNum *right =
                                    apply ? &wc[ow + ((i % lw) * shared + h) * rw + j % rw]
                                          : &wc[ow + (((i % lw) * shared + h) * cols + y) * rw + j % rw];
                                s = mesh_num_mul(ctx, domain, left, right, &p);
                                if (s != MESH_OK)
                                    goto done;
                                s = mesh_num_add(ctx, domain, cell, &p, &t);
                                mesh_num_clear(ctx, &p);
                                if (s != MESH_OK)
                                    goto done;
                                mesh_num_clear(ctx, cell);
                                *cell = t;
                                t = (MeshNum){0};
                            }
                        }
            ov += lv * rows * shared * rv;
            ow += lw * shared * cols * rw;
            oz += l * rows * cols * r;
        }
    }
    s = mesh_tensor_publish_cell_bounds(ctx, z, apply ? mesh_tensor_cells(z) : mesh_tensor_mpo_cells(z),
                                        actual_count);
    if (s != MESH_OK)
        goto done;
    *out = z;
    z = NULL;
done:
    mesh_num_clear(ctx, &p);
    mesh_num_clear(ctx, &t);
    if (z)
        mesh_value_release(z);
    if (a) {
        for (size_t i = 0; i < v->meta.layout[MESH_TRAIN_MAX_RANK]; i++)
            mesh_num_clear(ctx, &a[i]);
        mesh_api_free(ctx, a, scratch);
    }
    if (c) {
        for (size_t i = 0; i < v->meta.layout[MESH_TRAIN_MAX_RANK]; i++)
            mesh_num_clear(ctx, &c[i]);
        mesh_api_free(ctx, c, scratch);
    }
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_tensor_probe_applied_metered(MeshContext *ctx, const MeshMetadata *const *in,
                                               const MeshRequest *req, MeshMetadata *out,
                                               MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    size_t n = in[0]->layout[MESH_PRODUCT_AXES], rank, bits = 64, ops, sw, scratch;
    const MeshDomain domain = in[0]->info.domain;
    if (n != in[1]->layout[MESH_PRODUCT_AXES] || n != in[2]->layout[MESH_PRODUCT_AXES] ||
        in[0]->info.domain != in[1]->info.domain || in[0]->info.domain != in[2]->info.domain)
        return MESH_INVALID;
    if (!mesh_api_mul_size(in[0]->layout[MESH_PRODUCT_TERMS], in[1]->layout[MESH_PRODUCT_TERMS], &rank) ||
        !mesh_api_mul_size(rank, in[2]->layout[MESH_PRODUCT_TERMS], &rank) ||
        !mesh_api_mul_size(rank, in[1]->layout[MESH_PRODUCT_STRIDE], &ops) ||
        !mesh_api_mul_size(ops, 8, &ops))
        return MESH_RANGE;
    if (domain != MESH_DOMAIN_INTERVAL) {
        if (in[1]->layout[MESH_PRODUCT_STRIDE] < n)
            return MESH_RANGE;
        /* Each expanded local transfer selects one cell from each operand.
         * The product of the local matrix sizes bounds the coordinate choices. */
        size_t term_bits = 0;
        for (size_t terms = rank ? rank - 1 : 0; terms; terms >>= 1) {
            const MeshApiStatus status = tensor_step(ctx, 3); /* Visit, increment and shift. */
            if (status != MESH_OK)
                return status;
            ++term_bits;
        }
        if (!mesh_api_add_size(in[1]->layout[MESH_PRODUCT_STRIDE] - n, term_bits, &bits))
            return MESH_RANGE;
        for (size_t i = 0; i < 3; ++i) {
            size_t cells = n, width;
            if ((domain == MESH_DOMAIN_Q && !mesh_api_mul_size(in[i]->layout[MESH_PRODUCT_TERMS],
                                                               in[i]->layout[MESH_PRODUCT_STRIDE], &cells)) ||
                !mesh_api_mul_size(cells, in[i]->info.coefficient_bits_upper, &width) ||
                !mesh_api_add_size(bits, width, &bits))
                return MESH_RANGE;
        }
    }
    if (!mesh_num_bound(in[0]->info.domain, bits, &sw, &scratch) || !mesh_api_add_size(ops, 1, &ops) ||
        !mesh_api_mul_size(ops, sw, &bound->work) || !mesh_api_add_size(bound->work, 4096, &bound->work) ||
        !mesh_api_add_size(scratch, 4096, &bound->live_bytes))
        return MESH_RANGE;
    if (mesh_api_v2(ctx)) {
        /* The first two loop prefixes may run even when the right
         * operand has zero terms. A rank triple also incurs setup
         * and accumulation when there are no axes. */
        const size_t left_terms = in[0]->layout[MESH_PRODUCT_TERMS];
        size_t prefix, visits, scalar_work, per_triple = 1;
        if (!mesh_api_mul_size(left_terms, in[1]->layout[MESH_PRODUCT_TERMS], &prefix) ||
            !mesh_api_mul_size(rank, in[1]->layout[MESH_PRODUCT_STRIDE], &visits) ||
            (!n && (!mesh_api_mul_size(sw, 2, &per_triple) ||
                    !mesh_api_add_size(per_triple, 1, &per_triple))) ||
            !mesh_api_mul_size(rank, per_triple, &scalar_work) ||
            !mesh_api_add_size(bound->work, left_terms, &bound->work) ||
            !mesh_api_add_size(bound->work, prefix, &bound->work) ||
            !mesh_api_add_size(bound->work, scalar_work, &bound->work) ||
            !tensor_transfer_work(visits, 18, n, 5, &bound->work) ||
            !mesh_api_add_size(bound->work, 6 * sizeof(size_t) * CHAR_BIT, &bound->work))
            return MESH_RANGE;
    }
    *out = mesh_native_scalar_metadata(in[0]->info.domain, bits);
    return MESH_OK;
}

MeshApiStatus mesh_tensor_probe_contract_applied(const MeshMetadata *const *in, const MeshRequest *req,
                                                 MeshMetadata *out, MeshApiBound *bound)
{
    return mesh_tensor_probe_applied_metered(NULL, in, req, out, bound);
}

MeshApiStatus mesh_tensor_run_contract_applied(MeshContext *ctx, const MeshValue *const *in,
                                               const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, &in[1]->meta, &in[2]->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_tensor_probe_applied_metered(ctx, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    size_t n, ur, us, vn, vr, vs;
    const uint64_t *ua, *ud, *va, *vd;
    const MeshNum *uf, *vf;
    s = mesh_separated_cp_view(in[0], &n, &ur, &us, &ua, &ud, &uf);
    if (s != MESH_OK)
        return s;
    s = mesh_separated_cp_view(in[2], &vn, &vr, &vs, &va, &vd, &vf);
    if (s != MESH_OK)
        return s;
    (void)vn;
    const MeshValue *op = in[1];
    if (mesh_api_v2(ctx))
        mesh_api_work_stage(ctx, "tensor transfer shape");
    for (size_t k = 0; k < n; k++) {
        s = tensor_step(ctx, 2);
        if (s != MESH_OK)
            return s;
        if (ua[k] != mesh_tensor_kron_output_ids(op)[k])
            return MESH_INVALID;
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if (ud[k] != mesh_tensor_kron_rows(op)[k])
            return MESH_INVALID;
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if (va[k] != mesh_tensor_kron_input_ids(op)[k])
            return MESH_INVALID;
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if (vd[k] != mesh_tensor_kron_columns(op)[k])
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
    MeshDomain d = in[0]->meta.info.domain;
    MeshNum total = {0}, product = {0}, local = {0}, a = {0}, z = {0}, t = {0};
    s = mesh_num_i64(ctx, d, 0, &total);
    if (s != MESH_OK)
        goto done;
    if (metered)
        mesh_api_work_stage(ctx, "tensor transfer cells");
    size_t kr = op->meta.layout[MESH_PRODUCT_TERMS], ks = op->meta.layout[MESH_PRODUCT_STRIDE];
    for (size_t i = 0; i < ur; i++) {
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            goto done;
        for (size_t j = 0; j < kr; j++) {
            s = tensor_step(ctx, 1);
            if (s != MESH_OK)
                goto done;
            for (size_t h = 0; h < vr; h++) {
                s = tensor_step(ctx, 1);
                if (s != MESH_OK)
                    goto done;
                s = mesh_num_i64(ctx, d, 1, &product);
                if (s != MESH_OK)
                    goto done;
                size_t uo = 0, vo = 0, ao = 0;
                for (size_t k = 0; k < n; k++) {
                    s = tensor_step(ctx, 1);
                    if (s != MESH_OK)
                        goto done;
                    size_t rows = (size_t)mesh_tensor_kron_rows(op)[k],
                           cols = (size_t)mesh_tensor_kron_columns(op)[k];
                    s = mesh_num_i64(ctx, d, 0, &local);
                    if (s != MESH_OK)
                        goto done;
                    for (size_t x = 0; x < rows; x++) {
                        s = tensor_step(ctx, 1);
                        if (s != MESH_OK)
                            goto done;
                        for (size_t y = 0; y < cols; y++) {
                            /* Visit and eight scalar operations for the two input indices. */
                            s = tensor_step(ctx, 9);
                            if (s != MESH_OK)
                                goto done;
                            s = mesh_num_mul(ctx, d, &uf[i * us + uo + x],
                                             &mesh_tensor_kron_cells(op)[j * ks + ao + x * cols + y], &a);
                            if (s != MESH_OK)
                                goto done;
                            s = tensor_step(ctx, 3);
                            if (s != MESH_OK)
                                goto done;
                            s = mesh_num_mul(ctx, d, &a, &vf[h * vs + vo + y], &z);
                            mesh_num_clear(ctx, &a);
                            if (s != MESH_OK)
                                goto done;
                            s = mesh_num_add(ctx, d, &local, &z, &t);
                            mesh_num_clear(ctx, &z);
                            if (s != MESH_OK)
                                goto done;
                            mesh_num_clear(ctx, &local);
                            local = t;
                            t = (MeshNum){0};
                        }
                    }
                    s = mesh_num_mul(ctx, d, &product, &local, &t);
                    mesh_num_clear(ctx, &local);
                    if (s != MESH_OK)
                        goto done;
                    mesh_num_clear(ctx, &product);
                    product = t;
                    t = (MeshNum){0};
                    s = tensor_step(ctx, 4);
                    if (s != MESH_OK)
                        goto done;
                    uo += rows;
                    vo += cols;
                    ao += rows * cols;
                }
                s = mesh_num_add(ctx, d, &total, &product, &t);
                mesh_num_clear(ctx, &product);
                if (s != MESH_OK)
                    goto done;
                mesh_num_clear(ctx, &total);
                total = t;
                t = (MeshNum){0};
            }
        }
    }
    if (metered)
        mesh_api_work_stage(ctx, "tensor transfer result");
    s = mesh_native_number(ctx, d, &total, out);
done:
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &product);
    mesh_num_clear(ctx, &local);
    mesh_num_clear(ctx, &a);
    mesh_num_clear(ctx, &z);
    mesh_num_clear(ctx, &t);
    if (!metered)
        mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_tensor_probe_mpo_transfer(MeshContext *ctx, const MeshMetadata *const *in, const MeshRequest *req,
                                             MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count || !in[1] || !in[2])
        return MESH_INVALID;
    size_t n = in[0]->layout[MESH_TRAIN_AXES], rank, bits = 64, ops, sw, scratch, heap, tmp;
    if (n != in[1]->layout[MESH_TRAIN_AXES] || n != in[2]->layout[MESH_TRAIN_AXES] ||
        in[0]->info.domain != in[1]->info.domain || in[0]->info.domain != in[2]->info.domain)
        return MESH_INVALID;
    size_t visits = SIZE_MAX, candidate, left_pairs, right_pairs;
    if (mesh_api_mul_size(in[0]->layout[MESH_TRAIN_CELLS], in[1]->layout[MESH_TRAIN_CELLS], &candidate) &&
        mesh_api_mul_size(candidate, in[2]->layout[MESH_TRAIN_CELLS], &candidate))
        visits = candidate;
    /* The MPO cell already fixes the shared row, column, and both of its
     * bonds. Only the local bond pairs of the two trains remain to visit. */
    if (mesh_tensor_local_bond_pairs(in[0], &left_pairs) &&
        mesh_tensor_local_bond_pairs(in[2], &right_pairs) &&
        mesh_api_mul_size(in[1]->layout[MESH_TRAIN_CELLS], left_pairs, &candidate) &&
        mesh_api_mul_size(candidate, right_pairs, &candidate) && candidate < visits)
        visits = candidate;
    /* A visit performs three multiplications and one addition. At most
     * one destination is initialized per visit. Retain the larger allowance
     * for reduction of rational intermediates. */
    const size_t steps = in[0]->info.domain == MESH_DOMAIN_Q ? 8 : 5;
    if (!mesh_api_mul_size(in[0]->layout[MESH_TRAIN_MAX_RANK], in[1]->layout[MESH_TRAIN_MAX_RANK], &rank) ||
        !mesh_api_mul_size(rank, in[2]->layout[MESH_TRAIN_MAX_RANK], &rank) ||
        !mesh_api_mul_size(visits, steps, &ops))
        return MESH_RANGE;
    if (in[0]->info.domain != MESH_DOMAIN_INTERVAL) {
        size_t op_bits;
        if (!mesh_tensor_tt_reduction_bits(in[0], in[2], &bits) ||
            !mesh_tensor_lifted_tt_bits(in[1], &op_bits) || !mesh_api_add_size(bits, op_bits, &bits))
            return MESH_RANGE;
        /* Even a zero operator starts with a unit boundary. */
        if (!bits)
            bits = 1;
    }
    if (!mesh_num_bound(in[0]->info.domain, bits, &sw, &scratch) || !mesh_api_add_size(ops, 1, &ops))
        return MESH_RANGE;
    if (in[0]->info.domain == MESH_DOMAIN_Z || in[0]->info.domain == MESH_DOMAIN_NAT) {
        /* Each partial product lies within the lifted width. A multiply
         * of w-limb integers charges at most w*w + 4*w + 1 including
         * reserve. Addition costs at most 4*w + 3 before compaction.
         * Compacting to inline storage can cost another w + 1 for
         * w >= 2. A product compacted this way has at most three
         * input limbs in total. The common ceiling covers both cases
         * and the single-unit destination initialization. */
        const size_t words = bits / 32 + 1;
        if (!mesh_api_mul_size(words, words + 4, &sw) || !mesh_api_add_size(sw, 3, &sw))
            return MESH_RANGE;
    }
    if (!mesh_api_mul_size(ops, sw, &bound->work) || !mesh_api_add_size(bound->work, 4096, &bound->work) ||
        !mesh_api_mul_size(rank, 2, &tmp) || !mesh_api_mul_size(tmp, sizeof(MeshNum), &heap) ||
        !mesh_api_add_size(scratch, heap, &scratch) ||
        !mesh_num_heap_bound(in[0]->info.domain, bits, tmp, &heap) ||
        !mesh_api_add_size(scratch, heap, &scratch) || !mesh_api_add_size(scratch, 4096, &bound->live_bytes))
        return MESH_RANGE;
    /* All seven loop prefixes and the departing bond are bounded by
     * the nonempty innermost iteration. Shape and core offsets are
     * charged separately per axis. */
    if (mesh_api_v2(ctx) &&
        (!tensor_transfer_work(visits, 34, n, 20, &bound->work) ||
         !tensor_scratch_work(rank, &bound->work)))
        return MESH_RANGE;
    *out = mesh_native_scalar_metadata(in[0]->info.domain, bits);
    return MESH_OK;
}

static MeshApiStatus validate_mpo_transfer_shape(MeshContext *ctx, const MeshValue *u,
                                                 const MeshValue *op, const MeshValue *v, size_t n)
{
    if (mesh_api_v2(ctx))
        mesh_api_work_stage(ctx, "tensor transfer shape");
    for (size_t k = 0; k < n; k++) {
        MeshApiStatus s = tensor_step(ctx, 2);
        if (s != MESH_OK)
            return s;
        if (mesh_tensor_ids(u)[k] != mesh_tensor_mpo_output_ids(op)[k])
            return MESH_INVALID;
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if (mesh_tensor_dims(u)[k] != mesh_tensor_mpo_rows(op)[k])
            return MESH_INVALID;
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if (mesh_tensor_ids(v)[k] != mesh_tensor_mpo_input_ids(op)[k])
            return MESH_INVALID;
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if (mesh_tensor_dims(v)[k] != mesh_tensor_mpo_columns(op)[k])
            return MESH_INVALID;
    }
    return MESH_OK;
}

typedef struct {
    const MeshNum *left;
    const MeshNum *op;
    const MeshNum *right;
    size_t left_in, left_out;
    size_t op_in, op_out;
    size_t right_in, right_out;
    size_t rows, columns;
} MpoTransferCore;

/* The incoming boundary sums the matched physical indices of earlier cores.
 * Each output slot fixes three outgoing bonds and extends that sum by one core. */
static MeshApiStatus extend_mpo_transfer(MeshContext *ctx, MeshDomain domain, const MpoTransferCore *core,
                                         const MeshNum *incoming, MeshNum *outgoing)
{
    const size_t left_in = core->left_in, left_out = core->left_out;
    const size_t op_in = core->op_in, op_out = core->op_out;
    const size_t right_in = core->right_in, right_out = core->right_out;
    const size_t rows = core->rows, columns = core->columns;
    MeshNum left_op = {0}, local = {0}, weighted = {0}, sum = {0};
    MeshApiStatus s = MESH_OK;
    for (size_t ju = 0; ju < left_out; ju++) {
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            goto done;
        for (size_t jo = 0; jo < op_out; jo++) {
            s = tensor_step(ctx, 1);
            if (s != MESH_OK)
                goto done;
            for (size_t jv = 0; jv < right_out; jv++) {
                s = tensor_step(ctx, 5);
                if (s != MESH_OK)
                    goto done;
                size_t dest = (ju * op_out + jo) * right_out + jv;
                s = mesh_num_i64(ctx, domain, 0, &outgoing[dest]);
                if (s != MESH_OK)
                    goto done;
                for (size_t iu = 0; iu < left_in; iu++) {
                    s = tensor_step(ctx, 1);
                    if (s != MESH_OK)
                        goto done;
                    for (size_t io = 0; io < op_in; io++) {
                        s = tensor_step(ctx, 1);
                        if (s != MESH_OK)
                            goto done;
                        for (size_t iv = 0; iv < right_in; iv++) {
                            s = tensor_step(ctx, 1);
                            if (s != MESH_OK)
                                goto done;
                            for (size_t x = 0; x < rows; x++) {
                                s = tensor_step(ctx, 1);
                                if (s != MESH_OK)
                                    goto done;
                                for (size_t y = 0; y < columns; y++) {
                                    s = tensor_step(ctx, 13);
                                    if (s != MESH_OK)
                                        goto done;
                                    s = mesh_num_mul(
                                        ctx, domain, &core->left[(iu * rows + x) * left_out + ju],
                                        &core->op[((io * rows + x) * columns + y) * op_out + jo],
                                        &left_op);
                                    if (s != MESH_OK)
                                        goto done;
                                    s = tensor_step(ctx, 5);
                                    if (s != MESH_OK)
                                        goto done;
                                    s = mesh_num_mul(
                                        ctx, domain, &left_op, &core->right[(iv * columns + y) * right_out + jv],
                                        &local);
                                    mesh_num_clear(ctx, &left_op);
                                    if (s != MESH_OK)
                                        goto done;
                                    s = tensor_step(ctx, 4);
                                    if (s != MESH_OK)
                                        goto done;
                                    s = mesh_num_mul(ctx, domain, &local,
                                                     &incoming[(iu * op_in + io) * right_in + iv], &weighted);
                                    mesh_num_clear(ctx, &local);
                                    if (s != MESH_OK)
                                        goto done;
                                    s = mesh_num_add(ctx, domain, &outgoing[dest], &weighted, &sum);
                                    mesh_num_clear(ctx, &weighted);
                                    if (s != MESH_OK)
                                        goto done;
                                    mesh_num_clear(ctx, &outgoing[dest]);
                                    outgoing[dest] = sum;
                                    sum = (MeshNum){0};
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return MESH_OK;
done:
    mesh_num_clear(ctx, &left_op);
    mesh_num_clear(ctx, &local);
    mesh_num_clear(ctx, &weighted);
    mesh_num_clear(ctx, &sum);
    return s;
}

MeshApiStatus mesh_tensor_run_mpo_transfer(MeshContext *ctx, const MeshValue *const *in,
                                           const MeshRequest *req, MeshValue **out)
{
    const MeshValue *u = in[0], *op = in[1], *v = in[2];
    const MeshMetadata *im[] = {&u->meta, &op->meta, &v->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_tensor_probe_mpo_transfer(NULL, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    size_t n = u->meta.layout[MESH_TRAIN_AXES];
    s = validate_mpo_transfer_shape(ctx, u, op, v, n);
    if (s != MESH_OK)
        return s;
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
    size_t rank = 0, bytes = 0;
    MeshNum *incoming = NULL, *outgoing = NULL;
    MeshDomain d = u->meta.info.domain;
    s = tensor_step(ctx, 3);
    if (s != MESH_OK)
        goto done;
    if (!mesh_api_mul_size(u->meta.layout[MESH_TRAIN_MAX_RANK], op->meta.layout[MESH_TRAIN_MAX_RANK],
                           &rank) ||
        !mesh_api_mul_size(rank, v->meta.layout[MESH_TRAIN_MAX_RANK], &rank) ||
        !mesh_api_mul_size(rank, sizeof(MeshNum), &bytes)) {
        s = MESH_RANGE;
        goto done;
    }
    s = tensor_zero_scratch(ctx, rank, bytes, &incoming);
    if (s != MESH_OK)
        goto done;
    s = tensor_zero_scratch(ctx, rank, bytes, &outgoing);
    if (s != MESH_OK)
        goto done;
    s = mesh_num_i64(ctx, d, 1, &incoming[0]);
    if (s != MESH_OK)
        goto done;
    if (metered)
        mesh_api_work_stage(ctx, "tensor transfer cells");
    size_t ou = 0, oo = 0, ov = 0;
    for (size_t k = 0; k < n; k++) {
        s = tensor_step(ctx, 2);
        if (s != MESH_OK)
            goto done;
        size_t lu = (size_t)mesh_tensor_ranks(u)[k], ru = (size_t)mesh_tensor_ranks(u)[k + 1],
               lo = (size_t)mesh_tensor_mpo_ranks(op)[k], ro = (size_t)mesh_tensor_mpo_ranks(op)[k + 1],
               lv = (size_t)mesh_tensor_ranks(v)[k], rv = (size_t)mesh_tensor_ranks(v)[k + 1],
               rows = (size_t)mesh_tensor_mpo_rows(op)[k], cols = (size_t)mesh_tensor_mpo_columns(op)[k];
        const MpoTransferCore core = {
            .left = mesh_tensor_cells(u) + ou,
            .op = mesh_tensor_mpo_cells(op) + oo,
            .right = mesh_tensor_cells(v) + ov,
            .left_in = lu,
            .left_out = ru,
            .op_in = lo,
            .op_out = ro,
            .right_in = lv,
            .right_out = rv,
            .rows = rows,
            .columns = cols,
        };
        s = extend_mpo_transfer(ctx, d, &core, incoming, outgoing);
        if (s != MESH_OK)
            goto done;
        s = tensor_step(ctx, 2);
        if (s != MESH_OK)
            goto done;
        const size_t used = lu * lo * lv;
        s = tensor_step(ctx, used);
        if (s != MESH_OK)
            goto done;
        for (size_t i = 0; i < used; i++)
            mesh_num_clear(ctx, &incoming[i]);
        /* Clearing the departing boundary leaves empty slots for the next core. */
        MeshNum *swap = incoming;
        incoming = outgoing;
        outgoing = swap;
        s = tensor_step(ctx, 10);
        if (s != MESH_OK)
            goto done;
        ou += lu * rows * ru;
        oo += lo * rows * cols * ro;
        ov += lv * cols * rv;
    }
    if (metered)
        mesh_api_work_stage(ctx, "tensor transfer result");
    s = mesh_native_number(ctx, d, &incoming[0], out);
done:
    if (incoming) {
        for (size_t i = 0; i < rank; i++)
            mesh_num_clear(ctx, &incoming[i]);
        mesh_api_free(ctx, incoming, bytes);
    }
    if (outgoing) {
        for (size_t i = 0; i < rank; i++)
            mesh_num_clear(ctx, &outgoing[i]);
        mesh_api_free(ctx, outgoing, bytes);
    }
    if (!metered)
        mesh_api_end_kernel(ctx);
    return s;
}
