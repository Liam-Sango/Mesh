#ifndef MESH_FAMILIES_LINEAR_ALGEBRA_H
#define MESH_FAMILIES_LINEAR_ALGEBRA_H

#include <mesh/core/core.h>
#include <mesh/core/family.h>
#include <mesh/core/interval.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


/** The legacy grouped Rayleigh descriptor in the static family registry. */
extern MESH_PUBLIC const MeshFamily mesh_family_linear_algebra;

/* Repeat this vector factor and symmetric local matrix on count axes.
 * The matrix is [[diagonal[0], off_diagonal], [off_diagonal, diagonal[1]]]. */
typedef struct {
    uint64_t count;
    double vector[2];
    double diagonal[2];
    double off_diagonal;
} MeshLinearAxisGroup;

/** The vector is a tensor product of the repeated factors. Sum the local matrices acting
 * on their respective axes with identities on all other axes. */
typedef struct {
    const MeshLinearAxisGroup *groups;
    size_t group_count;
} MeshLinearModel;

/** Pass `MeshLinearModel` to `mesh_encode`. Active local vectors must be nonzero, with finite
 * vector and matrix coefficients. */
extern MESH_PUBLIC const MeshEncoder mesh_linear_model_encoder;

/** Apply to one grouped linear model to enclose the Rayleigh quotient. Requires the supported
 * binary64 environment. */
extern MESH_PUBLIC const MeshOperation mesh_linear_rayleigh_quotient;

/** Decode one Rayleigh result with a null query into `MeshFpInterval`. */
extern MESH_PUBLIC const MeshDecoder mesh_linear_decode_rayleigh;

#ifdef __cplusplus
}
#endif
#endif
