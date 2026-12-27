#ifndef MESH_FAMILIES_PROBABILISTICS_H
#define MESH_FAMILIES_PROBABILISTICS_H
#include <mesh/core/core.h>
#include <mesh/core/family.h>
#include <mesh/core/interval.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


/** The legacy grouped parity descriptor in the static family registry. */
extern MESH_PUBLIC const MeshFamily mesh_family_probabilistics;
/* Independent Bernoulli trials, grouped by their binary64 probability. */
typedef struct { uint64_t count; double probability; } MeshProbabilityGroup;
/** Independent groups contributing to the parity of the total number of successes. */
typedef struct { const MeshProbabilityGroup *groups; size_t group_count; } MeshProbabilityModel;

/** Pass `MeshProbabilityModel` with valid Bernoulli probabilities to `mesh_encode`. */
extern MESH_PUBLIC const MeshEncoder mesh_probability_encoder;

/** Apply to one grouped model to enclose the probability of an odd number of successes.
 * Requires the supported binary64 environment. */
extern MESH_PUBLIC const MeshOperation mesh_probability_parity;

/** Decode the parity code with a null query into caller-provided `MeshFpInterval`. */
extern MESH_PUBLIC const MeshDecoder mesh_probability_decode;
#ifdef __cplusplus
}
#endif
#endif
