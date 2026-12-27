#ifndef MESH_INTERNAL_REGISTRY_MODULES_H
#define MESH_INTERNAL_REGISTRY_MODULES_H

/* Native callback contract. Inputs, metadata and requests are borrowed for the call. A missing
 * optional hook supplies no capability. Imports return MESH_UNSUPPORTED to continue dispatch.
 * Probes infer metadata and upper bounds without building a result. Successful runs transfer
 * one owned reference. Destroy releases payload-specific resources before the enclosing
 * storage is freed. */

#include "registry/routes.h"
#include "api/context.h"

struct MeshNativeModule {
    const MeshBuiltinRoute *routes;
    size_t route_count;
    MeshApiStatus (*import)(MeshContext *, const char *, const void *, size_t, MeshValue **);
    MeshApiStatus (*probe)(const MeshBuiltinRoute *, const MeshMetadata *const *, const MeshRequest *,
                           MeshMetadata *, MeshApiBound *);
    MeshApiStatus (*run)(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                         const MeshRequest *, MeshValue **);
    MeshApiStatus (*axis)(const MeshValue *, const char *, size_t, MeshAxisGroup *);
    MeshApiStatus (*export_value)(MeshContext *, const MeshValue *, const char *, const MeshAttr *, size_t,
                                  MeshBlob *);
    void (*destroy)(MeshValue *);
};

extern const MeshNativeModule mesh_arithmetic_module;
extern const MeshNativeModule mesh_discrete_module;
extern const MeshNativeModule mesh_separated_module;
extern const MeshNativeModule mesh_symbolic_module;
extern const MeshNativeModule mesh_tensor_module;
extern const MeshNativeModule mesh_matrix_module;
extern const MeshNativeModule mesh_bounds_module;
extern const MeshNativeModule mesh_process_module;
extern const MeshNativeModule mesh_polynomial_module;
extern const MeshNativeModule mesh_simulation_module;
extern const MeshNativeModule mesh_interaction_module;
extern const MeshNativeModule mesh_dag_module;
extern const MeshNativeModule mesh_structured_discrete_module;
extern const MeshNativeModule mesh_bdd_module;
extern const MeshNativeModule mesh_factor_graph_module;
extern const MeshNativeModule mesh_structured_numeric_module;
extern const MeshNativeModule mesh_structured_fields_module;
extern const MeshNativeModule mesh_field_tt_module;
extern const MeshNativeModule mesh_expression_module;
extern const MeshNativeModule mesh_grid_module;

const MeshNativeModule *mesh_native_owner(MeshKind kind);
const MeshBuiltinRoute *mesh_api_route_at(size_t index);
const MeshBuiltinRoute *mesh_api_context_route_at(const MeshContext *ctx, size_t index);
MeshApiStatus mesh_native_import(MeshContext *, const char *, const void *, size_t, MeshValue **);

#endif
