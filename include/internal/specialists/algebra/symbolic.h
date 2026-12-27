#ifndef MESH_API_SYMBOLIC_H
#define MESH_API_SYMBOLIC_H

/* Shared symbolic bounds and Bernoulli contractions. Distinguish the number of intermediate
 * candidates from the number of terms that survive combination. */

#include "api/native.h"
#include "core/numeric.h"

enum {
    MESH_SYMBOLIC_AXES = 0,
    MESH_SYMBOLIC_TERMS = 1,
    MESH_SYMBOLIC_CANDIDATES = 2,
    MESH_SYMBOLIC_DEGREE = 3
};

MeshApiStatus mesh_symbolic_bernoulli_term(MeshContext *, size_t axes, const uint64_t *support,
                                           const MeshNum *coefficient, const uint64_t *numerators,
                                           const uint64_t *denominators, MeshNum *out);
#endif
