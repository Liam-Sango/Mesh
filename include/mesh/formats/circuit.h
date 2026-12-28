#ifndef MESH_FORMATS_CIRCUIT_H
#define MESH_FORMATS_CIRCUIT_H

#include <mesh/formats/arithmetic.h>

/** Constants, decomposable products and deterministic finite-domain decisions. */
typedef enum {
    MESH_CIRCUIT_FALSE,
    MESH_CIRCUIT_TRUE,
    MESH_CIRCUIT_AND,
    MESH_CIRCUIT_DECISION
} MeshCircuitOp;

/** Zero-based children precede their parent. Constants have no children.
 * AND requires disjoint child scopes. Only DECISION uses axis, a position
 * absent from every child scope. Its child j is guarded by axis == j, with
 * exactly one child per value. Use FALSE to exclude a value. */
typedef struct {
    MeshCircuitOp op;
    size_t axis, count;
    const size_t *children;
} MeshCircuitNode;

/** circuit@1. Supply at least one axis and node. IDs are unique and
 * arities positive. List nonnegative rational weights in axis order,
 * then value order within each axis, or use NULL for unit weights.
 * The last node is the root. circuit.total sums complete assignments,
 * including axes absent from a branch. circuit.witness returns one value
 * per axis in input order or MESH_INVALID for zero total. */
typedef struct {
    size_t axis_count;
    const uint64_t *axis_ids;
    const size_t *arities;
    const MeshNumberInput *weights;
    size_t node_count;
    const MeshCircuitNode *nodes;
} MeshCircuitInput;

/** Nonempty, strictly increasing axis positions. List one byte (0 or 1)
 * per assignment, with the last axis varying fastest. */
typedef struct {
    size_t axis_count;
    const size_t *axes;
    size_t entry_count;
    const uint8_t *allowed;
} MeshFrontierConstraint;

/** frontier@1. Same axes and weights as circuit@1. Axis i is assigned at
 * step i and retained through step forget_after[i] inclusive, between i
 * and axis_count-1. Every constraint is tested at its last axis.
 * frontier.compile produces circuit@1. frontier.bdd produces bool.robdd@1
 * for binary axes with NULL weights. */
typedef struct {
    size_t axis_count;
    const uint64_t *axis_ids;
    const size_t *arities;
    const MeshNumberInput *weights;
    const size_t *forget_after;
    size_t constraint_count;
    const MeshFrontierConstraint *constraints;
} MeshFrontierInput;

#endif
