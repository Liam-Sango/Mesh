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
    /* V2 probes with input-dependent work charge through the current context.
     * Planning and execution must use the same metadata and bound rules. */
    MeshApiStatus (*probe_metered)(MeshContext *, const MeshBuiltinRoute *,
                                   const MeshMetadata *const *, const MeshRequest *,
                                   MeshMetadata *, MeshApiBound *);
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
extern const MeshNativeModule mesh_inference_module;
extern const MeshNativeModule mesh_circuit_module;
extern const MeshNativeModule mesh_frontier_module;
extern const MeshNativeModule mesh_zdd_module;
extern const MeshNativeModule mesh_sampler_module;
extern const MeshNativeModule mesh_add_module;
extern const MeshNativeModule mesh_histogram_module;
extern const MeshNativeModule mesh_lumping_module;
extern const MeshNativeModule mesh_orbits_module;
extern const MeshNativeModule mesh_population_module;
extern const MeshNativeModule mesh_moments_module;
extern const MeshNativeModule mesh_blocks_module;
extern const MeshNativeModule mesh_pattern_module;
extern const MeshNativeModule mesh_ldlt_module;
extern const MeshNativeModule mesh_bareiss_module;
extern const MeshNativeModule mesh_schur_module;
extern const MeshNativeModule mesh_qr_module;
extern const MeshNativeModule mesh_cg_module;
extern const MeshNativeModule mesh_gmres_module;
extern const MeshNativeModule mesh_inverse_module;
extern const MeshNativeModule mesh_laplacian_module;
extern const MeshNativeModule mesh_multipoint_module;
extern const MeshNativeModule mesh_series_module;
extern const MeshNativeModule mesh_reconstruction_module;
extern const MeshNativeModule mesh_jet_module;
extern const MeshNativeModule mesh_haar_module;
extern const MeshNativeModule mesh_sylvester_module;
extern const MeshNativeModule mesh_rounding_module;
extern const MeshNativeModule mesh_hmatrix_module;
extern const MeshNativeModule mesh_projection_module;
extern const MeshNativeModule mesh_reduced_module;
extern const MeshNativeModule mesh_hvp_module;
extern const MeshNativeModule mesh_quadratic_module;
extern const MeshNativeModule mesh_lp_module;
extern const MeshNativeModule mesh_proximal_module;
extern const MeshNativeModule mesh_support_module;
extern const MeshNativeModule mesh_parse_module;
extern const MeshNativeModule mesh_tree_module;
extern const MeshNativeModule mesh_subset_module;
extern const MeshNativeModule mesh_matroid_module;
extern const MeshNativeModule mesh_monte_module;
extern const MeshNativeModule mesh_chebyshev_module;
extern const MeshNativeModule mesh_implicit_module;
extern const MeshNativeModule mesh_quadrature_module;
extern const MeshNativeModule mesh_contraction_module;
extern const MeshNativeModule mesh_taylor_module;

/* Each immutable range refers to built-ins only. Context extensions follow
 * those candidates in registration order and never enter static storage. */
typedef struct {
    const size_t *slots;
    size_t count;
} MeshRouteRange;

MeshApiStatus mesh_work_registered(MeshContext *, const char *implementation_id, bool *registered);
MeshApiStatus mesh_registry_lookup(MeshContext *, const char *key, bool by_pin, MeshRouteRange *);
MeshRouteRange mesh_registry_conversions(void);
bool mesh_registry_conversion_possible(MeshKind, MeshKind);
const MeshBuiltinRoute *mesh_registry_candidate(const MeshContext *, MeshRouteRange, size_t);
const MeshNativeModule *mesh_registry_module_at(size_t);

const MeshNativeModule *mesh_native_owner(MeshKind kind);
const MeshBuiltinRoute *mesh_api_route_at(size_t index);
const MeshBuiltinRoute *mesh_api_context_route_at(const MeshContext *ctx, size_t index);
MeshApiStatus mesh_native_import(MeshContext *, const char *, const void *, size_t, MeshValue **);

#endif
