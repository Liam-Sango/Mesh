#include "vector_adapter.h"

#include <mesh/adapters/vector.h>

static MeshApiStatus import_factors(MeshContext *context, const AppFactoredVector *vector, MeshValue **value)
{
    const MeshCpI64Input input = {
        .axis_ids = vector->axis_ids,
        .arities = vector->arities,
        .axis_count = vector->axes,
        .term_count = vector->rank,
        .coefficients = vector->factors,
        .coefficient_count = vector->factor_count,
    };
    return mesh_vector_factors(context, &input, value);
}

MeshApiStatus app_vector_dot(MeshContext *context, const AppFactoredVector *left,
                             const AppFactoredVector *right, int64_t *result)
{
    if (!context || !left || !right || !result)
        return MESH_INVALID;
    MeshValue *a = NULL, *b = NULL, *dot = NULL;
    MeshApiStatus status = import_factors(context, left, &a);
    if (status == MESH_OK)
        status = import_factors(context, right, &b);
    if (status == MESH_OK)
        status = mesh_vector_dot(context, a, b, NULL, &dot);
    if (status == MESH_OK)
        status = mesh_value_get_i64(context, dot, result);
    mesh_value_release(dot);
    mesh_value_release(b);
    mesh_value_release(a);
    return status;
}
