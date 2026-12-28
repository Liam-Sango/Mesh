/* Built-in tables are immutable. A context contributes only its own extensions. */
#include "specialists/legacy/routes.h"
#include "api/native.h"
#include "registry/extension.h"
#include "core/vector.h"

#include <string.h>

/* Registration order determines the route indices exposed by the registry.
 * Grouping the source files by domain must not change that order. */
static const MeshNativeModule *const modules[] = {
    &mesh_arithmetic_module,
    &mesh_discrete_module,
    &mesh_separated_module,
    &mesh_symbolic_module,
    &mesh_vector_module,
    &mesh_tensor_module,
    &mesh_matrix_module,
    &mesh_bounds_module,
    &mesh_process_module,
    &mesh_polynomial_module,
    &mesh_simulation_module,
    &mesh_interaction_module,
    &mesh_dag_module,
    &mesh_structured_discrete_module,
    &mesh_bdd_module,
    &mesh_factor_graph_module,
    &mesh_structured_numeric_module,
    &mesh_structured_fields_module,
    &mesh_field_tt_module,
    &mesh_expression_module,
    &mesh_grid_module,
    &mesh_inference_module,
    &mesh_circuit_module,
    &mesh_frontier_module,
    &mesh_zdd_module,
    &mesh_sampler_module,
    &mesh_add_module,
    &mesh_histogram_module,
    &mesh_lumping_module,
    &mesh_orbits_module,
    &mesh_population_module,
    &mesh_moments_module,
    &mesh_blocks_module,
    &mesh_pattern_module,
    &mesh_ldlt_module,
    &mesh_bareiss_module,
    &mesh_schur_module,
    &mesh_qr_module,
    &mesh_cg_module,
    &mesh_gmres_module,
    &mesh_inverse_module,
    &mesh_laplacian_module,
    &mesh_multipoint_module,
    &mesh_series_module,
    &mesh_reconstruction_module,
    &mesh_jet_module,
    &mesh_haar_module,
    &mesh_sylvester_module,
    &mesh_rounding_module,
    &mesh_hmatrix_module,
    &mesh_projection_module,
    &mesh_reduced_module,
    &mesh_hvp_module,
    &mesh_quadratic_module,
    &mesh_lp_module,
    &mesh_proximal_module,
    &mesh_support_module,
    &mesh_parse_module,
    &mesh_tree_module,
    &mesh_subset_module,
    &mesh_matroid_module,
    &mesh_monte_module,
    &mesh_chebyshev_module,
    &mesh_implicit_module,
    &mesh_quadrature_module,
    &mesh_contraction_module,
    &mesh_taylor_module,
};

/* Only the payload owner supplies destruction and observation hooks. A module
 * implementing additional routes for that representation need not own it. */
static const MeshNativeModule *const owners[MESH_KIND_LIMIT] = {
    [MESH_KIND_NUM_Z] = &mesh_arithmetic_module,
    [MESH_KIND_NUM_Q] = &mesh_arithmetic_module,
    [MESH_KIND_NUM_NAT] = &mesh_arithmetic_module,
    [MESH_KIND_NUM_BOOL] = &mesh_arithmetic_module,
    [MESH_KIND_NUM_GF2] = &mesh_arithmetic_module,
    [MESH_KIND_NUM_MINPLUS] = &mesh_arithmetic_module,
    [MESH_KIND_COUNT_SPARSE] = &mesh_arithmetic_module,
    [MESH_KIND_U64_VECTOR] = &mesh_arithmetic_module,
    [MESH_KIND_UNARY] = &mesh_discrete_module,
    [MESH_KIND_AFFINE_GF2] = &mesh_discrete_module,
    [MESH_KIND_CONSTRAINTS] = &mesh_discrete_module,
    [MESH_KIND_CONTROL_XOR] = &mesh_discrete_module,
    [MESH_KIND_PRODUCT_SET] = &mesh_discrete_module,
    [MESH_KIND_RELATION] = &mesh_discrete_module,
    [MESH_KIND_CP] = &mesh_separated_module,
    [MESH_KIND_CP_TROPICAL] = &mesh_separated_module,
    [MESH_KIND_GROUPED_PRODUCT] = &mesh_separated_module,
    [MESH_KIND_POLY_BOOL] = &mesh_symbolic_module,
    [MESH_KIND_WALSH] = &mesh_symbolic_module,
    [MESH_KIND_NUM_VECTOR] = &mesh_vector_module,
    [MESH_KIND_KRONECKER] = &mesh_tensor_module,
    [MESH_KIND_TT] = &mesh_tensor_module,
    [MESH_KIND_MPO] = &mesh_tensor_module,
    [MESH_KIND_LOW_RANK] = &mesh_matrix_module,
    [MESH_KIND_CSR] = &mesh_matrix_module,
    [MESH_KIND_BANDED] = &mesh_matrix_module,
    [MESH_KIND_BOX] = &mesh_bounds_module,
    [MESH_KIND_AFFINE_BOUNDS] = &mesh_bounds_module,
    [MESH_KIND_RECURRENCE] = &mesh_process_module,
    [MESH_KIND_AUTOMATON] = &mesh_process_module,
    [MESH_KIND_DAG] = &mesh_process_module,
    [MESH_KIND_MARKOV] = &mesh_process_module,
    [MESH_KIND_PGF] = &mesh_process_module,
    [MESH_KIND_STATS] = &mesh_process_module,
    [MESH_KIND_UNIVARIATE] = &mesh_polynomial_module,
    [MESH_KIND_CONTINUOUS_CP] = &mesh_polynomial_module,
    [MESH_KIND_RANK1_FAMILY] = &mesh_simulation_module,
    [MESH_KIND_RANK1_RESPONSE] = &mesh_simulation_module,
    [MESH_KIND_RANK1_OBSERVABLE] = &mesh_simulation_module,
    [MESH_KIND_NILPOTENT_FAMILY] = &mesh_interaction_module,
    [MESH_KIND_POLYNOMIAL_VECTOR] = &mesh_interaction_module,
    [MESH_KIND_WEIGHTED_DAG] = &mesh_dag_module,
    [MESH_KIND_BDD] = &mesh_bdd_module,
    [MESH_KIND_FACTOR_GRAPH] = &mesh_factor_graph_module,
    [MESH_KIND_GRAPH_CSR] = &mesh_structured_discrete_module,
    [MESH_KIND_WOODBURY] = &mesh_structured_numeric_module,
    [MESH_KIND_INTERPOLANT] = &mesh_structured_numeric_module,
    [MESH_KIND_FIELD_MOD] = &mesh_structured_numeric_module,
    [MESH_KIND_DESIGN_LOW_RANK] = &mesh_structured_numeric_module,
    [MESH_KIND_RIDGE_MODEL] = &mesh_structured_numeric_module,
    [MESH_KIND_PIECEWISE] = &mesh_structured_fields_module,
    [MESH_KIND_AFFINE3] = &mesh_structured_fields_module,
    [MESH_KIND_AFFINE3_INSTANCES] = &mesh_structured_fields_module,
    [MESH_KIND_FIELD_CP_TT] = &mesh_structured_fields_module,
    [MESH_KIND_EXPRESSION] = &mesh_expression_module,
    [MESH_KIND_GRID_STENCIL] = &mesh_grid_module,
    [MESH_KIND_SEPARABLE_FIELD] = &mesh_grid_module,
    [MESH_KIND_FILTER_KERNEL] = &mesh_grid_module,
    [MESH_KIND_INFERENCE_INPUT] = &mesh_inference_module,
    [MESH_KIND_DECOMPOSITION] = &mesh_inference_module,
    [MESH_KIND_MESSAGES] = &mesh_inference_module,
    [MESH_KIND_CIRCUIT] = &mesh_circuit_module,
    [MESH_KIND_FRONTIER] = &mesh_frontier_module,
    [MESH_KIND_ZDD] = &mesh_zdd_module,
    [MESH_KIND_SAMPLER] = &mesh_sampler_module,
    [MESH_KIND_ADD] = &mesh_add_module,
    [MESH_KIND_HISTOGRAM] = &mesh_histogram_module,
    [MESH_KIND_LUMPING] = &mesh_lumping_module,
    [MESH_KIND_ACTION] = &mesh_orbits_module,
    [MESH_KIND_POPULATION] = &mesh_population_module,
    [MESH_KIND_MOMENTS] = &mesh_moments_module,
    [MESH_KIND_TRANSFER] = &mesh_moments_module,
    [MESH_KIND_BLOCKS] = &mesh_blocks_module,
    [MESH_KIND_PATTERN] = &mesh_pattern_module,
    [MESH_KIND_LDLT] = &mesh_ldlt_module,
    [MESH_KIND_BAREISS] = &mesh_bareiss_module,
    [MESH_KIND_SCHUR] = &mesh_schur_module,
    [MESH_KIND_QR_SCHEDULE] = &mesh_qr_module,
    [MESH_KIND_QR] = &mesh_qr_module,
    [MESH_KIND_INVERSE] = &mesh_inverse_module,
    [MESH_KIND_PRODUCT_TREE] = &mesh_multipoint_module,
    [MESH_KIND_JET] = &mesh_jet_module,
    [MESH_KIND_HAAR] = &mesh_haar_module,
    [MESH_KIND_SYLVESTER] = &mesh_sylvester_module,
    [MESH_KIND_ROUNDING] = &mesh_rounding_module,
    [MESH_KIND_HMATRIX] = &mesh_hmatrix_module,
    [MESH_KIND_REDUCED] = &mesh_reduced_module,
    [MESH_KIND_SUPPORT] = &mesh_support_module,
    [MESH_KIND_LAPLACIAN] = &mesh_laplacian_module,
};

const MeshNativeModule *mesh_native_owner(MeshKind kind)
{
    return (size_t)kind < MESH_KIND_LIMIT ? owners[kind] : NULL;
}

const MeshNativeModule *mesh_registry_module_at(size_t index)
{
    return index < sizeof modules / sizeof modules[0] ? modules[index] : NULL;
}

/* Module zero denotes the legacy table. Store positions instead of copying
 * routes so compiled plans always retain the original descriptor pointers. */
typedef struct {
    size_t module, offset;
} RoutePosition;

typedef struct {
    const char *key;
    size_t first;
    unsigned count, key_bytes, left, right;
} RouteKey;

#include "registry/index.h"
#include "registry/work_v2.h"

/* Keep enrollment independent of route enumeration. Adding an implementation
 * to the registry alone must never opt it into a work model. */
MeshApiStatus mesh_work_registered(MeshContext *ctx, const char *implementation_id, bool *registered)
{
    size_t lo = 0, hi = sizeof work_pins / sizeof *work_pins;
    *registered = false;
    while (lo < hi) {
        /* One visit, three index operations, a table read and one
         * comparison of registry keys (both bounded at generation). */
        const MeshApiStatus status = mesh_api_charge(ctx, 6);
        if (status != MESH_OK)
            return status;
        const size_t mid = lo + (hi - lo) / 2;
        const int order = strcmp(implementation_id, work_pins[mid]);
        if (!order) {
            *registered = true;
            break;
        }
        if (order < 0)
            hi = mid;
        else {
            const MeshApiStatus advance = mesh_api_charge(ctx, 1);
            if (advance != MESH_OK)
                return advance;
            lo = mid + 1;
        }
    }
    return MESH_OK;
}

const MeshBuiltinRoute *mesh_api_route_at(size_t index)
{
    if (index >= sizeof positions / sizeof positions[0])
        return NULL;
    RoutePosition pos = positions[index];
    if (!pos.module)
        return pos.offset < mesh_api_route_count ? &mesh_api_routes[pos.offset] : NULL;
    const MeshNativeModule *module = mesh_registry_module_at(pos.module - 1);
    return module && pos.offset < module->route_count ? &module->routes[pos.offset] : NULL;
}

const MeshBuiltinRoute *mesh_api_context_route_at(const MeshContext *ctx, size_t index)
{
    const size_t builtins = sizeof positions / sizeof positions[0];
    return index < builtins ? mesh_api_route_at(index) : mesh_extension_route_at(ctx, index - builtins);
}

const MeshBuiltinRoute *mesh_registry_candidate(const MeshContext *ctx, MeshRouteRange range, size_t index)
{
    return index < range.count ? mesh_api_route_at(range.slots[index])
                               : mesh_extension_route_at(ctx, index - range.count);
}

bool mesh_registry_conversion_possible(MeshKind source, MeshKind target)
{
    return (size_t)source < MESH_KIND_LIMIT && conversion_sources[source] &&
           (size_t)target < MESH_KIND_LIMIT && conversion_targets[target];
}

MeshRouteRange mesh_registry_conversions(void)
{
    return (MeshRouteRange){conversion_slots, sizeof conversion_slots / sizeof conversion_slots[0]};
}

MeshApiStatus mesh_registry_lookup(MeshContext *ctx, const char *key, bool by_pin, MeshRouteRange *out)
{
    const RouteKey *keys = by_pin ? selector_keys : operation_keys;
    const size_t *slots = by_pin ? selector_slots : operation_slots;
    const size_t *roots = by_pin ? selector_roots : operation_roots;
    *out = (MeshRouteRange){0};
    /* Match the generator's three-byte prefix. The key may be shorter,
     * unknown or an extension. Only strcmp can confirm a built-in hit. */
    if (ctx) {
        MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 3);
        if (status != MESH_OK)
            return status;
    }
    unsigned bucket = 0;
    for (size_t i = 0; i < 3; ++i) {
        if (mesh_api_v2(ctx)) {
            /* Charge the visit before reading even a short key's terminator. */
            MeshApiStatus status = mesh_api_charge(ctx, 1);
            if (status != MESH_OK)
                return status;
        }
        if (!key[i])
            break;
        if (mesh_api_v2(ctx)) {
            MeshApiStatus status = mesh_api_charge(ctx, 3);
            if (status != MESH_OK)
                return status;
        }
        bucket = (33 * bucket + (unsigned char)key[i]) % 256;
    }
    /* Generated one-based children keep older comparison paths stable. */
    size_t index = roots[bucket];
    while (index) {
        const RouteKey *entry = keys + (index - 1);
        /* The stored key, including its terminator, bounds the comparison.
         * A NULL context is the already-admitted second description pass. */
        if (ctx) {
            MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 2 : entry->key_bytes);
            if (status != MESH_OK)
                return status;
        }
        int comparison = strcmp(key, entry->key);
        if (!comparison) {
            *out = (MeshRouteRange){slots + entry->first, entry->count};
            break;
        }
        index = comparison < 0 ? entry->left : entry->right;
    }
    return MESH_OK;
}

MeshApiStatus mesh_native_import(MeshContext *ctx, const char *format, const void *input, size_t bytes,
                                 MeshValue **out)
{
    for (size_t i = 0; i < sizeof modules / sizeof modules[0]; ++i) {
        if (mesh_api_v2(ctx)) {
            MeshApiStatus status = mesh_api_charge(ctx, 1);
            if (status != MESH_OK)
                return status;
        }
        if (!modules[i]->import)
            continue;
        MeshApiStatus status = modules[i]->import(ctx, format, input, bytes, out);
        if (status != MESH_UNSUPPORTED)
            return status;
    }
    return MESH_UNSUPPORTED;
}
