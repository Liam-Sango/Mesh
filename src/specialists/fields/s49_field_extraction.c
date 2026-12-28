/* S49 — structured field extraction. */
/* Extract a labelled CP or tensor-train component, sum selected axes, fix coordinates or emit
 * points or a tile. Components need unique labels and matching format, ordered axes, arities,
 * domain and context. Samples and tiles must fit the output budget. */
/* A wrapper retains its components. Samples and tiles pay for each emitted value. Projection
 * contracts only the specified axes. */

#include "specialists/fields/field_cp.h"
#include "specialists/algebra/separated.h"
#include "specialists/algebra/separated_module.h"
#include <string.h>

static MeshApiStatus visit(MeshContext *c, size_t work)
{
    return mesh_api_v2(c) ? mesh_api_charge(c, work) : MESH_OK;
}

static MeshApiStatus contains(MeshContext *c, const MeshAttr *axes, uint64_t id, bool *found)
{
    *found = false;
    for (size_t i = 0; i < axes->as.u64_list.length; ++i) {
        MeshApiStatus s = visit(c, 2);
        if (s != MESH_OK)
            return s;
        if (axes->as.u64_list.data[i] == id) {
            *found = true;
            break;
        }
    }
    return MESH_OK;
}

static MeshApiStatus validate_axes(MeshContext *c, const MeshAttr *axes, const uint64_t *ids, size_t n)
{
    for (size_t j = 0; j < axes->as.u64_list.length; ++j) {
        MeshApiStatus s = visit(c, 1);
        if (s != MESH_OK)
            return s;
        bool found = false;
        for (size_t i = 0; i < n; ++i) {
            s = visit(c, 2);
            if (s != MESH_OK)
                return s;
            if (ids[i] == axes->as.u64_list.data[j])
                found = true;
        }
        for (size_t t = 0; t < j; ++t) {
            s = visit(c, 2);
            if (s != MESH_OK)
                return s;
            if (axes->as.u64_list.data[t] == axes->as.u64_list.data[j])
                return MESH_INVALID;
        }
        if (!found)
            return MESH_INVALID;
    }
    return MESH_OK;
}

MeshApiStatus mesh_field_cp_probe(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                  const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    const MeshAttr *axes = mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST);
    size_t n = in[0]->layout[MESH_PRODUCT_AXES], rank = in[0]->layout[MESH_PRODUCT_TERMS],
           sum = in[0]->layout[MESH_PRODUCT_STRIDE], bits = 64, bytes, sw, ss, ops, tmp;
    if (req->attr_count != 1 || !axes || axes->as.u64_list.length > n ||
        (axes->as.u64_list.length && !axes->as.u64_list.data))
        return MESH_INVALID;
    MeshDomain d = in[0]->info.domain;
    if (d != MESH_DOMAIN_Z && d != MESH_DOMAIN_Q && d != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if (!axes->as.u64_list.length) {
        *out = *in[0];
        *bound = (MeshApiBound){1, 0};
        return MESH_OK;
    }
    size_t k = axes->as.u64_list.length;
    /* Projection scales each rank term independently, so an output
     * coefficient only needs the common denominator of its source row. */
    if (d == MESH_DOMAIN_Q &&
        (sum < n || !mesh_api_mul_size(in[0]->info.coefficient_bits_upper, sum, &bits) ||
         !mesh_api_add_size(bits, sum - n, &bits)))
        return MESH_RANGE;
    else if (d == MESH_DOMAIN_Z) {
        size_t log = 0, value = sum;
        while (value) {
            ++log;
            value >>= 1;
        }
        const bool finite = mesh_api_add_size(in[0]->info.coefficient_bits_upper, log + 2, &bits) &&
                            mesh_api_mul_size(bits, k + 1, &bits);
        /* Partial projection can have far fewer eliminated axes than
         * the full product. Keep the smaller valid row bound. */
        if (mesh_api_v2(ctx)) {
            MeshMetadata row = *in[0];
            size_t width;
            row.layout[MESH_PRODUCT_TERMS] = 1;
            if (mesh_separated_reduction_width(&row, NULL, false, &width)) {
                if (!finite || width < bits)
                    bits = width;
            } else if (!finite)
                return MESH_RANGE;
        } else if (!finite)
            return MESH_RANGE;
    }
    MeshApiStatus s = mesh_separated_cp_metadata(d, n - k, rank, sum, bits, out, &bytes);
    if (s != MESH_OK)
        return s;
    if (!mesh_num_bound(d, bits, &sw, &ss) || !mesh_api_add_size(n, sum, &ops) ||
        !mesh_api_add_size(ops, k, &ops) || !mesh_api_add_size(ops, 4, &ops) ||
        !mesh_api_add_size(rank, 1, &tmp) || !mesh_api_mul_size(ops, tmp, &ops) ||
        !mesh_api_add_size(k, 1, &tmp) || !mesh_api_mul_size(ops, tmp, &ops) ||
        !mesh_api_mul_size(ops, sw, &bound->work) || !mesh_api_mul_size(bound->work, 8, &bound->work) ||
        !mesh_api_add_size(bound->work, 4096, &bound->work) || !mesh_api_mul_size(bytes, 2, &tmp) ||
        !mesh_api_mul_size(out->retained_bytes, 2, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, tmp, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, ss, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}
static MeshApiStatus accum(MeshContext *c, MeshDomain d, MeshNum *a, const MeshNum *b, bool multiply)
{
    MeshNum result = {0};
    MeshApiStatus s = multiply ? mesh_num_mul(c, d, a, b, &result) : mesh_num_add(c, d, a, b, &result);
    if (s == MESH_OK) {
        mesh_num_clear(c, a);
        *a = result;
    }
    return s;
}
MeshApiStatus mesh_field_cp_run(MeshContext *c, const MeshBuiltinRoute *route, const MeshValue *const *in,
                                const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_field_cp_probe(c, route, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    const MeshAttr *axes = mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST);
    if (!axes->as.u64_list.length) {
        s = mesh_api_charge(c, 1);
        if (s == MESH_OK)
            s = mesh_value_retain((MeshValue *)in[0]);
        if (s == MESH_OK)
            *out = (MeshValue *)in[0];
        return s;
    }
    size_t n, rank, oldsum;
    const uint64_t *ids, *dims;
    const MeshNum *f;
    s = mesh_separated_cp_view(in[0], &n, &rank, &oldsum, &ids, &dims, &f);
    if (s != MESH_OK)
        return s;
    size_t sum = 0, k = axes->as.u64_list.length;
    size_t scans, dim;
    if (!mesh_api_add_size(n, k, &dim) || !mesh_api_add_size(dim, 1, &dim) ||
        !mesh_api_mul_size(dim, k, &scans) || scans > b.work)
        return MESH_RANGE;
    s = mesh_api_admit(c, mesh_api_v2(c) ? 0 : b.work, b.live_bytes);
    if (s == MESH_OK && !mesh_api_v2(c))
        s = mesh_api_charge(c, scans);
    if (s != MESH_OK)
        return s;
    mesh_api_work_stage(c, "CP projection validation");
    s = validate_axes(c, axes, ids, n);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < n; ++i) {
        bool removed;
        s = visit(c, 1);
        if (s == MESH_OK)
            s = contains(c, axes, ids[i], &removed);
        if (s != MESH_OK)
            return s;
        if (!removed) {
            s = visit(c, 1);
            if (s != MESH_OK)
                return s;
            if (!mesh_api_add_size(sum, (size_t)dims[i], &sum))
                return MESH_RANGE;
        }
    }
    if (n == k)
        sum = 1;
    size_t bytes;
    s = mesh_separated_cp_metadata(im[0]->info.domain, n - k, rank, sum, m.info.coefficient_bits_upper, &m,
                                   &bytes);
    if (s != MESH_OK)
        return s;
    /* The initial admission covers validation and execution. The scan
     * allocated nothing and has already charged its share of the work. */
    s = mesh_api_v2(c) ? MESH_OK : mesh_api_begin_kernel(c, b.work - scans);
    if (s != MESH_OK)
        return s;
    mesh_api_work_stage(c, "CP projection contraction");
    size_t axisbytes = 0, factorbytes = 0, count = 0;
    if (!mesh_api_mul_size(n - k, 2 * sizeof(uint64_t), &axisbytes) ||
        !mesh_api_mul_size(rank, sum, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &factorbytes)) {
        s = MESH_RANGE;
        goto done;
    }
    uint64_t *array = NULL;
    MeshNum *factors = NULL;
    MeshValue *v = NULL;
    if (axisbytes)
        s = mesh_api_alloc(c, axisbytes, (void **)&array);
    if (s == MESH_OK && factorbytes) {
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(c))
            mesh_recount_expected(rank * sum);
#endif
        s = visit(c, count);
    }
    if (s == MESH_OK && factorbytes) {
        s = mesh_api_alloc(c, factorbytes, (void **)&factors);
        if (s == MESH_OK) {
#ifdef MESH_BENCH_RECOUNT
            if (mesh_api_v2(c))
                mesh_recount_expected((rank * sum * sizeof(MeshNum) - 1) / 4 + 1);
#endif
            s = visit(c, mesh_api_byte_work(factorbytes));
            if (s != MESH_OK) {
                mesh_api_free(c, factors, factorbytes);
                factors = NULL;
            } else
                memset(factors, 0, factorbytes);
        }
    }
    if (s != MESH_OK)
        goto cleanup;
    size_t j = 0;
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        bool removed;
        s = visit(c, 1);
        if (s == MESH_OK)
            s = contains(c, axes, ids[i], &removed);
        if (s == MESH_OK && !removed) {
            s = visit(c, 2);
            if (s != MESH_OK)
                break;
            array[j] = ids[i];
            array[n - k + j] = dims[i];
            ++j;
        }
    }
    MeshDomain d = im[0]->info.domain;
    for (size_t r = 0; s == MESH_OK && r < rank; ++r) {
        MeshNum scale = {0}, local = {0};
        s = mesh_num_i64(c, d, 1, &scale);
        size_t offset = 0;
        for (size_t i = 0; s == MESH_OK && i < n; ++i) {
            bool removed;
            s = visit(c, 2);
            if (s == MESH_OK)
                s = contains(c, axes, ids[i], &removed);
            if (s == MESH_OK && removed) {
                s = mesh_num_i64(c, d, 0, &local);
                for (size_t q = 0; s == MESH_OK && q < (size_t)dims[i]; ++q) {
                    s = visit(c, 4);
                    if (s == MESH_OK)
                        s = accum(c, d, &local, &f[r * oldsum + offset + q], false);
                }
                if (s == MESH_OK)
                    s = accum(c, d, &scale, &local, true);
                mesh_num_clear(c, &local);
            }
            offset += (size_t)dims[i];
        }
        if (s == MESH_OK && n == k)
            s = mesh_num_copy(c, &scale, &factors[r * sum]);
        if (s == MESH_OK && n != k) {
            offset = 0;
            size_t dest = 0;
            bool first = true;
            for (size_t i = 0; s == MESH_OK && i < n; ++i) {
                bool removed;
                s = visit(c, 2);
                if (s == MESH_OK)
                    s = contains(c, axes, ids[i], &removed);
                if (s == MESH_OK && !removed) {
                    for (size_t q = 0; s == MESH_OK && q < (size_t)dims[i]; ++q) {
                        s = visit(c, 8);
                        if (s != MESH_OK)
                            break;
                        s = first
                                ? mesh_num_mul(c, d, &scale, &f[r * oldsum + offset + q],
                                               &factors[r * sum + dest + q])
                                : mesh_num_copy(c, &f[r * oldsum + offset + q], &factors[r * sum + dest + q]);
                    }
                    dest += (size_t)dims[i];
                    first = false;
                }
                offset += (size_t)dims[i];
            }
        }
        mesh_num_clear(c, &local);
        mesh_num_clear(c, &scale);
    }
    if (s == MESH_OK) {
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(c))
            mesh_recount_expected((n - k) * (2 * sizeof(uint64_t) / 4));
#endif
        s = visit(c, mesh_api_byte_work(axisbytes));
    }
    if (s == MESH_OK) {
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(c))
            mesh_recount_expected(rank * sum);
#endif
        s = visit(c, count);
    }
    if (s == MESH_OK)
        s = mesh_separated_cp_new(c, &m, array, array ? array + n - k : NULL, factors, &v);
    if (s == MESH_OK) {
        *out = v;
        v = NULL;
    }
cleanup:
    if (v)
        mesh_value_release(v);
    if (factors) {
        for (size_t i = 0; i < count; ++i)
            mesh_num_clear(c, &factors[i]);
        mesh_api_free(c, factors, factorbytes);
    }
    if (array)
        mesh_api_free(c, array, axisbytes);
done:
    if (!mesh_api_v2(c))
        mesh_api_end_kernel(c);
    return s;
}
#include "core/vector.h"
static MeshApiStatus tile_attrs(MeshContext *c, const MeshRequest *req, bool project, const MeshAttr **axes,
                                const MeshAttr **starts, const MeshAttr **sizes, size_t *count)
{
    *axes = project ? mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST) : NULL;
    *starts = mesh_native_attr(req, "starts", MESH_ATTR_U64_LIST);
    *sizes = mesh_native_attr(req, "sizes", MESH_ATTR_U64_LIST);
    if (req->attr_count != (project ? 3u : 2u) || !(*starts) || !(*sizes) || (project && !(*axes)) ||
        (*starts)->as.u64_list.length != (*sizes)->as.u64_list.length ||
        ((*sizes)->as.u64_list.length && (!(*starts)->as.u64_list.data || !(*sizes)->as.u64_list.data)) ||
        (project && (*axes)->as.u64_list.length && !(*axes)->as.u64_list.data))
        return MESH_INVALID;
    *count = 1;
    for (size_t i = 0; i < (*sizes)->as.u64_list.length; ++i) {
        MeshApiStatus s = visit(c, 3);
        if (s != MESH_OK)
            return s;
        if ((*sizes)->as.u64_list.data[i] > SIZE_MAX ||
            !mesh_api_mul_size(*count, (size_t)(*sizes)->as.u64_list.data[i], count))
            return MESH_RANGE;
    }
    return MESH_OK;
}
MeshApiStatus mesh_field_tile_probe(MeshContext *c, const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                    const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    bool project = !strcmp(r->operation_id, "field.materialize_projected_tile");
    const MeshAttr *axes, *starts, *sizes;
    size_t count;
    MeshApiStatus s = tile_attrs(c, req, project, &axes, &starts, &sizes, &count);
    if (s != MESH_OK)
        return s;
    size_t n = in[0]->layout[MESH_PRODUCT_AXES], k = project ? axes->as.u64_list.length : 0;
    if (k > n || sizes->as.u64_list.length != n - k)
        return MESH_INVALID;
    MeshDomain d = in[0]->info.domain;
    if (d != MESH_DOMAIN_Z && d != MESH_DOMAIN_Q && d != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    size_t bits = 64, steps, tmp, work, ss, sw;
    if (mesh_api_v2(c) && d != MESH_DOMAIN_INTERVAL) {
        if (!mesh_separated_reduction_width(in[0], NULL, !project, &bits))
            return MESH_RANGE;
    } else if (d == MESH_DOMAIN_Q && !mesh_separated_cp_reduction_bits(in[0], NULL, &bits))
        return MESH_RANGE;
    else if (d == MESH_DOMAIN_Z) {
        size_t log = 0, x = in[0]->layout[MESH_PRODUCT_STRIDE];
        while (x) {
            ++log;
            x >>= 1;
        }
        if (!mesh_api_add_size(in[0]->info.coefficient_bits_upper, log + 2, &bits) ||
            !mesh_api_add_size(n, 2, &tmp) || !mesh_api_mul_size(bits, tmp, &bits) ||
            !mesh_api_add_size(bits, 64, &bits))
            return MESH_RANGE;
    }
    s = mesh_vector_metadata(d, count, bits, out);
    if (s != MESH_OK)
        return s;
    size_t scalar_count;
    if (!mesh_api_add_size(in[0]->layout[MESH_PRODUCT_TERMS], 8, &scalar_count))
        return MESH_RANGE;
    if (!mesh_num_bound(d, bits, &sw, &ss) || !mesh_api_add_size(n, 2, &steps) ||
        !mesh_api_mul_size(steps, count, &steps) ||
        !mesh_api_add_size(steps, in[0]->layout[MESH_PRODUCT_STRIDE], &steps) ||
        !mesh_api_add_size(in[0]->layout[MESH_PRODUCT_TERMS], 1, &tmp) ||
        !mesh_api_mul_size(steps, tmp, &steps) || !mesh_api_add_size(n, 1, &tmp) ||
        !mesh_api_mul_size(steps, tmp, &steps) || !mesh_api_mul_size(steps, sw, &work) ||
        !mesh_api_mul_size(work, 8, &work) || !mesh_api_add_size(work, 4096, &bound->work) ||
        !mesh_num_heap_bound(d, bits, scalar_count, &tmp) ||
        !mesh_api_add_size(out->retained_bytes, tmp, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, ss, &bound->live_bytes) ||
        !mesh_api_mul_size(in[0]->layout[MESH_PRODUCT_TERMS], sizeof(MeshNum), &tmp) ||
        !mesh_api_add_size(bound->live_bytes, tmp, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}
MeshApiStatus mesh_field_tile_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                  const MeshRequest *req, MeshValue **out)
{
    bool project = !strcmp(r->operation_id, "field.materialize_projected_tile");
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_field_tile_probe(c, r, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    const MeshAttr *axes, *starts, *sizes;
    size_t count;
    s = tile_attrs(c, req, project, &axes, &starts, &sizes, &count);
    if (s != MESH_OK)
        return s;
    size_t n, rank, sum;
    const uint64_t *ids, *dims;
    const MeshNum *f;
    s = mesh_separated_cp_view(in[0], &n, &rank, &sum, &ids, &dims, &f);
    if (s != MESH_OK)
        return s;
    size_t scans, factor = project ? axes->as.u64_list.length : 1, t;
    if (!mesh_api_add_size(n, factor, &t) || !mesh_api_add_size(t, 1, &t) ||
        !mesh_api_mul_size(t, factor, &scans) || scans > b.work)
        return MESH_RANGE;
    s = mesh_api_admit(c, mesh_api_v2(c) ? 0 : b.work, b.live_bytes);
    if (s == MESH_OK && !mesh_api_v2(c))
        s = mesh_api_charge(c, scans);
    if (s != MESH_OK)
        return s;
    mesh_api_work_stage(c, "CP tile validation");
    if (project) {
        s = validate_axes(c, axes, ids, n);
        if (s != MESH_OK)
            return s;
    }
    size_t j = 0;
    for (size_t i = 0; i < n; ++i) {
        bool removed = false;
        s = visit(c, 1);
        if (s == MESH_OK && project)
            s = contains(c, axes, ids[i], &removed);
        if (s != MESH_OK)
            return s;
        if (!removed) {
            s = visit(c, 4);
            if (s != MESH_OK)
                return s;
            uint64_t start = starts->as.u64_list.data[j], size = sizes->as.u64_list.data[j++];
            if (start > dims[i] || size > dims[i] - start)
                return MESH_RANGE;
        }
    }
    if (m.retained_bytes > c->config.budget.output_bytes - c->emitted_bytes)
        return MESH_BUDGET;
    s = mesh_api_v2(c) ? MESH_OK : mesh_api_begin_kernel(c, b.work - scans);
    if (s != MESH_OK)
        return s;
    mesh_api_work_stage(c, "CP tile evaluation");
    size_t sb;
    MeshNum *scale = NULL, *entries = NULL;
    uint64_t *labels = NULL;
    MeshValue *v = NULL;
    if (!mesh_api_mul_size(rank, sizeof(MeshNum), &sb)) {
        s = MESH_RANGE;
        goto done;
    }
    if (sb) {
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(c))
            mesh_recount_expected(im[0]->layout[MESH_PRODUCT_TERMS]);
#endif
        s = visit(c, rank);
        if (s == MESH_OK)
            s = mesh_api_alloc(c, sb, (void **)&scale);
        if (s == MESH_OK) {
#ifdef MESH_BENCH_RECOUNT
            if (mesh_api_v2(c))
                mesh_recount_expected((rank * sizeof(MeshNum) - 1) / 4 + 1);
#endif
            s = visit(c, mesh_api_byte_work(sb));
            if (s != MESH_OK) {
                mesh_api_free(c, scale, sb);
                scale = NULL;
            } else
                memset(scale, 0, sb);
        }
    }
    MeshDomain d = im[0]->info.domain;
    for (size_t t = 0; s == MESH_OK && t < rank; ++t) {
        s = mesh_num_i64(c, d, 1, &scale[t]);
        size_t off = 0;
        for (size_t i = 0; s == MESH_OK && i < n; ++i) {
            bool removed = false;
            s = visit(c, 2);
            if (s == MESH_OK && project)
                s = contains(c, axes, ids[i], &removed);
            if (s == MESH_OK && removed) {
                MeshNum local = {0};
                s = mesh_num_i64(c, d, 0, &local);
                for (size_t q = 0; s == MESH_OK && q < (size_t)dims[i]; ++q) {
                    s = visit(c, 4);
                    if (s == MESH_OK)
                        s = accum(c, d, &local, &f[t * sum + off + q], false);
                }
                if (s == MESH_OK)
                    s = accum(c, d, &scale[t], &local, true);
                mesh_num_clear(c, &local);
            }
            off += (size_t)dims[i];
        }
    }
    if (s == MESH_OK)
        s = mesh_vector_new(c, &m, &v, &labels, &entries);
    for (size_t e = 0; s == MESH_OK && e < count; ++e) {
        s = visit(c, 1);
        if (s != MESH_OK)
            break;
        labels[e] = e;
        s = mesh_num_i64(c, d, 0, &entries[e]);
        for (size_t t = 0; s == MESH_OK && t < rank; ++t) {
            MeshNum prod = {0};
            s = mesh_num_copy(c, &scale[t], &prod);
            if (s == MESH_OK && !n)
                s = accum(c, d, &prod, &f[t * sum], true);
            size_t off = 0, remaining = 0;
            for (size_t i = 0; s == MESH_OK && i < n; ++i) {
                bool removed = false;
                s = visit(c, 1);
                if (s == MESH_OK && project)
                    s = contains(c, axes, ids[i], &removed);
                if (s == MESH_OK && !removed) {
                    s = visit(c, 1);
                    if (s == MESH_OK)
                        ++remaining;
                }
            }
            for (size_t i = 0; s == MESH_OK && i < n; ++i) {
                bool removed = false;
                s = visit(c, 2);
                if (s == MESH_OK && project)
                    s = contains(c, axes, ids[i], &removed);
                if (s == MESH_OK && !removed) {
                    s = visit(c, 8);
                    if (s != MESH_OK)
                        break;
                    --remaining;
                    size_t axis_index = sizes->as.u64_list.length - 1 - remaining;
                    size_t divisor = 1;
                    for (size_t h = axis_index + 1; h < sizes->as.u64_list.length; ++h) {
                        s = visit(c, 2);
                        if (s != MESH_OK)
                            break;
                        divisor *= (size_t)sizes->as.u64_list.data[h];
                    }
                    if (s != MESH_OK)
                        break;
                    size_t coordinate = (e / divisor) % (size_t)sizes->as.u64_list.data[axis_index];
                    s = accum(c, d, &prod,
                              &f[t * sum + off + (size_t)starts->as.u64_list.data[axis_index] + coordinate],
                              true);
                }
                off += (size_t)dims[i];
            }
            if (s == MESH_OK)
                s = accum(c, d, &entries[e], &prod, false);
            mesh_num_clear(c, &prod);
        }
    }
    if (s == MESH_OK)
        s = mesh_api_emit(c, m.retained_bytes);
    if (s == MESH_OK) {
        *out = v;
        v = NULL;
    }
done:
    if (v)
        mesh_value_release(v);
    if (scale) {
        for (size_t i = 0; i < rank; ++i)
            mesh_num_clear(c, &scale[i]);
        mesh_api_free(c, scale, sb);
    }
    if (!mesh_api_v2(c))
        mesh_api_end_kernel(c);
    return s;
}
static MeshApiStatus sample_attrs(const MeshRequest *req, size_t n, const MeshAttr **points, size_t *count)
{
    *points = mesh_native_attr(req, "points", MESH_ATTR_U64_LIST);
    const MeshAttr *number = mesh_native_attr(req, "count", MESH_ATTR_U64);
    size_t entries;
    if (req->attr_count != 2 || !(*points) || !number || number->as.u64 > SIZE_MAX ||
        !mesh_api_mul_size((size_t)number->as.u64, n, &entries) || entries != (*points)->as.u64_list.length ||
        (entries && !(*points)->as.u64_list.data))
        return MESH_INVALID;
    *count = (size_t)number->as.u64;
    return MESH_OK;
}
MeshApiStatus mesh_field_sample_probe(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                      const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)r;
    size_t n = in[0]->layout[MESH_PRODUCT_AXES], count, bits = 64, tmp, work, sw, ss;
    const MeshAttr *points;
    MeshApiStatus s = sample_attrs(req, n, &points, &count);
    if (s != MESH_OK)
        return s;
    MeshDomain d = in[0]->info.domain;
    if (d != MESH_DOMAIN_Z && d != MESH_DOMAIN_Q && d != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if (mesh_api_v2(ctx) && d != MESH_DOMAIN_INTERVAL) {
        if (!mesh_separated_reduction_width(in[0], NULL, true, &bits))
            return MESH_RANGE;
    } else if (d == MESH_DOMAIN_Q && !mesh_separated_cp_reduction_bits(in[0], NULL, &bits))
        return MESH_RANGE;
    else if (d == MESH_DOMAIN_Z && (!mesh_api_add_size(in[0]->info.coefficient_bits_upper, 64, &bits) ||
                               !mesh_api_add_size(n, 2, &tmp) || !mesh_api_mul_size(bits, tmp, &bits) ||
                               !mesh_api_add_size(in[0]->layout[MESH_PRODUCT_TERMS], 1, &tmp) ||
                               !mesh_api_mul_size(bits, tmp, &bits)))
        return MESH_RANGE;
    s = mesh_vector_metadata(d, count, bits, out);
    if (s != MESH_OK)
        return s;
    if (!mesh_num_bound(d, bits, &sw, &ss) || !mesh_api_add_size(n, 2, &work) ||
        !mesh_api_mul_size(work, count, &work) ||
        !mesh_api_add_size(in[0]->layout[MESH_PRODUCT_TERMS], 1, &tmp) ||
        !mesh_api_mul_size(work, tmp, &work) || !mesh_api_mul_size(work, sw, &work) ||
        !mesh_api_mul_size(work, 8, &work) || !mesh_api_add_size(work, 4096, &bound->work) ||
        !mesh_num_heap_bound(d, bits, 8, &tmp) ||
        !mesh_api_add_size(out->retained_bytes, tmp, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, ss, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}
MeshApiStatus mesh_field_sample_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                    const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_field_sample_probe(c, r, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    size_t n, rank, sum, count;
    const uint64_t *ids, *dims;
    const MeshNum *f;
    const MeshAttr *points;
    s = mesh_separated_cp_view(in[0], &n, &rank, &sum, &ids, &dims, &f);
    if (s != MESH_OK)
        return s;
    s = sample_attrs(req, n, &points, &count);
    if (s != MESH_OK)
        return s;
    size_t scans;
    if (!mesh_api_mul_size(count, n, &scans) || scans > b.work)
        return MESH_RANGE;
    s = mesh_api_admit(c, mesh_api_v2(c) ? 0 : b.work, b.live_bytes);
    if (s == MESH_OK && !mesh_api_v2(c))
        s = mesh_api_charge(c, scans);
    if (s != MESH_OK)
        return s;
    mesh_api_work_stage(c, "CP sample validation");
    for (size_t p = 0; p < count; ++p) {
        s = visit(c, 1);
        if (s != MESH_OK)
            return s;
        for (size_t i = 0; i < n; ++i) {
            s = visit(c, 4);
            if (s != MESH_OK)
                return s;
            if (points->as.u64_list.data[p * n + i] >= dims[i])
                return MESH_RANGE;
        }
    }
    if (m.retained_bytes > c->config.budget.output_bytes - c->emitted_bytes)
        return MESH_BUDGET;
    s = mesh_api_v2(c) ? MESH_OK : mesh_api_begin_kernel(c, b.work - scans);
    if (s != MESH_OK)
        return s;
    mesh_api_work_stage(c, "CP sample evaluation");
    MeshValue *v = NULL;
    uint64_t *labels = NULL;
    MeshNum *entries = NULL;
    MeshDomain d = im[0]->info.domain;
    s = mesh_vector_new(c, &m, &v, &labels, &entries);
    for (size_t p = 0; s == MESH_OK && p < count; ++p) {
        s = visit(c, 1);
        if (s != MESH_OK)
            break;
        labels[p] = p;
        s = mesh_num_i64(c, d, 0, &entries[p]);
        for (size_t t = 0; s == MESH_OK && t < rank; ++t) {
            MeshNum prod = {0};
            s = mesh_num_i64(c, d, 1, &prod);
            size_t off = 0;
            if (s == MESH_OK && !n)
                s = accum(c, d, &prod, &f[t * sum], true);
            for (size_t i = 0; s == MESH_OK && i < n; ++i) {
                s = visit(c, 8);
                if (s != MESH_OK)
                    break;
                s = accum(c, d, &prod, &f[t * sum + off + (size_t)points->as.u64_list.data[p * n + i]], true);
                off += (size_t)dims[i];
            }
            if (s == MESH_OK)
                s = accum(c, d, &entries[p], &prod, false);
            mesh_num_clear(c, &prod);
        }
    }
    if (s == MESH_OK)
        s = mesh_api_emit(c, m.retained_bytes);
    if (s == MESH_OK)
        *out = v;
    else if (v)
        mesh_value_release(v);
    if (!mesh_api_v2(c))
        mesh_api_end_kernel(c);
    return s;
}
