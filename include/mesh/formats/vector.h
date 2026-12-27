#ifndef MESH_FORMATS_VECTOR_H
#define MESH_FORMATS_VECTOR_H

#include <mesh/formats/arithmetic.h>

/* vector.number@1. Unique labels specify the order of the entries.
 * A NULL axis_ids pointer denotes labels 0 through length-1. */
typedef struct {
    MeshDomain domain;
    size_t length;
    const uint64_t *axis_ids;
    const MeshNumberInput *entries;
} MeshNumericVectorInput;

#endif
