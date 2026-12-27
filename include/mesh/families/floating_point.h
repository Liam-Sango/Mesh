#ifndef MESH_FAMILIES_FLOATING_POINT_H
#define MESH_FAMILIES_FLOATING_POINT_H

#include <mesh/core/core.h>
#include <mesh/core/family.h>
#include <mesh/core/interval.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


/** The legacy grouped-moments descriptor in the static family registry. */
extern MESH_PUBLIC const MeshFamily mesh_family_floating_point;

/* Each group represents count independent Bernoulli choices with the given
 * success probability and weight. Choices in different groups are independent. */
typedef struct {
    uint64_t count;
    double weight;
    double probability;
} MeshFpGroup;

/** Add bias to the sum of weighted successes across all groups. */
typedef struct {
    double bias;
    const MeshFpGroup *groups;
    size_t group_count;
} MeshFpModel;

/* Bounds enclose the exact real-valued moments of the binary64 inputs.
 * Computation requires binary64 round-to-nearest with gradual underflow. */
typedef struct {
    MeshFpInterval mean;
    MeshFpInterval variance;
} MeshFpMoments;

/** Pass `MeshFpModel` with finite bias, weights, and probabilities in [0, 1] to `mesh_encode`. */
extern MESH_PUBLIC const MeshEncoder mesh_fp_model_encoder;

/** Apply to one grouped Bernoulli model to enclose population mean and variance. Requires the
 * supported binary64 environment. */
extern MESH_PUBLIC const MeshOperation mesh_fp_compute_moments;

/** Decode a moments code with a null query into caller-provided `MeshFpMoments`. */
extern MESH_PUBLIC const MeshDecoder mesh_fp_decode_moments;

#ifdef __cplusplus
}
#endif
#endif
