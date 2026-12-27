#ifndef MESH_FORMATS_BOUNDS_H
#define MESH_FORMATS_BOUNDS_H
#include <mesh/formats/arithmetic.h>
#ifdef __cplusplus
extern "C" {
#endif
/* bounds.box@1: endpoint arrays have length entries. Interval-domain
 * endpoints must be singleton finite intervals; Q endpoints are exact. */
typedef struct {
    MeshDomain domain;
    size_t length;
    const MeshNumberInput *lower, *upper;
} MeshBoxInput;
/* bounds.affine_map@1: row-major coefficients followed by row biases.
 * Interval-domain inputs must be singleton finite intervals. */
typedef struct {
    MeshDomain domain;
    size_t rows, columns;
    const MeshNumberInput *coefficients, *bias;
    size_t coefficient_count, bias_count;
} MeshAffineBoundsInput;
/* bounds.endpoint takes U64 axis and BOOL upper; an empty box has no
 * endpoints. bounds.dot returns a one-dimensional box. bounds.affine
 * takes (affine_map, box) and returns a bounding box, not the image set. */
#ifdef __cplusplus
}
#endif
#endif
