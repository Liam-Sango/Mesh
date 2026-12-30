/* Keep allocation size separate from exported size. Text needs a trailing zero beyond the bytes
 * charged to the emission budget. */
#include "api/blob.h"
#include "api/context.h"

#include <assert.h>
#include <string.h>

/* Keep the existing header extent and align its tail for the native array exporters. */
_Static_assert(sizeof(OwnedBlob) % _Alignof(int64_t) == 0, "unaligned int64_t blob data");
_Static_assert(sizeof(OwnedBlob) % _Alignof(uint64_t) == 0, "unaligned uint64_t blob data");
_Static_assert(sizeof(OwnedBlob) % _Alignof(uint32_t) == 0, "unaligned uint32_t blob data");
_Static_assert(sizeof(OwnedBlob) % _Alignof(double) == 0, "unaligned double blob data");

MeshApiStatus mesh_api_make_blob(MeshContext *ctx, const void *data, size_t bytes,
                                 bool text, MeshBlob *out)
{
    if (out == NULL || (bytes != 0 && data == NULL)) {
        return MESH_INVALID;
    }
    const size_t remaining = ctx->config.budget.output_bytes - ctx->emitted_bytes;
    if (bytes > remaining) {
        mesh_api_resource_failure(ctx, MESH_RESOURCE_OUTPUT, bytes, remaining);
        return MESH_BUDGET;
    }
    if (ctx->handles == SIZE_MAX)
        return MESH_BUDGET;
    size_t capacity;
    size_t allocation_bytes;
    if (!mesh_api_add_size(bytes, text, &capacity) ||
        !mesh_api_add_size(sizeof(OwnedBlob), capacity, &allocation_bytes)) {
        return MESH_BUDGET;
    }
    const bool v2 = mesh_api_v2(ctx);
    MeshApiStatus status = v2 ? MESH_OK : mesh_api_charge(ctx, capacity);
    void *storage = NULL;
    if (status == MESH_OK) {
        status = mesh_api_alloc(ctx, allocation_bytes, &storage);
    }
    if (status != MESH_OK) {
        return status;
    }

    if (v2) {
        status = mesh_api_charge(ctx, mesh_api_byte_work(capacity));
        if (status != MESH_OK) {
            mesh_api_free(ctx, storage, allocation_bytes);
            return status;
        }
    }
    OwnedBlob *blob = storage;
    blob->context = ctx;
    blob->allocation_bytes = allocation_bytes;
    /* Copy into the allocation's tail so numeric data has no declared character type. */
    unsigned char *payload = (unsigned char *)storage + sizeof *blob;
    if (bytes != 0) {
        memcpy(payload, data, bytes);
    }
    if (text) {
        payload[bytes] = '\0';
    }
    if (v2) {
        status = mesh_api_charge(ctx, mesh_api_byte_work(sizeof *out));
        if (status != MESH_OK) {
            mesh_api_free(ctx, storage, allocation_bytes);
            return status;
        }
    }
    ctx->emitted_bytes += bytes;
    ++ctx->handles;
    *out = (MeshBlob){ .data = payload, .size = bytes, ._owned = blob };
    return MESH_OK;
}

MeshApiStatus mesh_api_blob(MeshContext *ctx, const char *text, size_t bytes, MeshBlob *out)
{
    return mesh_api_make_blob(ctx, text, bytes, true, out);
}

void mesh_blob_release(MeshContext *ctx, MeshBlob *blob)
{
    if (ctx == NULL || blob == NULL || blob->_owned == NULL) {
        return;
    }
    OwnedBlob *storage = blob->_owned;
    if (storage->context == ctx) {
        mesh_api_free(ctx, storage, storage->allocation_bytes);
        assert(ctx->handles != 0);
        --ctx->handles;
        *blob = (MeshBlob){0};
    }
}
