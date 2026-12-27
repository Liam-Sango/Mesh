/* S17 — kronecker operator algebra. */
/* Store a sum of tensor products of local matrices. Each term can act on every axis. Match the
 * contracted axes and dimensions. Trace requires square local matrices. */
/* R terms occupy R Σ m_i n_i coefficients. Apply and composition pair terms and multiply local
 * factors. */

#include "specialists/linear/tensor_module.h"

static MeshApiStatus run_kronecker_binary(MeshContext *ctx, const MeshBuiltinRoute *route,
                                          const MeshValue *const *in, const MeshRequest *req,
                                          const MeshMetadata *m, const MeshApiBound *b, MeshValue **out);

MeshApiStatus mesh_tensor_import_kronecker(MeshContext *ctx, const void *p, size_t sz, MeshValue **out)
{
    if (!p || !out)
        return MESH_INVALID;
    const uint64_t *oa, *ia, *od, *id;
    const int64_t *ic = NULL;
    const MeshNumberInput *nc = NULL;
    size_t n, r, count;
    MeshDomain domain;
    if (sz == sizeof(MeshKroneckerInput)) {
        const MeshKroneckerInput *x = p;
        oa = x->output_axis_ids;
        ia = x->input_axis_ids;
        od = x->output_arities;
        id = x->input_arities;
        n = x->axis_count;
        r = x->term_count;
        count = x->coefficient_count;
        nc = x->coefficients;
        domain = x->domain;
    } else if (sz == sizeof(MeshKroneckerI64Input)) {
        const MeshKroneckerI64Input *x = p;
        oa = x->output_axis_ids;
        ia = x->input_axis_ids;
        od = x->output_arities;
        id = x->input_arities;
        n = x->axis_count;
        r = x->term_count;
        count = x->coefficient_count;
        ic = x->coefficients;
        domain = MESH_DOMAIN_Z;
    } else
        return MESH_INVALID;
    if (!n || !oa || !ia || !od || !id || (count && !ic && !nc) ||
        (domain != MESH_DOMAIN_Z && domain != MESH_DOMAIN_Q && domain != MESH_DOMAIN_INTERVAL))
        return MESH_INVALID;
    size_t scan, sum = 0, output_sum = 0, input_sum = 0, tmp, actual, bytes;
    if (!mesh_api_mul_size(n, n, &scan) || !mesh_api_add_size(scan, count, &scan) ||
        !mesh_api_add_size(scan, 1, &scan))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_charge(ctx, scan);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < n; i++) {
        if (!od[i] || !id[i] || od[i] > SIZE_MAX || id[i] > SIZE_MAX)
            return MESH_INVALID;
        for (size_t j = 0; j < i; j++)
            if (oa[i] == oa[j] || ia[i] == ia[j])
                return MESH_INVALID;
        if (!mesh_api_mul_size((size_t)od[i], (size_t)id[i], &tmp) || !mesh_api_add_size(sum, tmp, &sum) ||
            !mesh_api_add_size(output_sum, (size_t)od[i], &output_sum) ||
            !mesh_api_add_size(input_sum, (size_t)id[i], &input_sum))
            return MESH_RANGE;
    }
    if (!mesh_api_mul_size(r, sum, &actual))
        return MESH_RANGE;
    if (actual != count)
        return MESH_INVALID;
    if (!mesh_api_mul_size(n, 4 * sizeof(uint64_t), &bytes) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &tmp) || !mesh_api_add_size(bytes, tmp, &bytes))
        return MESH_RANGE;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_KRONECKER, bytes, n, n);
    m.layout[MESH_PRODUCT_AXES] = n;
    m.layout[MESH_PRODUCT_TERMS] = r;
    m.layout[MESH_PRODUCT_CAPACITY] = r;
    m.layout[MESH_PRODUCT_STRIDE] = sum;
    m.exponent_upper = output_sum;
    m.axis_count_high = input_sum;
    m.info.domain = domain;
    m.info.rank_upper = r;
    m.info.terms_upper = r;
    m.info.coefficient_bits_upper = 0;
    m.info.guarantee = domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    s = mesh_api_check_metadata(ctx, &m);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &m, bytes, &v);
    if (s != MESH_OK)
        return s;
    memcpy(mesh_tensor_kron_output_ids(v), oa, n * sizeof(uint64_t));
    memcpy(mesh_tensor_kron_input_ids(v), ia, n * sizeof(uint64_t));
    memcpy(mesh_tensor_kron_rows(v), od, n * sizeof(uint64_t));
    memcpy(mesh_tensor_kron_columns(v), id, n * sizeof(uint64_t));
    for (size_t i = 0; i < count; i++) {
        s = ic ? mesh_num_i64(ctx, domain, ic[i], &mesh_tensor_kron_cells(v)[i])
               : mesh_num_import(ctx, domain, &nc[i], &mesh_tensor_kron_cells(v)[i]);
        if (s != MESH_OK)
            goto done;
        size_t b = mesh_num_bits(domain, &mesh_tensor_kron_cells(v)[i]);
        if (b > v->meta.info.coefficient_bits_upper)
            v->meta.info.coefficient_bits_upper = b;
        if (!mesh_api_add_size(v->meta.retained_bytes, mesh_num_heap_bytes(&mesh_tensor_kron_cells(v)[i]),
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

MeshApiStatus mesh_tensor_probe_kronecker(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                          const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    if (route->input_count == 2) {
        bool apply = route->inputs[1] == MESH_KIND_CP;
        size_t n = in[0]->layout[MESH_PRODUCT_AXES], rank, sum, bytes, bits = 64, tmp, work, sw, scratch,
               heap;
        if (n != in[1]->layout[MESH_PRODUCT_AXES] || in[0]->info.domain != in[1]->info.domain)
            return MESH_INVALID;
        if (in[0]->axis_count_high > SIZE_MAX)
            return MESH_RANGE;
        const size_t shared = (size_t)in[0]->axis_count_high;
        const MeshDomain domain = in[0]->info.domain;
        if (!mesh_api_mul_size(in[0]->layout[MESH_PRODUCT_TERMS], in[1]->layout[MESH_PRODUCT_TERMS], &rank))
            return MESH_RANGE;
        if (domain != MESH_DOMAIN_INTERVAL) {
            size_t summands = 0;
            for (size_t k = shared ? shared - 1 : 0; k; k >>= 1)
                ++summands;
            /* A local matrix product entry uses one row and one column.
             * Lift the summands over the denominators of those two slices. */
            if (!mesh_api_add_size(in[0]->info.coefficient_bits_upper, in[1]->info.coefficient_bits_upper,
                                   &bits) ||
                (domain == MESH_DOMAIN_Q && !mesh_api_mul_size(bits, shared, &bits)) ||
                !mesh_api_add_size(bits, summands, &bits))
                return MESH_RANGE;
        }
        if (apply) {
            if (in[0]->exponent_upper > SIZE_MAX)
                return MESH_RANGE;
            sum = (size_t)in[0]->exponent_upper;
            MeshApiStatus s = mesh_separated_cp_metadata(in[0]->info.domain, n, rank, sum, bits, out, &bytes);
            if (s != MESH_OK)
                return s;
        } else {
            if (in[0]->exponent_upper > SIZE_MAX || in[1]->axis_count_high > SIZE_MAX ||
                !mesh_api_mul_size((size_t)in[0]->exponent_upper, (size_t)in[1]->axis_count_high, &sum))
                return MESH_RANGE;
            if (!mesh_api_mul_size(n, 4 * sizeof(uint64_t), &bytes) || !mesh_api_mul_size(rank, sum, &tmp) ||
                !mesh_api_mul_size(tmp, sizeof(MeshNum), &tmp) || !mesh_api_add_size(bytes, tmp, &bytes))
                return MESH_RANGE;
            *out = mesh_api_metadata(MESH_KIND_KRONECKER, bytes, n, n);
            out->layout[MESH_PRODUCT_AXES] = n;
            out->layout[MESH_PRODUCT_TERMS] = rank;
            out->layout[MESH_PRODUCT_CAPACITY] = rank;
            out->layout[MESH_PRODUCT_STRIDE] = sum;
            out->exponent_upper = in[0]->exponent_upper;
            out->axis_count_high = in[1]->axis_count_high;
            out->info.domain = in[0]->info.domain;
            out->info.guarantee = in[0]->info.guarantee;
            out->info.rank_upper = rank;
            out->info.terms_upper = rank;
            out->info.coefficient_bits_upper = bits;
            if (!mesh_api_mul_size(rank, sum, &tmp) ||
                !mesh_num_heap_bound(in[0]->info.domain, bits, tmp, &heap) ||
                !mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes))
                return MESH_RANGE;
        }
        if (!mesh_num_bound(in[0]->info.domain, bits, &sw, &scratch) ||
            !mesh_api_mul_size(rank, sum, &work) || !mesh_api_add_size(shared, 1, &tmp) ||
            !mesh_api_mul_size(work, tmp, &work) || !mesh_api_mul_size(work, 4, &work) ||
            !mesh_api_mul_size(work, sw, &work) || !mesh_api_add_size(work, 4096, &bound->work) ||
            !mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes) ||
            !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
            return MESH_RANGE;
        return MESH_OK;
    }
    const size_t n = in[0]->layout[MESH_PRODUCT_AXES], rank = in[0]->layout[MESH_PRODUCT_TERMS];
    const MeshDomain domain = in[0]->info.domain;
    const bool transpose = !strcmp(route->operation_id, "linear.transpose");
    size_t count, bits = in[0]->info.coefficient_bits_upper, ops, sw, scratch, heap;
    if (!mesh_api_mul_size(rank, in[0]->layout[MESH_PRODUCT_STRIDE], &count))
        return MESH_RANGE;
    if (!transpose && domain == MESH_DOMAIN_INTERVAL) {
        bits = 64;
    } else if (!transpose) {
        size_t trace_cells, term_bits = 0;
        for (size_t terms = rank ? rank - 1 : 0; terms; terms >>= 1)
            ++term_bits;
        if (in[0]->exponent_upper > SIZE_MAX || in[0]->exponent_upper < n ||
            !mesh_api_mul_size(rank, (size_t)in[0]->exponent_upper, &trace_cells) ||
            !mesh_api_mul_size(bits, domain == MESH_DOMAIN_Q ? trace_cells : n, &bits) ||
            !mesh_api_add_size(bits, (size_t)in[0]->exponent_upper - n, &bits) ||
            !mesh_api_add_size(bits, term_bits, &bits))
            return MESH_RANGE;
    }
    if (!mesh_num_bound(in[0]->info.domain, bits, &sw, &scratch) || !mesh_api_add_size(count, 1, &ops) ||
        !mesh_api_mul_size(ops, 4, &ops) || !mesh_api_mul_size(ops, sw, &bound->work) ||
        !mesh_api_add_size(bound->work, 4096, &bound->work))
        return MESH_RANGE;
    if (transpose) {
        *out = *in[0];
        out->exponent_upper = in[0]->axis_count_high;
        out->axis_count_high = in[0]->exponent_upper;
        if (!mesh_num_heap_bound(in[0]->info.domain, in[0]->info.coefficient_bits_upper, count, &heap) ||
            !mesh_api_add_size(out->retained_bytes, heap, &heap) ||
            !mesh_api_add_size(heap, scratch, &scratch))
            return MESH_RANGE;
    } else
        *out = mesh_native_scalar_metadata(in[0]->info.domain, bits);
    if (!mesh_api_add_size(scratch, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_tensor_run_kronecker(MeshContext *ctx, const MeshBuiltinRoute *route,
                                        const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const MeshValue *v = in[0];
    const MeshMetadata *im[] = {&v->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_tensor_probe_kronecker(route, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    if (route->input_count == 2)
        return run_kronecker_binary(ctx, route, in, req, &m, &b, out);
    size_t n = v->meta.layout[MESH_PRODUCT_AXES], r = v->meta.layout[MESH_PRODUCT_TERMS],
           sum = v->meta.layout[MESH_PRODUCT_STRIDE];
    bool transpose = !strcmp(route->operation_id, "linear.transpose");
    if (!transpose)
        for (size_t i = 0; i < n; i++)
            if (mesh_tensor_kron_rows(v)[i] != mesh_tensor_kron_columns(v)[i] ||
                mesh_tensor_kron_output_ids(v)[i] != mesh_tensor_kron_input_ids(v)[i])
                return MESH_INVALID;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *z = NULL;
    MeshNum total = {0}, prod = {0}, local = {0}, t = {0};
    MeshDomain domain = v->meta.info.domain;
    if (transpose) {
        s = mesh_native_new(ctx, &m, m.info.stored_bytes, &z);
        if (s != MESH_OK)
            goto done;
        memcpy(mesh_tensor_kron_output_ids(z), mesh_tensor_kron_input_ids(v), n * sizeof(uint64_t));
        memcpy(mesh_tensor_kron_input_ids(z), mesh_tensor_kron_output_ids(v), n * sizeof(uint64_t));
        memcpy(mesh_tensor_kron_rows(z), mesh_tensor_kron_columns(v), n * sizeof(uint64_t));
        memcpy(mesh_tensor_kron_columns(z), mesh_tensor_kron_rows(v), n * sizeof(uint64_t));
        for (size_t q = 0; q < r; q++) {
            size_t off = 0;
            for (size_t k = 0; k < n; k++) {
                size_t rows = (size_t)mesh_tensor_kron_rows(v)[k],
                       cols = (size_t)mesh_tensor_kron_columns(v)[k];
                for (size_t i = 0; i < rows; i++)
                    for (size_t j = 0; j < cols; j++) {
                        s = mesh_num_copy(ctx, &mesh_tensor_kron_cells(v)[q * sum + off + i * cols + j],
                                          &mesh_tensor_kron_cells(z)[q * sum + off + j * rows + i]);
                        if (s != MESH_OK)
                            goto done;
                    }
                off += rows * cols;
            }
        }
        *out = z;
        z = NULL;
        goto done;
    }
    s = mesh_num_i64(ctx, domain, 0, &total);
    if (s != MESH_OK)
        goto done;
    for (size_t q = 0; q < r; q++) {
        s = mesh_num_i64(ctx, domain, 1, &prod);
        if (s != MESH_OK)
            goto done;
        size_t off = 0;
        for (size_t k = 0; k < n; k++) {
            size_t d = (size_t)mesh_tensor_kron_rows(v)[k];
            s = mesh_num_i64(ctx, domain, 0, &local);
            if (s != MESH_OK)
                goto done;
            for (size_t i = 0; i < d; i++) {
                s = mesh_num_add(ctx, domain, &local, &mesh_tensor_kron_cells(v)[q * sum + off + i * d + i],
                                 &t);
                if (s != MESH_OK)
                    goto done;
                mesh_num_clear(ctx, &local);
                local = t;
                t = (MeshNum){0};
            }
            s = mesh_num_mul(ctx, domain, &prod, &local, &t);
            mesh_num_clear(ctx, &local);
            if (s != MESH_OK)
                goto done;
            mesh_num_clear(ctx, &prod);
            prod = t;
            t = (MeshNum){0};
            off += d * d;
        }
        s = mesh_num_add(ctx, domain, &total, &prod, &t);
        mesh_num_clear(ctx, &prod);
        if (s != MESH_OK)
            goto done;
        mesh_num_clear(ctx, &total);
        total = t;
        t = (MeshNum){0};
    }
    s = mesh_native_number(ctx, domain, &total, out);
done:
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &prod);
    mesh_num_clear(ctx, &local);
    mesh_num_clear(ctx, &t);
    if (z)
        mesh_value_release(z);
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus run_kronecker_binary(MeshContext *ctx, const MeshBuiltinRoute *route,
                                          const MeshValue *const *in, const MeshRequest *req,
                                          const MeshMetadata *m, const MeshApiBound *b, MeshValue **out)
{
    (void)req;
    const MeshValue *v = in[0], *w = in[1];
    bool apply = route->inputs[1] == MESH_KIND_CP;
    size_t n = v->meta.layout[MESH_PRODUCT_AXES], r = v->meta.layout[MESH_PRODUCT_TERMS],
           sum = v->meta.layout[MESH_PRODUCT_STRIDE], wr, ws, wn;
    const uint64_t *wa, *wd;
    const MeshNum *wf;
    MeshMetadata exact;
    if (apply) {
        MeshApiStatus s = mesh_separated_cp_view(w, &wn, &wr, &ws, &wa, &wd, &wf);
        if (s != MESH_OK)
            return s;
        for (size_t k = 0; k < n; k++)
            if (mesh_tensor_kron_input_ids(v)[k] != wa[k] || mesh_tensor_kron_columns(v)[k] != wd[k])
                return MESH_INVALID;
    } else {
        wn = w->meta.layout[MESH_PRODUCT_AXES];
        wr = w->meta.layout[MESH_PRODUCT_TERMS];
        ws = w->meta.layout[MESH_PRODUCT_STRIDE];
        wa = mesh_tensor_kron_output_ids(w);
        wd = mesh_tensor_kron_rows(w);
        wf = mesh_tensor_kron_cells(w);
        for (size_t k = 0; k < n; k++)
            if (mesh_tensor_kron_input_ids(v)[k] != wa[k] || mesh_tensor_kron_columns(v)[k] != wd[k])
                return MESH_INVALID;
        size_t terms = 0;
        for (size_t k = 0; k < n; k++) {
            size_t local;
            if (!mesh_api_mul_size((size_t)mesh_tensor_kron_rows(v)[k],
                                   (size_t)mesh_tensor_kron_columns(w)[k], &local) ||
                !mesh_api_add_size(terms, local, &terms))
                return MESH_RANGE;
        }
        if (terms > m->layout[MESH_PRODUCT_STRIDE])
            return MESH_RANGE;
        const MeshApiStatus status = mesh_tensor_kron_metadata(
            m->info.domain, n, m->layout[MESH_PRODUCT_TERMS], (size_t)m->exponent_upper, terms,
            m->info.coefficient_bits_upper, &exact);
        if (status != MESH_OK)
            return status;
        exact.axis_count_high = m->axis_count_high;
        m = &exact;
    }
    (void)wn;
    MeshApiStatus s = mesh_api_check_metadata(ctx, m);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, b->work, b->live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b->work);
    if (s != MESH_OK)
        return s;
    MeshValue *z = NULL;
    MeshNum product = {0}, temp = {0};
    MeshDomain domain = v->meta.info.domain;
    size_t actual_bits = 0, retained;
    s = mesh_native_new(ctx, m, m->info.stored_bytes, &z);
    if (s != MESH_OK)
        goto done;
    if (!mesh_api_add_size(sizeof *z, z->data.native.bytes, &retained)) {
        s = MESH_RANGE;
        goto done;
    }
    uint64_t *za, *zd;
    MeshNum *zf;
    if (apply) {
        za = z->data.native.payload;
        zd = za + n;
        zf = (MeshNum *)(void *)(zd + n);
        memcpy(za, mesh_tensor_kron_output_ids(v), n * sizeof(uint64_t));
        memcpy(zd, mesh_tensor_kron_rows(v), n * sizeof(uint64_t));
    } else {
        memcpy(mesh_tensor_kron_output_ids(z), mesh_tensor_kron_output_ids(v), n * sizeof(uint64_t));
        memcpy(mesh_tensor_kron_input_ids(z), mesh_tensor_kron_input_ids(w), n * sizeof(uint64_t));
        memcpy(mesh_tensor_kron_rows(z), mesh_tensor_kron_rows(v), n * sizeof(uint64_t));
        memcpy(mesh_tensor_kron_columns(z), mesh_tensor_kron_columns(w), n * sizeof(uint64_t));
        zf = mesh_tensor_kron_cells(z);
    }
    for (size_t a = 0; a < r; a++)
        for (size_t c = 0; c < wr; c++) {
            size_t vo = 0, wo = 0, zo = 0, term = a * wr + c;
            for (size_t k = 0; k < n; k++) {
                size_t rows = (size_t)mesh_tensor_kron_rows(v)[k],
                       shared = (size_t)mesh_tensor_kron_columns(v)[k],
                       cols = apply ? 1 : (size_t)mesh_tensor_kron_columns(w)[k];
                for (size_t i = 0; i < rows; i++)
                    for (size_t j = 0; j < cols; j++) {
                        MeshNum *dest = &zf[term * m->layout[MESH_PRODUCT_STRIDE] + zo + i * cols + j];
                        s = mesh_num_i64(ctx, domain, 0, dest);
                        if (s != MESH_OK)
                            goto done;
                        for (size_t x = 0; x < shared; x++) {
                            const MeshNum *left = &mesh_tensor_kron_cells(v)[a * sum + vo + i * shared + x];
                            const MeshNum *right =
                                apply ? &wf[c * ws + wo + x] : &wf[c * ws + wo + x * cols + j];
                            s = mesh_num_mul(ctx, domain, left, right, &product);
                            if (s != MESH_OK)
                                goto done;
                            s = mesh_num_add(ctx, domain, dest, &product, &temp);
                            mesh_num_clear(ctx, &product);
                            if (s != MESH_OK)
                                goto done;
                            mesh_num_clear(ctx, dest);
                            *dest = temp;
                            temp = (MeshNum){0};
                        }
                        size_t width = mesh_num_bits(domain, dest);
                        if (width > actual_bits)
                            actual_bits = width;
                        if (!mesh_api_add_size(retained, mesh_num_heap_bytes(dest), &retained)) {
                            s = MESH_RANGE;
                            goto done;
                        }
                    }
                vo += rows * shared;
                wo += apply ? shared : shared * cols;
                zo += rows * cols;
            }
        }
    z->meta.info.coefficient_bits_upper = actual_bits;
    z->meta.retained_bytes = retained;
    *out = z;
    z = NULL;
done:
    mesh_num_clear(ctx, &product);
    mesh_num_clear(ctx, &temp);
    if (z)
        mesh_value_release(z);
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_tensor_probe_k_to_mpo(const MeshMetadata *in, const MeshRequest *req, MeshMetadata *out,
                                         MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    const size_t n = in->layout[MESH_PRODUCT_AXES], terms = in->layout[MESH_PRODUCT_TERMS];
    const size_t rank = n == 1 || !terms ? 1 : terms;
    const MeshDomain domain = in->info.domain;
    size_t count = in->layout[MESH_PRODUCT_STRIDE], bits = in->info.coefficient_bits_upper;
    size_t bytes, tmp, sw, scratch, heap, work;
    if (n > 1) {
        /* Boundary cores have one bond of rank one. Each contains at least
         * one local matrix entry before that bond is expanded. */
        size_t doubled_rank;
        if (count < 2 || !mesh_api_mul_size(rank, 2, &doubled_rank) || !mesh_api_mul_size(rank, rank, &tmp) ||
            !mesh_api_mul_size(count - 2, tmp, &count) || !mesh_api_add_size(count, doubled_rank, &count))
            return MESH_RANGE;
    }
    if (domain == MESH_DOMAIN_INTERVAL) {
        bits = 64;
    } else if (n == 1) {
        /* With one axis, the bridge adds all terms into the only core. */
        if ((domain == MESH_DOMAIN_Q && !mesh_api_mul_size(bits, terms, &bits)) ||
            !mesh_api_add_size(bits, mesh_api_ceil_log2(terms), &bits))
            return MESH_RANGE;
    }
    if (!mesh_api_add_size(n == 1 ? terms : 0, 1, &work) || !mesh_api_mul_size(count, work, &work) ||
        !mesh_api_mul_size(n, 5, &bytes) || !mesh_api_add_size(bytes, 1, &bytes) ||
        !mesh_api_mul_size(bytes, sizeof(uint64_t), &bytes) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &tmp) || !mesh_api_add_size(bytes, tmp, &bytes) ||
        !mesh_num_bound(domain, bits, &sw, &scratch) || !mesh_api_mul_size(work, sw, &work) ||
        !mesh_api_add_size(work, 4096, &bound->work) || !mesh_num_heap_bound(domain, bits, count, &heap))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_MPO, bytes, n, n);
    out->layout[MESH_TRAIN_AXES] = n;
    out->layout[MESH_TRAIN_CELLS] = count;
    out->layout[MESH_TRAIN_MAX_RANK] = rank;
    out->axis_count_high = in->axis_count_high;
    out->exponent_upper = in->exponent_upper;
    out->info.domain = in->info.domain;
    out->info.guarantee = in->info.guarantee;
    out->info.rank_upper = rank;
    out->info.coefficient_bits_upper = bits;
    if (!mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ||
        !mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_tensor_run_k_to_mpo(MeshContext *ctx, const MeshValue *v, const MeshRequest *req,
                                       MeshValue **out)
{
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_tensor_probe_k_to_mpo(&v->meta, req, &m, &b);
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
    size_t n = v->meta.layout[MESH_PRODUCT_AXES], rank = v->meta.layout[MESH_PRODUCT_TERMS],
           sum = v->meta.layout[MESH_PRODUCT_STRIDE];
    MeshValue *z = NULL;
    MeshNum t = {0};
    MeshDomain domain = v->meta.info.domain;
    s = mesh_native_new(ctx, &m, m.info.stored_bytes, &z);
    if (s != MESH_OK)
        goto done;
    memcpy(mesh_tensor_mpo_output_ids(z), mesh_tensor_kron_output_ids(v), n * sizeof(uint64_t));
    memcpy(mesh_tensor_mpo_input_ids(z), mesh_tensor_kron_input_ids(v), n * sizeof(uint64_t));
    memcpy(mesh_tensor_mpo_rows(z), mesh_tensor_kron_rows(v), n * sizeof(uint64_t));
    memcpy(mesh_tensor_mpo_columns(z), mesh_tensor_kron_columns(v), n * sizeof(uint64_t));
    mesh_tensor_mpo_ranks(z)[0] = mesh_tensor_mpo_ranks(z)[n] = 1;
    for (size_t k = 1; k < n; k++)
        mesh_tensor_mpo_ranks(z)[k] = rank ? rank : 1;
    size_t off = 0, foff = 0;
    for (size_t k = 0; k < n; k++) {
        size_t l = (size_t)mesh_tensor_mpo_ranks(z)[k], r = (size_t)mesh_tensor_mpo_ranks(z)[k + 1],
               rows = (size_t)mesh_tensor_mpo_rows(z)[k], cols = (size_t)mesh_tensor_mpo_columns(z)[k];
        for (size_t i = 0; i < l; i++)
            for (size_t x = 0; x < rows; x++)
                for (size_t y = 0; y < cols; y++)
                    for (size_t j = 0; j < r; j++) {
                        MeshNum *dst = &mesh_tensor_mpo_cells(z)[off + ((i * rows + x) * cols + y) * r + j];
                        if (n == 1) {
                            s = mesh_num_i64(ctx, domain, 0, dst);
                            if (s != MESH_OK)
                                goto done;
                            for (size_t term = 0; term < rank; term++) {
                                s = mesh_num_add(ctx, domain, dst,
                                                 &mesh_tensor_kron_cells(v)[term * sum + x * cols + y], &t);
                                if (s != MESH_OK)
                                    goto done;
                                mesh_num_clear(ctx, dst);
                                *dst = t;
                                t = (MeshNum){0};
                            }
                        } else if (rank && (k == 0 || k == n - 1 || i == j)) {
                            size_t term = k == 0 ? j : i;
                            s = mesh_num_copy(
                                ctx, &mesh_tensor_kron_cells(v)[term * sum + foff + x * cols + y], dst);
                            if (s != MESH_OK)
                                goto done;
                        } else {
                            s = mesh_num_i64(ctx, domain, 0, dst);
                            if (s != MESH_OK)
                                goto done;
                        }
                    }
        off += l * rows * cols * r;
        foff += rows * cols;
    }
    *out = z;
    z = NULL;
done:
    mesh_num_clear(ctx, &t);
    if (z)
        mesh_value_release(z);
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_tensor_kron_metadata(MeshDomain domain, size_t axes, size_t rank, size_t sum_out,
                                        size_t entries, size_t bits, MeshMetadata *out)
{
    size_t words, count;
    if (!mesh_api_mul_size(axes, 4, &words) || !mesh_api_mul_size(rank, entries, &count))
        return MESH_BUDGET;
    MeshApiStatus status =
        mesh_tensor_cell_metadata(MESH_KIND_KRONECKER, domain, axes, words, count, bits, out);
    if (status == MESH_OK) {
        out->layout[MESH_PRODUCT_TERMS] = rank;
        out->layout[MESH_PRODUCT_CAPACITY] = rank;
        out->layout[MESH_PRODUCT_STRIDE] = entries;
        out->exponent_upper = sum_out;
        out->axis_count_high = sum_out;
        out->info.rank_upper = rank;
        out->info.terms_upper = rank;
    }
    return status;
}

MeshApiStatus mesh_tensor_kron_new(MeshContext *ctx, const MeshMetadata *meta, const uint64_t *axis_ids,
                                   const uint64_t *arities, MeshValue **out, MeshNum **coefficients)
{
    if (meta->kind != MESH_KIND_KRONECKER)
        return MESH_INVALID;
    MeshApiStatus status = mesh_native_new(ctx, meta, meta->info.stored_bytes, out);
    if (status == MESH_OK) {
        size_t n = meta->layout[MESH_PRODUCT_AXES];
        if (n) {
            memcpy(mesh_tensor_kron_output_ids(*out), axis_ids, n * sizeof *axis_ids);
            memcpy(mesh_tensor_kron_input_ids(*out), axis_ids, n * sizeof *axis_ids);
            memcpy(mesh_tensor_kron_rows(*out), arities, n * sizeof *arities);
            memcpy(mesh_tensor_kron_columns(*out), arities, n * sizeof *arities);
        }
        *coefficients = mesh_tensor_kron_cells(*out);
    }
    return status;
}
