#ifndef MESH_INTERNAL_BLOB_H
#define MESH_INTERNAL_BLOB_H

/* The owned header precedes the returned bytes. Creation copies the data and charges output bytes
 * once. Only the originating context may free the allocation. */

#include <mesh/mesh.h>

/* The registry must reserve the same header size as the blob allocator. */
typedef struct {
    MeshContext *context;
    size_t allocation_bytes;
    unsigned char data[];
} OwnedBlob;

MeshApiStatus mesh_api_blob(MeshContext *ctx, const char *text, size_t bytes, MeshBlob *out);
MeshApiStatus mesh_api_make_blob(MeshContext *ctx, const void *data, size_t bytes, bool text, MeshBlob *out);

#endif
