#ifndef MESH_FAMILIES_CALCULUS_H
#define MESH_FAMILIES_CALCULUS_H

#include <mesh/core/core.h>
#include <mesh/core/family.h>
#include <mesh/core/interval.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


/** The legacy grouped calculus descriptor in the static family registry. */
extern MESH_PUBLIC const MeshFamily mesh_family_calculus;

/* F(t) = product (base + t * slope)^count. For active groups base must
 * be positive and finite, and slope finite. Binary64 values are exact inputs. */
typedef struct {
    uint64_t count;
    double base;
    double slope;
} MeshCalculusGroup;

/** Multiply the factors from all groups to form F(t). A zero count contributes one. */
typedef struct {
    const MeshCalculusGroup *groups;
    size_t group_count;
} MeshCalculusModel;

/** Pass `MeshCalculusModel` to `mesh_encode`. Active groups require finite slope and positive
 * finite base. */
extern MESH_PUBLIC const MeshEncoder mesh_calculus_model_encoder;

/** Apply to one grouped calculus code to enclose F'(0)/F(0) without evaluating F(0).
 * Requires the supported binary64 environment. */
extern MESH_PUBLIC const MeshOperation mesh_calculus_log_derivative;

/** Use `mesh_decode` with a null query and receive one `MeshFpInterval` for the normalized
 * derivative. */
extern MESH_PUBLIC const MeshDecoder mesh_calculus_decode_derivative;

#ifdef __cplusplus
}
#endif
#endif
