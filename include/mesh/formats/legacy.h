#ifndef MESH_FORMATS_LEGACY_H
#define MESH_FORMATS_LEGACY_H
#include <mesh/mesh.h>
#include <mesh/families/integer_logic.h>
#include <mesh/families/floating_point.h>
#include <mesh/families/linear_algebra.h>
#include <mesh/families/non_linear.h>
#include <mesh/families/probabilistics.h>
#include <mesh/families/dynamics.h>
#include <mesh/families/calculus.h>
/* Typed imports: legacy.integer_affine@1: MeshIntegerAffine;
 * legacy.fp_groups@1: MeshGroupedBernoulliInput;
 * legacy.linear_groups@1: MeshLinearModel;
 * legacy.nonlinear_map@1: MeshNonlinearMap;
 * legacy.parity_groups@1: MeshProbabilityModel;
 * legacy.dynamics@1: MeshDynamicsInput;
 * legacy.calculus_groups@1: MeshCalculusModel.
 * Model arrays are copied on import. map.compare requires a U64 `bits`
 * attribute and returns (agreement count, disagreement count[, witness]).
 * dynamics.event_count requires a U64 `horizon` attribute. Counts remain
 * symbolic. distribution.moments12 returns (mean, variance) intervals.
 * map.compose takes outer then inner. The dynamics summary is an intermediate
 * legacy.dynamics_summary@1 value, not an import schema. */
/* Width-bound form. Stages run in array order; a zero-stage pipeline is
 * identity. map.compose and map.compare require equal widths and no attrs.
 * convert.modular_affine binds a legacy affine to the U64 'bits' attribute. */
typedef struct {
    uint64_t bits;
    const MeshIntegerAffine *stages;
    size_t stage_count;
} MeshModularAffineInput;
#endif
