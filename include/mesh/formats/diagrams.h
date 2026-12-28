#ifndef MESH_FORMATS_DIAGRAMS_H
#define MESH_FORMATS_DIAGRAMS_H

#include <mesh/formats/structured_discrete.h>

/* Both formats use distinct axis IDs in decision order. Children have smaller
 * IDs and strictly greater levels. Binary operations require matching orders.
 *
 * set.zdd@1 uses ID 0 for no sets, ID 1 for just the empty set, and ID i+2
 * for nodes[i]. Omitted variables are absent. High edges to 0 and duplicate
 * nodes are invalid. Equal children are meaningful. set.union and
 * set.intersection return diagrams. set.count returns a natural number.
 * set.contains takes U64_LIST "input" of axis_count membership bits.
 * set.witness returns the first bit vector in lexicographic order, or
 * MESH_INVALID for no sets. set.enumerate takes U64 "limit" and returns
 * a u64 vector containing the number emitted followed by that many rows
 * of axis_count bits in lexicographic order, stopping at limit. */
typedef struct {
    size_t axis_count, node_count, root;
    const uint64_t *axis_ids;
    const MeshBddNode *nodes;
} MeshZddInput;

/* function.add@1 accepts Z or Q. IDs start at zero for leaves and at
 * leaf_count for decisions. Import interns equal exact leaves and reduces
 * duplicate decisions and equal children. Omitted variables are free.
 * function.add and function.multiply apply pointwise in a common domain.
 * function.evaluate takes U64_LIST "input" of axis_count bits. function.sum
 * sums all assignments. function.weighted_sum takes a second diagram of
 * weights in the same domain and returns the sum of pointwise products. */
typedef struct {
    MeshDomain domain;
    size_t axis_count, leaf_count, node_count, root;
    const uint64_t *axis_ids;
    const MeshNumberInput *leaves;
    const MeshBddNode *nodes;
} MeshAddInput;

#endif
