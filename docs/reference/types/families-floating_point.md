# mesh/families/floating_point.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshFpGroup

Each group represents count independent Bernoulli choices with the given
success probability and weight. Choices in different groups are independent.

```c
typedef struct {
    uint64_t count;
    double weight;
    double probability;
} MeshFpGroup;
```

## MeshFpModel

Add bias to the sum of weighted successes across all groups.

```c
typedef struct {
    double bias;
    const MeshFpGroup *groups;
    size_t group_count;
} MeshFpModel;
```

## MeshFpMoments

Bounds enclose the exact real-valued moments of the binary64 inputs.
Computation requires binary64 round-to-nearest with gradual underflow.

```c
typedef struct {
    MeshFpInterval mean;
    MeshFpInterval variance;
} MeshFpMoments;
```
