# mesh/core/family.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshFamily

Static registry entry with a machine-readable key and a display name.

```c
typedef struct {
    const char *key;
    const char *name;
} MeshFamily;
```
