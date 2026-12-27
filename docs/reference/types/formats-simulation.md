# mesh/formats/simulation.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshRankOneFamilyInput

system.rank1_family@1. Base is the packed lower triangle of a symmetric
matrix, rows in order. Direction and forcing have dimension entries.
Weights has parameter_count entries. Basis and parameter IDs are
sequential. Inputs use Q or finite interval arithmetic.

system.solve_family builds a compact response. Evaluate a response or
observation with U64_LIST 'configuration' (0 means -1, 1 means +1).
system.observe takes a labelled row vector. system.energy takes a
square row-major matrix as vector.number@1, with sequential labels.
calculus.sensitivity selects the parameter with U64 'axis'. Linear
observations support extrema modes min, max, both and *_with_witness;
energy supports max and max_with_witness when PSD is certified.

```c
typedef struct {
    MeshDomain domain;
    size_t dimension, parameter_count;
    const MeshNumberInput *base_lower, *direction, *forcing, *weights;
    MeshNumberInput offset;
} MeshRankOneFamilyInput;
```

## MeshNilpotentEdgeInput

system.nilpotent_family@1. Edges describe N[row,col] contributions of
coefficient times x[variable]. Vertices are ordered by nondecreasing
layer, and each edge goes from a strictly lower to a higher layer.
Layer IDs lie in [0, max_depth]. Edges are sorted by row and duplicates
contribute additively. All coefficient and forcing arrays are copied.

system.solve_family returns the Boolean-polynomial response vector.
function.evaluate takes U64_LIST 'indices' of 0/1 variable values.
distribution.expectation takes U64_LIST 'numerators' and 'denominators'
of independent Bernoulli probabilities in sequential variable order.

```c
typedef struct {
    size_t row, col, variable;
    MeshNumberInput coefficient;
} MeshNilpotentEdgeInput;
```

## MeshNilpotentFamilyInput

Use system.nilpotent_family@1 with dimension layer labels and forcing entries.
Edges are ordered by row and reference zero-based variable indices.

```c
typedef struct {
    MeshDomain domain;
    size_t dimension, variable_count, max_depth;
    const uint64_t *layers;
    const MeshNumberInput *forcing;
    const MeshNilpotentEdgeInput *edges;
    size_t edge_count;
} MeshNilpotentFamilyInput;
```
