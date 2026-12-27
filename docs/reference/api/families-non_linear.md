# mesh/families/non_linear.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Family, encoder, operation, and decoder descriptors are static borrowed objects. Pass their addresses to the legacy core API. On success, encode and apply return owned codes and decode writes to caller storage. Family calculations with enclosed results require binary64 round-to-nearest with gradual underflow. Incompatible environments return `MESH_STATUS_UNSUPPORTED_ENVIRONMENT`, and finite arithmetic overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`.

[Legacy mathematics](../../mathematics/legacy.md)

## mesh_family_non_linear

```c
extern const MeshFamily mesh_family_non_linear;
```

The legacy shared-control XOR descriptor in the static family registry.

## mesh_nonlinear_map_encoder

```c
extern const MeshEncoder mesh_nonlinear_map_encoder;
```

Pass `MeshNonlinearMap` to `mesh_encode`. Each mask fits in four output bits.

## mesh_nonlinear_compose

```c
extern const MeshOperation mesh_nonlinear_compose;
```

Apply to two shared-control XOR codes, with outer first, and return the composed map code.

## mesh_nonlinear_compare

```c
extern const MeshOperation mesh_nonlinear_compare;
```

Apply to two shared-control XOR codes to produce their reusable comparison profile.

## mesh_nonlinear_agreement

```c
extern const MeshDecoder mesh_nonlinear_agreement;
```

Decode a comparison using a pointer to a uint64_t width of at least four into `MeshNonlinearAgreement`.
