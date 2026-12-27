# mesh/formats/bounds.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshBoxInput

bounds.box@1: endpoint arrays have length entries. Interval-domain
endpoints must be singleton finite intervals; Q endpoints are exact.

```c
typedef struct {
    MeshDomain domain;
    size_t length;
    const MeshNumberInput *lower, *upper;
} MeshBoxInput;
```

## MeshAffineBoundsInput

bounds.affine_map@1: row-major coefficients followed by row biases.
Interval-domain inputs must be singleton finite intervals.

```c
typedef struct {
    MeshDomain domain;
    size_t rows, columns;
    const MeshNumberInput *coefficients, *bias;
    size_t coefficient_count, bias_count;
} MeshAffineBoundsInput;
```
