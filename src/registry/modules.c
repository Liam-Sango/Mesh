/* The module list defines import search order. Ownership also depends on contiguous kind ranges.
 * Update both mappings when adding a representation. */
#include "specialists/legacy/routes.h"
#include "api/native.h"
#include "registry/extension.h"
#include "core/vector.h"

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
};

const MeshNativeModule *mesh_native_owner(MeshKind kind)
{
    if (kind >= MESH_KIND_NUM_Z && kind <= MESH_KIND_U64_VECTOR)
        return &mesh_arithmetic_module;
    if (kind >= MESH_KIND_UNARY && kind <= MESH_KIND_RELATION)
        return &mesh_discrete_module;
    if (kind >= MESH_KIND_CP && kind <= MESH_KIND_GROUPED_PRODUCT)
        return &mesh_separated_module;
    if (kind == MESH_KIND_POLY_BOOL || kind == MESH_KIND_WALSH)
        return &mesh_symbolic_module;
    if (kind == MESH_KIND_NUM_VECTOR)
        return &mesh_vector_module;
    if (kind >= MESH_KIND_KRONECKER && kind <= MESH_KIND_MPO)
        return &mesh_tensor_module;
    if (kind >= MESH_KIND_LOW_RANK && kind <= MESH_KIND_BANDED)
        return &mesh_matrix_module;
    if (kind == MESH_KIND_BOX || kind == MESH_KIND_AFFINE_BOUNDS)
        return &mesh_bounds_module;
    if (kind >= MESH_KIND_RECURRENCE && kind <= MESH_KIND_STATS)
        return &mesh_process_module;
    if (kind == MESH_KIND_UNIVARIATE || kind == MESH_KIND_CONTINUOUS_CP)
        return &mesh_polynomial_module;
    if (kind >= MESH_KIND_RANK1_FAMILY && kind <= MESH_KIND_RANK1_OBSERVABLE)
        return &mesh_simulation_module;
    if (kind == MESH_KIND_NILPOTENT_FAMILY || kind == MESH_KIND_POLYNOMIAL_VECTOR)
        return &mesh_interaction_module;
    if (kind == MESH_KIND_WEIGHTED_DAG)
        return &mesh_dag_module;
    if (kind == MESH_KIND_BDD)
        return &mesh_bdd_module;
    if (kind == MESH_KIND_FACTOR_GRAPH)
        return &mesh_factor_graph_module;
    if (kind == MESH_KIND_GRAPH_CSR)
        return &mesh_structured_discrete_module;
    if (kind >= MESH_KIND_WOODBURY && kind <= MESH_KIND_RIDGE_MODEL)
        return &mesh_structured_numeric_module;
    if (kind >= MESH_KIND_PIECEWISE && kind <= MESH_KIND_FIELD_CP_TT)
        return &mesh_structured_fields_module;
    if (kind == MESH_KIND_EXPRESSION)
        return &mesh_expression_module;
    if (kind >= MESH_KIND_GRID_STENCIL && kind <= MESH_KIND_FILTER_KERNEL)
        return &mesh_grid_module;
    return NULL;
}

const MeshBuiltinRoute *mesh_api_context_route_at(const MeshContext *ctx, size_t index)
{
    if (index < mesh_api_route_count)
        return &mesh_api_routes[index];
    index -= mesh_api_route_count;
    for (size_t i = 0; i < sizeof modules / sizeof modules[0]; ++i) {
        if (index < modules[i]->route_count)
            return &modules[i]->routes[index];
        index -= modules[i]->route_count;
    }
    return mesh_extension_route_at(ctx, index);
}

const MeshBuiltinRoute *mesh_api_route_at(size_t index)
{
    return mesh_api_context_route_at(NULL, index);
}

MeshApiStatus mesh_native_import(MeshContext *ctx, const char *format, const void *input, size_t bytes,
                                 MeshValue **out)
{
    for (size_t i = 0; i < sizeof modules / sizeof modules[0]; ++i) {
        if (!modules[i]->import)
            continue;
        MeshApiStatus status = modules[i]->import(ctx, format, input, bytes, out);
        if (status != MESH_UNSUPPORTED)
            return status;
    }
    return MESH_UNSUPPORTED;
}
