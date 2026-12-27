# mesh/formats/vector.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshNumericVectorInput

vector.number@1. Unique labels specify the order of the entries.
A NULL axis_ids pointer denotes labels 0 through length-1.

```c
typedef struct {
    MeshDomain domain;
    size_t length;
    const uint64_t *axis_ids;
    const MeshNumberInput *entries;
} MeshNumericVectorInput;
```
