# mesh/core/family.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

A code belongs to its execution. Code producers transfer one owned reference on success, and code outputs remain unchanged on failure. Codec callbacks report `MeshStatus`. Admitted work stays charged. Declared resource limits cover both the reported resident data and tracked allocations.

[Legacy mathematics](../../mathematics/legacy.md)

## mesh_family_count

```c
size_t mesh_family_count(void);
```

Return the number of legacy families in the static registry.

## mesh_family_at

```c
const MeshFamily *mesh_family_at(size_t index);
```

Return a borrowed static descriptor at the requested zero-based index. An out-of-range index returns null.
