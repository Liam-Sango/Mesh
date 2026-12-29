/* S39 — mergeable sufficient statistics. */
/* Accumulate total weight, weighted feature sums and weighted outer products. Decode the mean and
 * population covariance. Weights are nonnegative. Zero-weight or zero-repeat groups contribute
 * nothing. Decoding requires positive total weight. */
/* For k groups of d features, accumulation uses O(kd²) arithmetic and O(d²) summary entries.
 * Merging takes O(d²) arithmetic. */

#include "specialists/process/process_module.h"

MeshApiStatus mesh_process_probe_stats(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                       const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    if (!strcmp(r->operation_id, "stats.summarize")) {
        if (req->attr_count)
            return MESH_INVALID;
        /* Imports already aggregate the rows. Summarize retains the summary. */
        *out = *in[0];
        *b = (MeshApiBound){.work = 1};
        return MESH_OK;
    }
    if (in[0]->layout[MESH_STATS_NUMERIC]) {
        if (req->attr_count)
            return MESH_INVALID;
        size_t d = in[0]->layout[MESH_STATS_DIMENSIONS], cells, count, bits, w, scratch, heap, work, live,
               ops;
        MeshDomain domain = in[0]->info.domain;
        const MeshMetadata *other = r->input_count == 2 ? in[1] : NULL;
        if (other && (other->layout[MESH_STATS_DIMENSIONS] != d || !other->layout[MESH_STATS_NUMERIC] ||
                      other->info.domain != domain))
            return MESH_INVALID;
        if (!mesh_api_mul_size(d, d, &cells) || !mesh_api_add_size(cells, d, &count) ||
            !mesh_api_add_size(count, 1, &count))
            return MESH_RANGE;
        bits = in[0]->info.coefficient_bits_upper;
        if (domain != MESH_DOMAIN_INTERVAL) {
            if (other) {
                /* Rational addition cross-multiplies the two operands and
                 * adds the numerator products before reduction. */
                if (!mesh_api_add_size(bits, other->info.coefficient_bits_upper, &bits) ||
                    !mesh_api_add_size(bits, 1, &bits))
                    return MESH_RANGE;
            } else if (!mesh_api_mul_size(bits, 8, &bits) || !mesh_api_add_size(bits, 16, &bits))
                return MESH_RANGE;
        }
        if (!mesh_num_bound(domain, bits, &w, &scratch) || !mesh_api_mul_size(count, other ? 8 : 32, &ops) ||
            !mesh_api_mul_size(ops, w, &work) || !mesh_api_add_size(work, 8192, &work) ||
            !mesh_api_mul_size(count, 4 * sizeof(MeshNum), &live) || !mesh_api_mul_size(count, 8, &ops) ||
            !mesh_num_heap_bound(domain, bits, ops, &heap) || !mesh_api_add_size(live, heap, &live) ||
            !mesh_api_add_size(live, scratch, &live) || !mesh_api_add_size(live, 8192, &live))
            return MESH_RANGE;
        if (!other) {
            *out = mesh_api_metadata(MESH_KIND_TUPLE, 0, 0, 0);
            out->info.guarantee =
                domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
            if (domain == MESH_DOMAIN_INTERVAL &&
                !mesh_api_add_size(count, 2, &out->layout[MESH_TUPLE_TOLERANCE_ITEMS]))
                return MESH_RANGE;
        } else {
            size_t bytes;
            if (!mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
                !mesh_api_add_size(bytes, sizeof(NumericStats), &bytes) ||
                !mesh_num_heap_bound(domain, bits, count, &heap))
                return MESH_RANGE;
            *out = *in[0];
            out->info.coefficient_bits_upper = bits;
            if (!mesh_api_add_size(bytes, heap, &out->info.stored_bytes) ||
                !mesh_api_add_size(sizeof(MeshValue), out->info.stored_bytes, &out->retained_bytes) ||
                !mesh_api_add_size(live, out->retained_bytes, &live))
                return MESH_RANGE;
        }
        b->work = work;
        b->live_bytes = live;
        return MESH_OK;
    }

    if (req->attr_count)
        return MESH_INVALID;
    size_t d = in[0]->layout[MESH_STATS_DIMENSIONS], count, bytes, work, live;
    if (r->input_count == 2 &&
        (in[1]->layout[MESH_STATS_DIMENSIONS] != d || in[1]->layout[MESH_STATS_NUMERIC]))
        return MESH_INVALID;
    if (!mesh_process_stats_size(d, &count, &bytes) || !mesh_api_mul_size(count, 32768, &work) ||
        !mesh_api_add_size(work, 8192, &work) || !mesh_api_mul_size(count, 512, &live) ||
        !mesh_api_add_size(live, 8192, &live))
        return MESH_RANGE;
    b->work = work;
    b->live_bytes = live;
    *out = !strcmp(r->operation_id, "distribution.moments12") ? mesh_api_metadata(MESH_KIND_TUPLE, 0, 0, 0)
                                                              : *in[0];
    return MESH_OK;
}

bool mesh_process_stats_size(size_t d, size_t *count, size_t *bytes)
{
    size_t n;
    if (!mesh_api_mul_size(d, d, &n) || !mesh_api_add_size(n, d, &n) || !mesh_api_add_size(n, 1, &n) ||
        !mesh_api_mul_size(n, sizeof(int64_t), bytes) || !mesh_api_add_size(*bytes, sizeof(Stats), bytes))
        return false;
    *count = n;
    return true;
}

MeshApiStatus mesh_process_import_stats(MeshContext *ctx, const void *input, size_t size, MeshValue **out)
{
    if (!input || size != sizeof(MeshStatsInput))
        return MESH_INVALID;
    const MeshStatsInput *x = input;
    size_t count, bytes, work, live, ops;
    if (!x->dimensions || (x->groups && (!x->rows || !x->weights || !x->repeats)))
        return MESH_INVALID;
    if (!mesh_process_stats_size(x->dimensions, &count, &bytes) ||
        !mesh_api_mul_size(x->groups, count, &ops) || !mesh_api_mul_size(ops, 16, &work) ||
        !mesh_api_add_size(work, bytes, &work) || !mesh_api_add_size(work, 4096, &work) ||
        !mesh_api_add_size(bytes, sizeof(MeshValue), &live))
        return MESH_RANGE;
    if (count > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_STATS, bytes, 0, count);
    m.layout[MESH_STATS_DIMENSIONS] = x->dimensions;
    m.info.domain = MESH_DOMAIN_Z;
    m.info.coefficient_bits_upper = 63;
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s != MESH_OK)
        goto stats_done;
    Stats *p = (*out)->data.native.payload;
    p->d = x->dimensions;
    size_t d = p->d;
    for (size_t g = 0; g < x->groups; g++) {
        if (!x->weights[g] || !x->repeats[g])
            continue;
        if (x->weights[g] > INT64_MAX || x->repeats[g] > INT64_MAX) {
            s = MESH_INVALID;
            goto stats_fail;
        }
        int64_t w;
        if (!mesh_process_times((int64_t)x->weights[g], (int64_t)x->repeats[g], &w) ||
            !mesh_process_plus(p->data[0], w, &p->data[0])) {
            s = MESH_RANGE;
            goto stats_fail;
        }
        for (size_t i = 0; i < d; i++) {
            int64_t wx;
            if (!mesh_process_times(w, x->rows[g * d + i], &wx) ||
                !mesh_process_plus(p->data[1 + i], wx, &p->data[1 + i])) {
                s = MESH_RANGE;
                goto stats_fail;
            }
            for (size_t j = 0; j < d; j++) {
                int64_t v;
                size_t k = 1 + d + i * d + j;
                if (!mesh_process_times(wx, x->rows[g * d + j], &v) ||
                    !mesh_process_plus(p->data[k], v, &p->data[k])) {
                    s = MESH_RANGE;
                    goto stats_fail;
                }
            }
        }
    }
    goto stats_done;
stats_fail:
    mesh_value_release(*out);
    *out = NULL;
stats_done:
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus describe_numeric_stats(MeshValue *value, size_t count)
{
    const NumericStats *summary = value->data.native.payload;
    size_t stored = value->data.native.bytes, bits = 1, retained;
    const MeshApiStatus status = mesh_api_charge(value->context, count);
    if (status != MESH_OK)
        return status;
    for (size_t i = 0; i < count; ++i) {
        const size_t width = mesh_num_bits(summary->domain, &summary->data[i]);
        if (width > bits)
            bits = width;
        if (!mesh_api_add_size(stored, mesh_num_heap_bytes(&summary->data[i]), &stored))
            return MESH_RANGE;
    }
    if (!mesh_api_add_size(sizeof(MeshValue), stored, &retained))
        return MESH_RANGE;
    value->meta.info.coefficient_bits_upper = bits;
    value->meta.info.stored_bytes = stored;
    value->meta.retained_bytes = retained;
    return MESH_OK;
}

MeshApiStatus mesh_process_import_numeric_stats(MeshContext *ctx, const void *input, size_t size,
                                                MeshValue **out)
{
    if (!input || size != sizeof(MeshNumericStatsInput))
        return MESH_INVALID;
    const MeshNumericStatsInput *x = input;
    size_t d = x->dimensions, cells, count, bytes, bits = 1, rows, inputs, work, live, w, scratch, heap, ops;
    if (!d || (x->groups && (!x->rows || !x->weights || !x->repeats)))
        return MESH_INVALID;
    if (x->domain != MESH_DOMAIN_Q && x->domain != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if (!mesh_api_mul_size(d, d, &cells) || !mesh_api_add_size(cells, d, &count) ||
        !mesh_api_add_size(count, 1, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(NumericStats), &bytes) || !mesh_api_mul_size(x->groups, d, &rows) ||
        !mesh_api_add_size(rows, x->groups, &inputs))
        return MESH_RANGE;
    if (count > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    if (x->domain == MESH_DOMAIN_Q)
        for (size_t i = 0; i < inputs; i++) {
            const MeshNumberInput *v = i < rows ? &x->rows[i] : &x->weights[i - rows];
            const MeshIntegerInput *parts[] = {&v->numerator, &v->denominator};
            for (size_t j = 0; j < 2; j++) {
                size_t z = parts[j]->limb_count;
                if (z && !parts[j]->limbs)
                    return MESH_INVALID;
                if (z > SIZE_MAX / 32)
                    return MESH_RANGE;
                if (z) {
                    size_t b = (z - 1) * 32 + mesh_process_uw(parts[j]->limbs[z - 1]);
                    if (b > bits)
                        bits = b;
                }
            }
        }
    if (x->domain == MESH_DOMAIN_INTERVAL)
        bits = 64;
    else if (!mesh_api_mul_size(bits, 3, &bits) || !mesh_api_add_size(bits, 64, &bits) ||
             !mesh_api_mul_size(bits, x->groups + 1, &bits) || !mesh_api_mul_size(bits, 2, &bits))
        return MESH_BUDGET;
    if (!mesh_num_bound(x->domain, bits, &w, &scratch) || !mesh_api_mul_size(x->groups, count, &ops) ||
        !mesh_api_mul_size(ops, 8, &ops) || !mesh_api_add_size(ops, count, &ops) ||
        !mesh_api_mul_size(ops, w, &work) || !mesh_api_add_size(work, bytes, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_num_heap_bound(x->domain, bits, count + 16, &heap) ||
        !mesh_api_add_size(bytes, heap, &live) || !mesh_api_add_size(live, scratch, &live) ||
        !mesh_api_add_size(live, sizeof(MeshValue) + 4096, &live))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_STATS, bytes, 0, count);
    m.layout[MESH_STATS_DIMENSIONS] = d;
    m.layout[MESH_STATS_NUMERIC] = 1;
    m.info.domain = x->domain;
    m.info.guarantee = x->domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    m.info.coefficient_bits_upper = bits;
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s != MESH_OK)
        goto nstats_end;
    NumericStats *p = (*out)->data.native.payload;
    p->d = d;
    p->domain = x->domain;
    for (size_t g = 0; g < x->groups; g++) {
        MeshNum weight = {0}, repeat = {0}, wgt = {0}, next = {0};
        s = mesh_num_import(ctx, x->domain, &x->weights[g], &weight);
        if (s == MESH_OK && ((x->domain == MESH_DOMAIN_Q && weight.numerator.sign < 0) ||
                             (x->domain == MESH_DOMAIN_INTERVAL && weight.interval.lower < 0)))
            s = MESH_INVALID;
        if (s == MESH_OK)
            s = mesh_num_u64(ctx, x->domain, x->repeats[g], &repeat);
        if (s == MESH_OK)
            s = mesh_num_mul(ctx, x->domain, &weight, &repeat, &wgt);
        if (s == MESH_OK)
            s = mesh_num_add(ctx, x->domain, &p->data[0], &wgt, &next);
        if (s == MESH_OK) {
            mesh_num_clear(ctx, &p->data[0]);
            p->data[0] = next;
            memset(&next, 0, sizeof next);
        }
        for (size_t i = 0; s == MESH_OK && i < d; i++) {
            MeshNum xi = {0}, wx = {0};
            s = mesh_num_import(ctx, x->domain, &x->rows[g * d + i], &xi);
            if (s == MESH_OK)
                s = mesh_num_mul(ctx, x->domain, &wgt, &xi, &wx);
            if (s == MESH_OK)
                s = mesh_num_add(ctx, x->domain, &p->data[1 + i], &wx, &next);
            if (s == MESH_OK) {
                mesh_num_clear(ctx, &p->data[1 + i]);
                p->data[1 + i] = next;
                memset(&next, 0, sizeof next);
            }
            for (size_t j = 0; s == MESH_OK && j < d; j++) {
                size_t k = 1 + d + i * d + j;
                MeshNum xj = {0}, term = {0};
                s = mesh_num_import(ctx, x->domain, &x->rows[g * d + j], &xj);
                if (s == MESH_OK)
                    s = mesh_num_mul(ctx, x->domain, &wx, &xj, &term);
                if (s == MESH_OK)
                    s = mesh_num_add(ctx, x->domain, &p->data[k], &term, &next);
                if (s == MESH_OK) {
                    mesh_num_clear(ctx, &p->data[k]);
                    p->data[k] = next;
                    memset(&next, 0, sizeof next);
                }
                mesh_num_clear(ctx, &xj);
                mesh_num_clear(ctx, &term);
            }
            mesh_num_clear(ctx, &xi);
            mesh_num_clear(ctx, &wx);
        }
        mesh_num_clear(ctx, &weight);
        mesh_num_clear(ctx, &repeat);
        mesh_num_clear(ctx, &wgt);
        mesh_num_clear(ctx, &next);
        if (s != MESH_OK)
            break;
    }
    if (s == MESH_OK)
        s = describe_numeric_stats(*out, count);
    if (s != MESH_OK) {
        mesh_value_release(*out);
        *out = NULL;
    }
nstats_end:
    mesh_api_end_kernel(ctx);
    return s;
}

/* Merging adds weighted raw moments. Divide only when extracting the mean and covariance. The total
 * weight must exclude zero before either division. */
MeshApiStatus mesh_process_run_numeric_stats(MeshContext *ctx, const MeshBuiltinRoute *r,
                                             const MeshValue *const *in, const MeshRequest *req,
                                             MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_process_probe_stats(r, im, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    NumericStats *p = in[0]->data.native.payload;
    size_t d = p->d, count = 1 + d + d * d, bytes = sizeof(NumericStats) + count * sizeof(MeshNum);
    MeshDomain domain = p->domain;
    if (!strcmp(r->operation_id, "stats.summarize")) {
        s = mesh_value_retain((MeshValue *)in[0]);
        if (s == MESH_OK)
            *out = (MeshValue *)in[0];
    } else if (!strcmp(r->operation_id, "stats.merge")) {
        NumericStats *q = in[1]->data.native.payload;
        s = mesh_native_new(ctx, &meta, bytes, out);
        if (s == MESH_OK) {
            NumericStats *z = (*out)->data.native.payload;
            z->d = d;
            z->domain = domain;
            for (size_t i = 0; i < count; i++) {
                s = mesh_num_add(ctx, domain, &p->data[i], &q->data[i], &z->data[i]);
                if (s != MESH_OK)
                    break;
            }
            if (s == MESH_OK)
                s = describe_numeric_stats(*out, count);
            if (s != MESH_OK) {
                mesh_value_release(*out);
                *out = NULL;
            }
        }
    } else {
        if ((domain == MESH_DOMAIN_Q && p->data[0].numerator.sign <= 0) ||
            (domain == MESH_DOMAIN_INTERVAL && p->data[0].interval.lower <= 0)) {
            s = MESH_INVALID;
            goto nstats_run_end;
        }
        MeshValue *v[2] = {NULL, NULL};
        MeshMetadata vm;
        uint64_t *ids = NULL;
        MeshNum *mean = NULL, *cov = NULL;
        s = mesh_vector_metadata(
            domain, d, domain == MESH_DOMAIN_INTERVAL ? 64 : in[0]->meta.info.coefficient_bits_upper * 8 + 16,
            &vm);
        if (s == MESH_OK)
            s = mesh_vector_new(ctx, &vm, &v[0], &ids, &mean);
        if (s != MESH_OK)
            goto nstats_moments_end;
        for (size_t i = 0; i < d; i++) {
            ids[i] = i;
            s = mesh_num_div(ctx, domain, &p->data[1 + i], &p->data[0], &mean[i]);
            if (s != MESH_OK)
                goto nstats_moments_end;
        }
        s = mesh_vector_metadata(domain, d * d, vm.info.coefficient_bits_upper, &vm);
        if (s == MESH_OK)
            s = mesh_vector_new(ctx, &vm, &v[1], &ids, &cov);
        if (s != MESH_OK)
            goto nstats_moments_end;
        for (size_t i = 0; i < d; i++)
            for (size_t j = 0; j < d; j++) {
                size_t k = i * d + j;
                MeshNum avg = {0}, prod = {0};
                ids[k] = k;
                s = mesh_num_div(ctx, domain, &p->data[1 + d + k], &p->data[0], &avg);
                if (s == MESH_OK)
                    s = mesh_num_mul(ctx, domain, &mean[i], &mean[j], &prod);
                if (s == MESH_OK)
                    s = mesh_num_sub(ctx, domain, &avg, &prod, &cov[k]);
                mesh_num_clear(ctx, &avg);
                mesh_num_clear(ctx, &prod);
                if (s != MESH_OK)
                    goto nstats_moments_end;
            }
        s = mesh_native_tuple(ctx, v, 2, out);
        if (s == MESH_OK && domain == MESH_DOMAIN_INTERVAL)
            (*out)->meta.info.guarantee = MESH_PRECISION_ENCLOSED;
    nstats_moments_end:
        if (v[0])
            mesh_value_release(v[0]);
        if (v[1])
            mesh_value_release(v[1]);
    }
nstats_run_end:
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_process_run_stats(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                     const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_process_probe_stats(r, im, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    Stats *p = in[0]->data.native.payload;
    size_t d = p->d, count, bytes;
    mesh_process_stats_size(d, &count, &bytes);
    if (!strcmp(r->operation_id, "stats.summarize")) {
        s = mesh_value_retain((MeshValue *)in[0]);
        if (s == MESH_OK)
            *out = (MeshValue *)in[0];
    } else if (!strcmp(r->operation_id, "stats.merge")) {
        Stats *q = in[1]->data.native.payload;
        s = mesh_native_new(ctx, &meta, bytes, out);
        if (s == MESH_OK) {
            Stats *z = (*out)->data.native.payload;
            z->d = d;
            for (size_t i = 0; i < count; i++)
                if (!mesh_process_plus(p->data[i], q->data[i], &z->data[i])) {
                    s = MESH_RANGE;
                    mesh_value_release(*out);
                    *out = NULL;
                    break;
                }
        }
    } else {
        if (p->data[0] <= 0) {
            s = MESH_INVALID;
            goto stats_end;
        }
        MeshValue *v[2] = {NULL, NULL};
        MeshMetadata vm;
        uint64_t *ids = NULL;
        MeshNum *mean = NULL, *cov = NULL;
        MeshNum w = {0};
        s = mesh_num_i64(ctx, MESH_DOMAIN_Q, p->data[0], &w);
        if (s != MESH_OK)
            goto moments_done;
        s = mesh_vector_metadata(MESH_DOMAIN_Q, d, 256, &vm);
        if (s == MESH_OK)
            s = mesh_vector_new(ctx, &vm, &v[0], &ids, &mean);
        if (s != MESH_OK)
            goto moments_done;
        for (size_t i = 0; i < d; i++) {
            MeshNum z = {0};
            ids[i] = i;
            s = mesh_num_i64(ctx, MESH_DOMAIN_Q, p->data[1 + i], &z);
            if (s == MESH_OK)
                s = mesh_num_div(ctx, MESH_DOMAIN_Q, &z, &w, &mean[i]);
            mesh_num_clear(ctx, &z);
            if (s != MESH_OK)
                goto moments_done;
        }
        s = mesh_vector_metadata(MESH_DOMAIN_Q, d * d, 256, &vm);
        if (s == MESH_OK)
            s = mesh_vector_new(ctx, &vm, &v[1], &ids, &cov);
        if (s != MESH_OK)
            goto moments_done;
        for (size_t i = 0; i < d; i++)
            for (size_t j = 0; j < d; j++) {
                size_t k = i * d + j;
                MeshNum z = {0}, avg = {0}, prod = {0};
                ids[k] = k;
                s = mesh_num_i64(ctx, MESH_DOMAIN_Q, p->data[1 + d + k], &z);
                if (s == MESH_OK)
                    s = mesh_num_div(ctx, MESH_DOMAIN_Q, &z, &w, &avg);
                if (s == MESH_OK)
                    s = mesh_num_mul(ctx, MESH_DOMAIN_Q, &mean[i], &mean[j], &prod);
                if (s == MESH_OK)
                    s = mesh_num_sub(ctx, MESH_DOMAIN_Q, &avg, &prod, &cov[k]);
                mesh_num_clear(ctx, &z);
                mesh_num_clear(ctx, &avg);
                mesh_num_clear(ctx, &prod);
                if (s != MESH_OK)
                    goto moments_done;
            }
        s = mesh_native_tuple(ctx, v, 2, out);
    moments_done:
        mesh_num_clear(ctx, &w);
        if (v[0])
            mesh_value_release(v[0]);
        if (v[1])
            mesh_value_release(v[1]);
    }
stats_end:
    mesh_api_end_kernel(ctx);
    return s;
}
