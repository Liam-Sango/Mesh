# mesh/adapters/graph.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Adapters borrow inputs and policies for the call. For routed adapters, a null policy selects the library defaults. A successful result is owned and released with `mesh_value_release`, and failure leaves the output pointer unchanged. Invalid required arguments return `MESH_INVALID`. Import or execution status follows the underlying format, route, numerical policy, and budget.

[Host integration](../../guides/application-adapter.md) · [Calls and pins](../../guides/calling-operations.md)

## mesh_graph_adjacency

```c
MeshApiStatus mesh_graph_adjacency(MeshContext *, const MeshGraphCsrInput *, MeshValue **);
```

Import `MeshGraphCsrInput` as a directed adjacency graph in `graph.csr@1`.

## mesh_graph_reachable

```c
MeshApiStatus mesh_graph_reachable(MeshContext *, const MeshValue *, uint64_t, const MeshPolicy *, MeshValue **);
```

Request `graph.reachability` from a zero-based `source` vertex. The explicit result is a packed reachability bitset.

## mesh_graph_dag

```c
MeshApiStatus mesh_graph_dag(MeshContext *ctx, const MeshNumericDagInput *input, MeshValue **out);
```

Import a weighted directed acyclic graph with topologically ordered vertices and explicit source and sink sets.

## mesh_graph_path_total

```c
MeshApiStatus mesh_graph_path_total(MeshContext *ctx, const MeshValue *dag, const MeshPolicy *policy,
                                    MeshValue **out);
```

Aggregate paths between the DAG source and sink sets in the declared semiring. Parallel edges contribute distinct paths.

## mesh_graph_automaton

```c
MeshApiStatus mesh_graph_automaton(MeshContext *ctx, const MeshWeightedAutomatonInput *input,
                                   MeshValue **out);
```

Import a finite weighted automaton with symbol-major transition matrices.

## mesh_graph_evaluate_word

```c
MeshApiStatus mesh_graph_evaluate_word(MeshContext *ctx, const MeshValue *automaton, const uint64_t *word,
                                       size_t count, const MeshPolicy *policy, MeshValue **out);
```

Aggregate accepting runs for the supplied word of zero-based symbol indices. The caller may supply an empty word.

## mesh_graph_total_length

```c
MeshApiStatus mesh_graph_total_length(MeshContext *ctx, const MeshValue *automaton, uint64_t length,
                                      const MeshPolicy *policy, MeshValue **out);
```

Aggregate accepting runs over words of the requested length. Distinct-word counting requires an unambiguous automaton.
