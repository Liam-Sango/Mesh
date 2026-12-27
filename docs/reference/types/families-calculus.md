# mesh/families/calculus.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshCalculusGroup

F(t) = product (base + t * slope)^count. For active groups base must
be positive and finite, and slope finite. Binary64 values are exact inputs.

```c
typedef struct {
    uint64_t count;
    double base;
    double slope;
} MeshCalculusGroup;
```

## MeshCalculusModel

Multiply the factors from all groups to form F(t). A zero count contributes one.

```c
typedef struct {
    const MeshCalculusGroup *groups;
    size_t group_count;
} MeshCalculusModel;
```
