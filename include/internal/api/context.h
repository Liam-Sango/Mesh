#ifndef MESH_INTERNAL_API_CONTEXT_H
#define MESH_INTERNAL_API_CONTEXT_H

/* Context-local handles, diagnostics and cumulative accounting. Admission checks available
 * capacity without spending it. A successful kernel reservation must be paired with end_kernel
 * even on failure. */

#include <mesh/mesh.h>
#include <mesh/core/core.h>

typedef struct MeshExtensionRegistry MeshExtensionRegistry;

struct MeshContext {
    MeshExecution *execution;
    MeshConfig config;
    size_t emitted_bytes;
    size_t handles;
    uint64_t generation;
    MeshExtensionRegistry *extensions;
    MeshDiagnostic diagnostic;
    char diagnostic_operation[128];
    char diagnostic_implementation[128];
    char diagnostic_message[192];
};

typedef struct {
    size_t work;
    /* Peak extra storage includes the retained result and temporary buffers. */
    size_t live_bytes;
} MeshApiBound;

bool mesh_api_add_size(size_t a, size_t b, size_t *out);
bool mesh_api_mul_size(size_t a, size_t b, size_t *out);
static inline size_t mesh_api_ceil_log2(size_t count)
{
    size_t bits = 0;
    for (size_t n = count ? count - 1 : 0; n; n >>= 1)
        ++bits;
    return bits;
}
MeshApiStatus mesh_api_from_core(MeshStatus status);
MeshApiStatus mesh_api_alloc(MeshContext *ctx, size_t size, void **out);
void mesh_api_free(MeshContext *ctx, void *data, size_t bytes);
MeshApiStatus mesh_api_charge(MeshContext *ctx, size_t work);
MeshApiStatus mesh_api_begin_kernel(MeshContext *ctx, size_t work);
void mesh_api_end_kernel(MeshContext *ctx);
MeshApiStatus mesh_api_admit(const MeshContext *ctx, size_t work, size_t extra_bytes);
MeshApiStatus mesh_api_emit(MeshContext *ctx, size_t bytes);
MeshApiStatus mesh_api_fail(MeshContext *ctx, MeshApiStatus status, MeshNodeId node,
                            const char *operation, const char *implementation, const char *message);
void mesh_api_clear_diagnostic(MeshContext *ctx);

#endif
