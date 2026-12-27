# mesh/families/probabilistics.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshProbabilityGroup

Independent Bernoulli trials, grouped by their binary64 probability.

```c
typedef struct { uint64_t count; double probability; } MeshProbabilityGroup;
```

## MeshProbabilityModel

Independent groups contributing to the parity of the total number of successes.

```c
typedef struct { const MeshProbabilityGroup *groups; size_t group_count; } MeshProbabilityModel;
```
