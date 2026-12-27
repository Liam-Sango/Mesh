#ifndef MESH_FAMILIES_INTEGER_LOGIC_H
#define MESH_FAMILIES_INTEGER_LOGIC_H

#include <mesh/core/core.h>
#include <mesh/core/family.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The legacy checked affine descriptor in the static family registry. */
extern MESH_PUBLIC const MeshFamily mesh_family_integer_logic;

/** Signed affine map x ↦ scale * x + offset. Composition checks both coefficients. */
typedef struct {
    int64_t scale;
    int64_t offset;
} MeshIntegerAffine;

/* The agreement count is zero or 2^agreement_exponent. Subtract it from
 * 2^input_bits for the disagreement count. A counterexample is 0 or 1. */
typedef struct {
    uint64_t input_bits;
    uint64_t agreement_exponent;
    uint8_t counterexample;
    bool has_agreement;
    bool has_counterexample;
} MeshIntegerAgreement;

/** Pass `MeshIntegerAffine` to `mesh_encode` to store one scale and offset pair. */
extern MESH_PUBLIC const MeshEncoder mesh_integer_affine_encoder;

/** Apply to two affine codes, with outer first. Checked coefficient overflow returns
 * `MESH_STATUS_ARITHMETIC_OVERFLOW`. */
extern MESH_PUBLIC const MeshOperation mesh_integer_affine_compose;

/** Apply to two affine codes to construct a reusable agreement profile under a later width
 * query. */
extern MESH_PUBLIC const MeshOperation mesh_integer_affine_compare;

/** Decode an affine comparison profile using a pointer to a uint64_t width into
 * `MeshIntegerAgreement`. */
extern MESH_PUBLIC const MeshDecoder mesh_integer_agreement;

/** Compile borrowed affine stages in array order. An empty array gives the identity.
 * Coefficient overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`. Release the owned result
 * using `mesh_code_destroy`. */
MESH_PUBLIC MeshStatus mesh_integer_compile_pipeline(MeshExecution *execution,
                                         const MeshIntegerAffine *stages,
                                         size_t stage_count, MeshCode **code);

#ifdef __cplusplus
}
#endif
#endif
