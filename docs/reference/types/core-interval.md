# mesh/core/interval.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshFpInterval

Closed floating-point enclosure used by the lower-level execution API.

```c
typedef struct {
    double lower;
    double upper;
} MeshFpInterval;
```
