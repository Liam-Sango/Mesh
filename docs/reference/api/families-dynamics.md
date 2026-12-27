# mesh/families/dynamics.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Family, encoder, operation, and decoder descriptors are static borrowed objects. Pass their addresses to the legacy core API. On success, encode and apply return owned codes and decode writes to caller storage. Family calculations with enclosed results require binary64 round-to-nearest with gradual underflow. Incompatible environments return `MESH_STATUS_UNSUPPORTED_ENVIRONMENT`, and finite arithmetic overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`.

[Legacy mathematics](../../mathematics/legacy.md)

## mesh_family_dynamics

```c
extern const MeshFamily mesh_family_dynamics;
```

The legacy finite-state dynamics descriptor in the static family registry.

## mesh_dynamics_encoder

```c
extern const MeshEncoder mesh_dynamics_encoder;
```

Pass `MeshDynamicsInput` to `mesh_encode`. Transition targets must be valid contexts.

## mesh_dynamics_summarize

```c
extern const MeshOperation mesh_dynamics_summarize;
```

Apply to one dynamics code to compute first post-step event hits for the eight contexts.

## mesh_dynamics_event_count

```c
extern const MeshDecoder mesh_dynamics_event_count;
```

Decode a summary using a pointer to a uint64_t horizon into `MeshDynamicsEventCount`. The exact count is matching_contexts multiplied by 2 raised to free_bits.
