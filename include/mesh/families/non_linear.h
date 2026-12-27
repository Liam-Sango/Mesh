#ifndef MESH_FAMILIES_NON_LINEAR_H
#define MESH_FAMILIES_NON_LINEAR_H

#include <mesh/core/core.h>
#include <mesh/core/family.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


/** The legacy shared-control XOR descriptor in the static family registry. */
extern MESH_PUBLIC const MeshFamily mesh_family_non_linear;

/* A map on bit strings of width >= 4: x -> x XOR mask[L(x)].
 * L(x) has four bits: bit j is the XOR of all input bits at positions
 * congruent to j modulo 4. Each mask fits in four bits and acts on the
 * first four input bits. Thus L(x XOR mask) = L(x) XOR mask. */
typedef struct { uint8_t mask[16]; } MeshNonlinearMap;

/** Comparison at input_bits width. Read counterexample only when has_counterexample
 * is true. The witness uses the low four bits. */
typedef struct {
    uint64_t input_bits;
    /* Exact agreement count is matching_controls * 2^free_bits. */
    uint8_t matching_controls;
    uint64_t free_bits;
    bool has_counterexample;
    uint8_t counterexample;
} MeshNonlinearAgreement;

/** Pass `MeshNonlinearMap` to `mesh_encode`. Each mask fits in four output bits. */
extern MESH_PUBLIC const MeshEncoder mesh_nonlinear_map_encoder;

/** Apply to two shared-control XOR codes, with outer first, and return the composed map code. */
extern MESH_PUBLIC const MeshOperation mesh_nonlinear_compose;

/** Apply to two shared-control XOR codes to produce their reusable comparison profile. */
extern MESH_PUBLIC const MeshOperation mesh_nonlinear_compare;

/** Decode a comparison using a pointer to a uint64_t width of at least four into
 * `MeshNonlinearAgreement`. */
extern MESH_PUBLIC const MeshDecoder mesh_nonlinear_agreement;

#ifdef __cplusplus
}
#endif
#endif
