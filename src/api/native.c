/* Construct payloads and tuples before exposing them. Track initialized children so partial
 * construction can use the ordinary release path. */
#include "api/native.h"

#include <string.h>

MeshApiStatus mesh_native_new(MeshContext *ctx, const MeshMetadata *meta, size_t bytes, MeshValue **out)
{
    MeshValue *value = NULL;
    MeshApiStatus status = mesh_api_new_value(ctx, meta, &value);
    if (status != MESH_OK)
        return status;
    /* A backing allocation or debit can fail before payload ownership transfers. */
    value->data.native.payload = NULL;
    value->data.native.bytes = 0;
    void *payload = NULL;
    /* Empty arrays still have valid aligned backing storage. */
    if (bytes == 0)
        bytes = 1;
    const bool v2 = mesh_api_v2(ctx);
    if (!v2)
        status = mesh_api_charge(ctx, bytes);
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, bytes, &payload);
    if (status == MESH_OK && v2)
        status = mesh_api_charge(ctx, mesh_api_byte_work(bytes));
    if (status == MESH_OK)
        memset(payload, 0, bytes);
    if (status == MESH_OK) {
        value->data.native.payload = payload;
        value->data.native.bytes = bytes;
        *out = value;
    } else {
        if (payload)
            mesh_api_free(ctx, payload, bytes);
        mesh_value_release(value);
    }
    return status;
}

MeshApiStatus mesh_native_u64_vector(MeshContext *ctx, const uint64_t *data, size_t n, MeshValue **out)
{
    size_t bytes;
    if (!mesh_api_mul_size(n, sizeof *data, &bytes))
        return MESH_BUDGET;
    if (n && !data)
        return MESH_INVALID;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_U64_VECTOR, bytes, 0, 0);
    meta.layout[MESH_VECTOR_LENGTH] = n;
    MeshValue *value = NULL;
    const bool v2 = mesh_api_v2(ctx);
    MeshApiStatus status = v2 ? MESH_OK : mesh_api_charge(ctx, bytes);
    if (status == MESH_OK)
        status = mesh_native_new(ctx, &meta, bytes, &value);
    if (status == MESH_OK && v2)
        status = mesh_api_charge(ctx, mesh_api_byte_work(bytes));
    if (status == MESH_OK) {
        if (bytes)
            memcpy(value->data.native.payload, data, bytes);
        *out = value;
    } else {
        mesh_value_release(value);
    }
    return status;
}

bool mesh_native_tolerance_items(const MeshMetadata *meta, size_t *count)
{
    if (meta->kind == MESH_KIND_NUM_VECTOR && meta->info.domain == MESH_DOMAIN_INTERVAL)
        return mesh_api_add_size(meta->layout[MESH_VECTOR_LENGTH], 1, count);
    *count = 1;
    if (meta->kind == MESH_KIND_TUPLE) {
        const size_t visits = meta->layout[MESH_TUPLE_TOLERANCE_ITEMS];
        *count = visits ? visits : 4;
    }
    return true;
}

MeshApiStatus mesh_native_tuple(MeshContext *ctx, MeshValue *const *items, size_t n, MeshValue **out)
{
    if (n > 3 || (n && !items))
        return MESH_INVALID;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_TUPLE, 0, 0, 0);
    MeshValue *tuple = NULL;
    MeshApiStatus status = mesh_api_new_value(ctx, &meta, &tuple);
    size_t visits = 1;
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        size_t child_visits;
        if (mesh_api_v2(ctx)) {
            /* Visit now and prepay the matching release visit on acquisition. */
            status = mesh_api_charge(ctx, 2);
            if (status != MESH_OK)
                break;
        }
        if (!items[i] || items[i]->context != ctx)
            status = MESH_INVALID;
        else if (!mesh_native_tolerance_items(&items[i]->meta, &child_visits) ||
                 !mesh_api_add_size(visits, child_visits, &visits))
            status = MESH_RANGE;
        else
            status = mesh_value_retain(items[i]);
        if (status == MESH_OK)
            tuple->data.tuple.items[tuple->data.tuple.count++] = items[i];
    }
    if (status == MESH_OK) {
        if (visits > 4) tuple->meta.layout[MESH_TUPLE_TOLERANCE_ITEMS] = visits;
        *out = tuple;
    } else
        mesh_value_release(tuple);
    return status;
}

const MeshAttr *mesh_native_attr(const MeshRequest *request, const char *name, MeshAttrKind kind)
{
    for (size_t i = 0; i < request->attr_count; ++i) {
        const MeshAttr *attr = &request->attrs[i];
        if (attr->kind == kind && attr->key && strcmp(attr->key, name) == 0)
            return attr;
    }
    return NULL;
}

bool mesh_native_nearest_even(const MeshRequest *request)
{
    const MeshAttr *rounding = mesh_native_attr(request, "rounding", MESH_ATTR_STRING);
    return rounding && rounding->as.string && strcmp(rounding->as.string, "nearest-even") == 0;
}
