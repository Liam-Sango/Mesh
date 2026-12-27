#ifndef MESH_FORMATS_STRUCTURED_DISCRETE_H
#define MESH_FORMATS_STRUCTURED_DISCRETE_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <mesh/formats/arithmetic.h>
/* graph.csr@1: directed graph, offsets has vertex_count+1 entries,
 * starting at zero and ending at edge_count; destinations are vertex IDs.
 * Reachability takes source and returns packed little-bit-order u64 words.
 * witness_path takes source and target and returns vertex IDs; unreachable
 * returns MESH_INVALID. scc returns a label per vertex, with labels assigned
 * deterministically in traversal order. */
typedef struct {
    size_t vertex_count, edge_count;
    const size_t *offsets, *destinations;
} MeshGraphCsrInput;
/* bool.robdd@1: IDs 0 and 1 are false and true; nodes[i] has ID i+2.
 * Every child ID must be smaller and have a strictly greater axis level.
 * Nodes with equal children or duplicate (level, low, high) are rejected.
 * Axis IDs are unique and in decision order. evaluate accepts a U64_LIST
 * "input" of zero/one values. condition takes U64 "axis" and BOOL "value";
 * witness returns the lexicographically first assignment, and count counts
 * all assignments, including levels skipped by the diagram. */
typedef struct {
    size_t level, low, high;
} MeshBddNode;
/** The root is a terminal ID or an entry in nodes with ID equal to its index plus two.
 * List axis_count distinct axis IDs in decision order. */
typedef struct {
    size_t axis_count, node_count, root;
    const uint64_t *axis_ids;
    const MeshBddNode *nodes;
} MeshBddInput;
/* factor.graph@1. Scopes are bitmasks of axis positions, at most 63 axes.
 * Factors list row-major entries with the last scoped axis varying fastest.
 * elimination_order contains axis positions; all other axes are retained in
 * original order. Import validates every induced table size. The operations
 * function.sum and constraints.witness require every axis eliminated;
 * function.marginal preserves the remaining axes as a one-factor graph.
 * distribution.normalize requires Q or interval weights and a strictly
 * positive total. distribution.expectation takes a second factor graph with
 * exactly one observable factor, matching axis IDs and arities;
 * its scope must fit inside a weight factor scope. Signed Q or interval
 * observables use factor.graph@1/observable-input with the same struct and
 * exactly one factor; this tagged value is not admitted as probability weights.
 * distribution.expectation_unit_mass accepts certified Q weights or interval
 * weights returned by distribution.normalize.
 */
typedef struct {
    uint64_t scope;
    size_t entry_count;
    const MeshNumberInput *entries;
} MeshFactorInput;
/** Supply axis_count labels and arities, factor_count local tables and elimination_count
 * axis positions. Positions outside the elimination order remain in the marginal. */
typedef struct {
    MeshDomain domain;
    size_t axis_count, factor_count, elimination_count;
    const uint64_t *axis_ids;
    const size_t *arities, *elimination_order;
    const MeshFactorInput *factors;
} MeshFactorGraphInput;
#endif
