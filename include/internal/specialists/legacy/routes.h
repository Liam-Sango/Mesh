#ifndef MESH_INTERNAL_SPECIALISTS_LEGACY_ROUTES_H
#define MESH_INTERNAL_SPECIALISTS_LEGACY_ROUTES_H

/* Legacy routes bridge facade requests to the encoded execution API. The facade owns the
 * resulting codes and releases them through the originating execution. */

#include "registry/routes.h"
#include "api/value.h"

extern const MeshBuiltinRoute mesh_api_routes[];
extern const size_t mesh_api_route_count;
MeshApiStatus mesh_api_import_builtin(MeshContext *ctx, const char *format_id,
                                      const void *input, size_t size, MeshValue **out);
MeshApiStatus mesh_api_probe_builtin(const MeshBuiltinRoute *route,
                                     const MeshMetadata *const *inputs, const MeshRequest *request,
                                     MeshMetadata *output, MeshApiBound *bound);
MeshApiStatus mesh_api_probe_builtin_for(MeshContext *ctx, const MeshBuiltinRoute *route,
                                        const MeshMetadata *const *inputs, const MeshRequest *request,
                                        MeshMetadata *output, MeshApiBound *bound);
MeshApiStatus mesh_api_run_builtin(MeshContext *ctx, const MeshBuiltinRoute *route,
                                   const MeshValue *const *inputs, const MeshRequest *request,
                                   const MeshMetadata *metadata, const MeshApiBound *bound,
                                   MeshValue **out);

#endif
