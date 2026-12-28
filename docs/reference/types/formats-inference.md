# mesh/formats/inference.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshInferenceBag

Bag zero is its own parent. Other parents precede their children.
List strictly increasing axis positions, excluding conditioned axes.

```c
typedef struct {
    size_t parent, axis_count;
    const size_t *axes;
} MeshInferenceBag;
```

## MeshInferenceFactor

A table belongs to exactly one bag. Scope positions increase strictly.
The last position varies fastest. For each entry supply statistic_count
signed additive observations, stored consecutively.

```c
typedef struct {
    size_t owner, axis_count;
    const size_t *axes;
    size_t entry_count;
    const MeshNumberInput *entries;
    const int64_t *statistics;
} MeshInferenceFactor;
```

## MeshInferenceInput

Import inference.input@1, inference.tree@1 or inference.messages@1.
Tree import also validates the decomposition. Messages import additionally
prepares both directions and requires an empty cutset. Use unique axis IDs,
positive arities, at least one axis and one bag, and sorted cutset positions.
Domains are NAT, nonnegative Q, BOOL and MINPLUS. Finite min-plus
entries must be integral and fit int64_t, including through the S33
bridge. Witness and top-k joins check signed 64-bit sums. Statistics
require Q. A positive infinity entry excludes that assignment.

```c
typedef struct {
    MeshDomain domain;
    size_t axis_count;
    const uint64_t *axis_ids;
    const size_t *arities;
    size_t bag_count;
    const MeshInferenceBag *bags;
    size_t factor_count;
    const MeshInferenceFactor *factors;
    size_t cutset_count;
    const size_t *cutset;
    size_t statistic_count;
} MeshInferenceInput;
```

## MeshInferenceGraphInput

Import inference.input@1/from-factor-graph using S33 scopes and tables.
Supply one bag index per factor. The decomposition replaces the elimination order.

```c
typedef struct {
    const MeshFactorGraphInput *graph;
    size_t bag_count;
    const MeshInferenceBag *bags;
    const size_t *owners;
} MeshInferenceGraphInput;
```
