#ifndef MESH_FORMATS_DAG_H
#define MESH_FORMATS_DAG_H
#include <mesh/formats/arithmetic.h>
/* graph.dag@1/numeric-input. Vertices are topologically numbered; edges
 * must be ordered by source and each from < to. Repeated edges are distinct.
 * Source and sink sets are nonempty, sorted, and duplicate-free. The result
 * aggregates all source-to-sink paths, including length-zero paths. BOOL,
 * NAT, nonnegative Q, and MINPLUS are supported. shortest_path requires
 * MINPLUS and returns (distance, vertex-index vector); ties keep the first
 * encountered predecessor and then the smallest sink. Unreachable shortest
 * paths return MESH_INVALID. Reachability uses nonzero-weight edges. */
typedef struct {
  size_t from, to;
  MeshNumberInput weight;
} MeshNumericDagEdge;
/** Use graph.dag@1/numeric-input for multiple sources and sinks. Supply edge_count
 * edges and sorted sets of source_count and sink_count distinct vertex indices. */
typedef struct {
  MeshDomain domain;
  size_t vertex_count, edge_count, source_count, sink_count;
  const MeshNumericDagEdge *edges;
  const size_t *sources, *sinks;
} MeshNumericDagInput;
#endif
