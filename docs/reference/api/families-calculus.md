# mesh/families/calculus.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Family, encoder, operation, and decoder descriptors are static borrowed objects. Pass their addresses to the legacy core API. On success, encode and apply return owned codes and decode writes to caller storage. Family calculations with enclosed results require binary64 round-to-nearest with gradual underflow. Incompatible environments return `MESH_STATUS_UNSUPPORTED_ENVIRONMENT`, and finite arithmetic overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`.

[Legacy mathematics](../../mathematics/legacy.md)

## mesh_family_calculus

```c
extern const MeshFamily mesh_family_calculus;
```

The legacy grouped calculus descriptor in the static family registry.

## mesh_calculus_model_encoder

```c
extern const MeshEncoder mesh_calculus_model_encoder;
```

Pass `MeshCalculusModel` to `mesh_encode`. Active groups require finite slope and positive finite base.

## mesh_calculus_log_derivative

```c
extern const MeshOperation mesh_calculus_log_derivative;
```

Apply to one grouped calculus code to enclose F'(0)/F(0) without evaluating F(0). Requires the supported binary64 environment.

## mesh_calculus_decode_derivative

```c
extern const MeshDecoder mesh_calculus_decode_derivative;
```

Use `mesh_decode` with a null query and receive one `MeshFpInterval` for the normalized derivative.
