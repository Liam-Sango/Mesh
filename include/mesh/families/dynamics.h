#ifndef MESH_FAMILIES_DYNAMICS_H
#define MESH_FAMILIES_DYNAMICS_H

#include <mesh/core/core.h>
#include <mesh/core/family.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


/** The legacy finite-state dynamics descriptor in the static family registry. */
extern MESH_PUBLIC const MeshFamily mesh_family_dynamics;

enum { MESH_DYNAMICS_CONTEXTS = 8 };

/* Bits 0..2 are parity pivots. Each of the free_bits remaining coordinates
 * joins parity group (index - 3) % 3. A step XORs the pivots so that the
 * three parity bits move from context s to next[s]. */
typedef struct {
    uint64_t free_bits;
    uint8_t next[MESH_DYNAMICS_CONTEXTS];
    uint8_t events;
} MeshDynamicsInput;

/* The exact count is matching_contexts * 2^free_bits. The lookup count
 * reports the work performed when constructing the event summary. */
typedef struct {
    uint64_t matching_contexts;
    uint64_t free_bits;
    uint64_t transition_lookups;
} MeshDynamicsEventCount;

/** Pass `MeshDynamicsInput` to `mesh_encode`. Transition targets must be valid contexts. */
extern MESH_PUBLIC const MeshEncoder mesh_dynamics_encoder;

/** Apply to one dynamics code to compute first post-step event hits for the eight contexts. */
extern MESH_PUBLIC const MeshOperation mesh_dynamics_summarize;

/** Decode a summary using a pointer to a uint64_t horizon into `MeshDynamicsEventCount`. The
 * exact count is matching_contexts multiplied by 2 raised to free_bits. */
extern MESH_PUBLIC const MeshDecoder mesh_dynamics_event_count;

#ifdef __cplusplus
}
#endif
#endif
