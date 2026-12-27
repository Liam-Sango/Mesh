#ifndef MESH_API_EXTENSION_H
#define MESH_API_EXTENSION_H

/* Extension routes and metadata belong to the registering context. A probe establishes the
 * envelope. Execution and payload validation must fit that shared reservation before
 * publishing a result. */

#include "api/value.h"
#include "registry/routes.h"

static inline bool mesh_extension_kind(MeshKind kind)
{
    return kind >= MESH_KIND_LIMIT;
}

const MeshBuiltinRoute *mesh_extension_route_at(const MeshContext *ctx, size_t index);
bool mesh_extension_is_conversion(const MeshBuiltinRoute *route);
void mesh_extension_describe_route(const MeshBuiltinRoute *route, const char **signature,
                                   const char **documentation);
const char *mesh_extension_format_id(const MeshContext *ctx, MeshKind kind);
size_t mesh_extension_specialist_count(const MeshContext *ctx);
const char *mesh_extension_specialist_id(const MeshContext *ctx, size_t index);
void mesh_extension_clear(MeshContext *ctx);
MeshApiStatus mesh_extension_import(MeshContext *ctx, const char *id, const void *input, size_t size,
                                    MeshValue **out);
MeshApiStatus mesh_extension_probe(MeshContext *ctx, const MeshBuiltinRoute *route,
                                   const MeshMetadata *const *inputs, const MeshRequest *request,
                                   const MeshPolicy *policy, MeshMetadata *output, MeshApiBound *bound);
MeshApiStatus mesh_extension_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                 const MeshValue *const *inputs, const MeshRequest *request,
                                 const MeshMetadata *output, const MeshApiBound *bound, MeshValue **out);

#endif
