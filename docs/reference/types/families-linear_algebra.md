# mesh/families/linear_algebra.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshLinearAxisGroup

Repeat this vector factor and symmetric local matrix on count axes.
The matrix is [[diagonal[0], off_diagonal], [off_diagonal, diagonal[1]]].

```c
typedef struct {
    uint64_t count;
    double vector[2];
    double diagonal[2];
    double off_diagonal;
} MeshLinearAxisGroup;
```

## MeshLinearModel

The vector is a tensor product of the repeated factors. Sum the local matrices acting
on their respective axes with identities on all other axes.

```c
typedef struct {
    const MeshLinearAxisGroup *groups;
    size_t group_count;
} MeshLinearModel;
```
