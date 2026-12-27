#ifndef MESH_INTERNAL_REGISTRY_ROUTES_H
#define MESH_INTERNAL_REGISTRY_ROUTES_H

/* Ordered kinds describe candidate operands. The declared output and guarantee guide routing.
 * Probe again for the concrete result and cost. A null module on a legacy route selects
 * encoded dispatch. */

#include "api/metadata.h"

typedef struct MeshNativeModule MeshNativeModule;

#define MESH_API_INPUTS 3u

typedef struct {
    const char *specialist_id;
    const char *implementation_id;
    const char *operation_id;
    size_t input_count;
    MeshKind inputs[MESH_API_INPUTS];
    MeshKind output;
    MeshPrecision guarantee;
    const MeshNativeModule *module;
    bool dense;
} MeshBuiltinRoute;

#endif
