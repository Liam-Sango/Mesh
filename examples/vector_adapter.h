#ifndef EXAMPLE_VECTOR_ADAPTER_H
#define EXAMPLE_VECTOR_ADAPTER_H

#include <mesh/mesh.h>

typedef struct {
    const uint64_t *axis_ids, *arities;
    size_t axes, rank;
    const int64_t *factors;
    size_t factor_count;
} AppFactoredVector;

/* Borrows the context and both vectors. Stores the exact result if it fits i64. */
MeshApiStatus app_vector_dot(MeshContext *context, const AppFactoredVector *left,
                             const AppFactoredVector *right, int64_t *result);

#endif
