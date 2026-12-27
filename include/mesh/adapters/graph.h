#ifndef MESH_ADAPTERS_GRAPH_H
#define MESH_ADAPTERS_GRAPH_H
#include <mesh/formats/structured_discrete.h>
#include <mesh/formats/dag.h>
#include <mesh/formats/process.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Inputs and policies are borrowed for the call. Returned values belong to the
 * caller and must be released. On failure, output pointers are unchanged. */

/** Import `MeshGraphCsrInput` as a directed adjacency graph in `graph.csr@1`. */
MESH_PUBLIC MeshApiStatus mesh_graph_adjacency(MeshContext *, const MeshGraphCsrInput *, MeshValue **);

/** Request `graph.reachability` from a zero-based `source` vertex. The explicit result is a
 * packed reachability bitset. */
MESH_PUBLIC MeshApiStatus mesh_graph_reachable(MeshContext *, const MeshValue *, uint64_t, const MeshPolicy *, MeshValue **);

/** Import a weighted directed acyclic graph with topologically ordered vertices and explicit
 * source and sink sets. */
MESH_PUBLIC MeshApiStatus mesh_graph_dag(MeshContext *ctx, const MeshNumericDagInput *input, MeshValue **out);

/** Aggregate paths between the DAG source and sink sets in the declared semiring. Parallel
 * edges contribute distinct paths. */
MESH_PUBLIC MeshApiStatus mesh_graph_path_total(MeshContext *ctx, const MeshValue *dag, const MeshPolicy *policy,
                                    MeshValue **out);

/** Import a finite weighted automaton with symbol-major transition matrices. */
MESH_PUBLIC MeshApiStatus mesh_graph_automaton(MeshContext *ctx, const MeshWeightedAutomatonInput *input,
                                   MeshValue **out);

/** Aggregate accepting runs for the supplied word of zero-based symbol indices. The caller may
 * supply an empty word. */
MESH_PUBLIC MeshApiStatus mesh_graph_evaluate_word(MeshContext *ctx, const MeshValue *automaton, const uint64_t *word,
                                       size_t count, const MeshPolicy *policy, MeshValue **out);

/** Aggregate accepting runs over words of the requested length. Distinct-word counting requires
 * an unambiguous automaton. */
MESH_PUBLIC MeshApiStatus mesh_graph_total_length(MeshContext *ctx, const MeshValue *automaton, uint64_t length,
                                      const MeshPolicy *policy, MeshValue **out);
#ifdef __cplusplus
}
#endif
#endif
