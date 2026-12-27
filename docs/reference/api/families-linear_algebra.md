# mesh/families/linear_algebra.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Family, encoder, operation, and decoder descriptors are static borrowed objects. Pass their addresses to the legacy core API. On success, encode and apply return owned codes and decode writes to caller storage. Family calculations with enclosed results require binary64 round-to-nearest with gradual underflow. Incompatible environments return `MESH_STATUS_UNSUPPORTED_ENVIRONMENT`, and finite arithmetic overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`.

[Legacy mathematics](../../mathematics/legacy.md)

## mesh_family_linear_algebra

```c
extern const MeshFamily mesh_family_linear_algebra;
```

The legacy grouped Rayleigh descriptor in the static family registry.

## mesh_linear_model_encoder

```c
extern const MeshEncoder mesh_linear_model_encoder;
```

Pass `MeshLinearModel` to `mesh_encode`. Active local vectors must be nonzero, with finite vector and matrix coefficients.

## mesh_linear_rayleigh_quotient

```c
extern const MeshOperation mesh_linear_rayleigh_quotient;
```

Apply to one grouped linear model to enclose the Rayleigh quotient. Requires the supported binary64 environment.

## mesh_linear_decode_rayleigh

```c
extern const MeshDecoder mesh_linear_decode_rayleigh;
```

Decode one Rayleigh result with a null query into `MeshFpInterval`.
