/* Store explicit coordinate IDs with scalar cells. The count governs both payload extents and the
 * number of cells that must be cleared. */
#include "api/blob.h"
#include "api/native.h"
#include <mesh/formats/vector.h>
#include "core/vector.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

/* The coefficient array follows any number of uint64_t IDs, including
 * odd counts. Its first entry must be aligned without hidden padding. */
_Static_assert(sizeof(uint64_t) % _Alignof(MeshNum) == 0, "packed vector alignment");

static bool vector_size(size_t length, size_t *bytes)
{
    return mesh_api_mul_size(length, sizeof(uint64_t) + sizeof(MeshNum), bytes);
}

static bool allowed(MeshDomain domain)
{
    return mesh_num_kind(domain) != MESH_KIND_I64;
}

MeshApiStatus mesh_vector_metadata(MeshDomain domain, size_t length, size_t bits, MeshMetadata *out)
{
    size_t bytes, heap;
    if (!allowed(domain))
        return MESH_UNSUPPORTED;
    if (!vector_size(length, &bytes) || !mesh_num_heap_bound(domain, bits, length, &heap))
        return MESH_BUDGET;
    *out = mesh_api_metadata(MESH_KIND_NUM_VECTOR, bytes, length, length);
    out->layout[MESH_VECTOR_LENGTH] = length;
    out->info.domain = domain;
    out->info.guarantee = domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    out->info.coefficient_bits_upper = bits;
    return mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ? MESH_OK : MESH_BUDGET;
}

MeshApiStatus mesh_vector_new(MeshContext *ctx, const MeshMetadata *meta, MeshValue **out,
                              uint64_t **axis_ids, MeshNum **entries)
{
    size_t bytes;
    if (meta->kind != MESH_KIND_NUM_VECTOR || !vector_size(meta->layout[MESH_VECTOR_LENGTH], &bytes))
        return MESH_INVALID;
    /* The payload is cleared on acquisition. Release visits every cell even
     * if its arithmetic never starts. */
    MeshApiStatus status = mesh_api_v2(ctx)
        ? mesh_api_charge(ctx, meta->layout[MESH_VECTOR_LENGTH]) : MESH_OK;
    if (status == MESH_OK)
        status = mesh_native_new(ctx, meta, bytes, out);
    if (status == MESH_OK) {
        *axis_ids = (*out)->data.native.payload;
        *entries = meta->layout[MESH_VECTOR_LENGTH]
                       ? (MeshNum *)(void *)(*axis_ids + meta->layout[MESH_VECTOR_LENGTH])
                       : NULL;
    }
    return status;
}

MeshApiStatus mesh_vector_view(const MeshValue *value, size_t *length, const uint64_t **axis_ids,
                               const MeshNum **entries)
{
    if (value->meta.kind != MESH_KIND_NUM_VECTOR)
        return MESH_INVALID;
    *length = value->meta.layout[MESH_VECTOR_LENGTH];
    *axis_ids = value->data.native.payload;
    *entries = *length ? (const MeshNum *)(const void *)(*axis_ids + *length) : NULL;
    return MESH_OK;
}

static MeshApiStatus import_vector(MeshContext *ctx, const char *format_id, const void *data, size_t size,
                                   MeshValue **out)
{
    if (strcmp(format_id, "vector.number@1"))
        return MESH_UNSUPPORTED;
    if (size != sizeof(MeshNumericVectorInput))
        return MESH_INVALID;
    const MeshNumericVectorInput *spec = data;
    if (spec->length && !spec->entries)
        return MESH_INVALID;
    MeshMetadata meta;
    MeshApiStatus status = mesh_vector_metadata(spec->domain, spec->length, 0, &meta);
    if (status != MESH_OK)
        return status;
    size_t work = spec->length;
    if (spec->axis_ids && !mesh_api_mul_size(work, work, &work))
        return MESH_BUDGET;
    status = mesh_api_charge(ctx, work);
    if (status != MESH_OK)
        return status;
    MeshValue *value = NULL;
    uint64_t *ids;
    MeshNum *entries;
    status = mesh_vector_new(ctx, &meta, &value, &ids, &entries);
    if (status != MESH_OK)
        return status;
    /* A canonical Q denominator of one is stored as an absent denominator.
     * Record the proof during import so planning never scans operand data. */
    value->meta.integer_entries = spec->domain == MESH_DOMAIN_Q;
    size_t bits = 0, heap = 0;
    for (size_t i = 0; status == MESH_OK && i < spec->length; ++i) {
        ids[i] = spec->axis_ids ? spec->axis_ids[i] : i;
        if (spec->axis_ids) {
            for (size_t j = 0; j < i; ++j)
                if (ids[i] == ids[j])
                    status = MESH_INVALID;
        }
        if (status == MESH_OK)
            status = mesh_num_import(ctx, spec->domain, &spec->entries[i], &entries[i]);
        if (status == MESH_OK) {
            if (entries[i].denominator.sign)
                value->meta.integer_entries = false;
            const size_t width = mesh_num_bits(spec->domain, &entries[i]);
            if (width > bits)
                bits = width;
            if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&entries[i]), &heap))
                status = MESH_BUDGET;
        }
    }
    value->meta.info.coefficient_bits_upper = bits;
    if (status == MESH_OK &&
        !mesh_api_add_size(value->meta.retained_bytes, heap, &value->meta.retained_bytes))
        status = MESH_BUDGET;
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

static void destroy_vector(MeshValue *value)
{
    const size_t length = value->meta.layout[MESH_VECTOR_LENGTH];
    if (!length)
        return;
    const uint64_t *ids = value->data.native.payload;
    MeshNum *entries = (MeshNum *)(void *)(ids + length);
    for (size_t i = 0; i < length; ++i)
        mesh_num_clear(value->context, &entries[i]);
}

static MeshApiStatus axis_vector(const MeshValue *value, const char *space, size_t index,
                                 MeshAxisGroup *out)
{
    if (strcmp(space, "domain"))
        return MESH_INVALID;
    if (index >= value->meta.layout[MESH_VECTOR_LENGTH])
        return MESH_RANGE;
    const uint64_t *ids = value->data.native.payload;
    *out = (MeshAxisGroup){ids[index], 1, 1};
    return MESH_OK;
}

static const MeshBuiltinRoute vector_routes[] = {
    {"core",
     "mesh.vector.entry.v1",
     "vector.entry",
     1,
     {MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_Z,
     MESH_PRECISION_EXACT,
     &mesh_vector_module,
     false},
    {"core", "mesh.vector.sum.v1", "function.sum", 1, {MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_Z,
     MESH_PRECISION_EXACT, &mesh_vector_module, true},
    {"core", "mesh.vector.contract.v1", "function.contract", 2, {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_Z, MESH_PRECISION_EXACT, &mesh_vector_module, true},
};

static MeshApiStatus probe_reduction(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                     const MeshRequest *request, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshDomain domain = in[0]->info.domain;
    const size_t length = in[0]->layout[MESH_VECTOR_LENGTH];
    const bool dot = route->input_count == 2;
    if (request->attr_count ||
        (dot && (in[1]->layout[MESH_VECTOR_LENGTH] != length || in[1]->info.domain != domain)))
        return MESH_INVALID;
    if (domain != MESH_DOMAIN_Z && domain != MESH_DOMAIN_NAT && domain != MESH_DOMAIN_Q &&
        domain != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;

    size_t bits = 64;
    if (domain != MESH_DOMAIN_INTERVAL) {
        /* Lift a rational sum over all stored denominators. Each summand
         * replaces one numerator per operand. Integer sums need just the
         * largest term width and a carry bound for the vector length. */
        bits = in[0]->info.coefficient_bits_upper;
        if ((dot && !mesh_api_add_size(bits, in[1]->info.coefficient_bits_upper, &bits)) ||
            (domain == MESH_DOMAIN_Q && !mesh_api_mul_size(bits, length, &bits)) ||
            !mesh_api_add_size(bits, mesh_api_ceil_log2(length), &bits))
            return MESH_BUDGET;
        if (!bits) bits = 1;
    }
    *out = mesh_native_scalar_metadata(domain, bits);
    size_t work, ops, scratch, heap;
    if (!out->info.bounds_known || !mesh_num_bound(domain, bits, &work, &scratch) ||
        !mesh_num_heap_bound(domain, bits, 3, &heap) ||
        !mesh_api_mul_size(length, dot ? 2 : 1, &ops) || !mesh_api_add_size(ops, 2, &ops) ||
        !mesh_api_mul_size(work, ops, &work) || !mesh_api_add_size(work, length, &work) ||
        !mesh_api_add_size(work, out->retained_bytes, &bound->work) ||
        !mesh_api_add_size(out->retained_bytes, scratch, &scratch) ||
        !mesh_api_add_size(scratch, heap, &bound->live_bytes))
        return MESH_BUDGET;
    return MESH_OK;
}

static MeshApiStatus probe_vector(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                                  const MeshRequest *request, MeshMetadata *out, MeshApiBound *bound)
{
    if (route->dense)
        return probe_reduction(route, inputs, request, out, bound);
    const MeshAttr *index = mesh_native_attr(request, "index", MESH_ATTR_U64);
    if (request->attr_count != 1 || !index || index->as.u64 >= inputs[0]->layout[MESH_VECTOR_LENGTH])
        return MESH_INVALID;
    *out = mesh_native_scalar_metadata(inputs[0]->info.domain, inputs[0]->info.coefficient_bits_upper);
    size_t work;
    if (!mesh_api_add_size(out->retained_bytes, 256, &work))
        return MESH_BUDGET;
    *bound = (MeshApiBound){work, out->retained_bytes};
    return MESH_OK;
}

static MeshApiStatus run_reduction(MeshContext *ctx, const MeshBuiltinRoute *route,
                                   const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const bool dot = route->input_count == 2;
    const MeshMetadata *inputs[] = {&in[0]->meta, dot ? &in[1]->meta : NULL};
    MeshMetadata result;
    MeshApiBound bound;
    MeshApiStatus status = probe_reduction(route, inputs, req, &result, &bound);
    if (status == MESH_OK)
        status = mesh_api_check_metadata(ctx, &result);
    if (status == MESH_OK)
        status = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (status == MESH_OK)
        status = mesh_api_begin_kernel(ctx, bound.work);
    if (status != MESH_OK)
        return status;

    size_t length, right_length;
    const uint64_t *labels, *right_labels = NULL;
    const MeshNum *left, *right = NULL;
    status = mesh_vector_view(in[0], &length, &labels, &left);
    if (status == MESH_OK && dot)
        status = mesh_vector_view(in[1], &right_length, &right_labels, &right);
    const MeshDomain domain = inputs[0]->info.domain;
    MeshNum sum = {0};
    for (size_t i = 0; status == MESH_OK && i < length; ++i) {
        MeshNum product = {0}, next = {0};
        if (dot) {
            if (labels[i] != right_labels[i]) {
                status = MESH_INVALID;
                break;
            }
            status = mesh_num_mul(ctx, domain, &left[i], &right[i], &product);
        }
        if (status == MESH_OK)
            status = mesh_num_add(ctx, domain, &sum, dot ? &product : &left[i], &next);
        mesh_num_clear(ctx, &product);
        mesh_num_clear(ctx, &sum);
        sum = next;
    }
    if (status == MESH_OK)
        status = mesh_native_number(ctx, domain, &sum, out);
    mesh_num_clear(ctx, &sum);
    mesh_api_end_kernel(ctx);
    return status;
}

static MeshApiStatus run_vector(MeshContext *ctx, const MeshBuiltinRoute *route,
                                const MeshValue *const *inputs, const MeshRequest *request, MeshValue **out)
{
    if (route->dense)
        return run_reduction(ctx, route, inputs, request, out);
    const MeshAttr *index = mesh_native_attr(request, "index", MESH_ATTR_U64);
    size_t length;
    const uint64_t *ids;
    const MeshNum *entries;
    MeshApiStatus status = mesh_vector_view(inputs[0], &length, &ids, &entries);
    if (status != MESH_OK)
        return status;
    if (!index || index->as.u64 >= length)
        return MESH_INVALID;
    return mesh_native_number(ctx, inputs[0]->meta.info.domain, &entries[index->as.u64], out);
}

static MeshApiStatus export_vector(MeshContext *ctx, const MeshValue *value, const char *target,
                                   const MeshAttr *attrs, size_t count, MeshBlob *out)
{
    const bool floating = strcmp(target, "array/row-major-f64") == 0;
    if (!floating && (count || strcmp(target, "array/row-major-i64")))
        return MESH_UNSUPPORTED;
    const MeshRequest request = {"export", attrs, count};
    if (floating && (count != 1 || !mesh_native_nearest_even(&request)))
        return MESH_INVALID;
    size_t length;
    const uint64_t *ids;
    const MeshNum *entries;
    MeshApiStatus status = mesh_vector_view(value, &length, &ids, &entries);
    if (status != MESH_OK)
        return status;
    size_t bytes;
    if (!mesh_api_mul_size(length, floating ? sizeof(double) : sizeof(int64_t), &bytes) ||
        bytes > ctx->config.budget.output_bytes - ctx->emitted_bytes)
        return MESH_BUDGET;
    status = mesh_api_charge(ctx, length);
    void *storage = NULL;
    if (status == MESH_OK && bytes)
        status = mesh_api_alloc(ctx, bytes, &storage);
    if (status != MESH_OK)
        return status;
    for (size_t i = 0; status == MESH_OK && i < length; ++i) {
        if (floating)
            status = mesh_num_to_f64(ctx, value->meta.info.domain, &entries[i], &((double *)storage)[i]);
        else
            status = mesh_num_get_i64(value->meta.info.domain, &entries[i], &((int64_t *)storage)[i]);
    }
    if (status == MESH_OK)
        status = mesh_api_make_blob(ctx, storage, bytes, false, out);
    mesh_api_free(ctx, storage, bytes);
    return status;
}

const MeshNativeModule mesh_vector_module = {
    .routes = vector_routes,
    .route_count = sizeof vector_routes / sizeof vector_routes[0],
    .import = import_vector,
    .probe = probe_vector,
    .run = run_vector,
    .axis = axis_vector,
    .export_value = export_vector,
    .destroy = destroy_vector,
};
