# mesh/families/floating_point.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Family, encoder, operation, and decoder descriptors are static borrowed objects. Pass their addresses to the legacy core API. On success, encode and apply return owned codes and decode writes to caller storage. Family calculations with enclosed results require binary64 round-to-nearest with gradual underflow. Incompatible environments return `MESH_STATUS_UNSUPPORTED_ENVIRONMENT`, and finite arithmetic overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`.

[Legacy mathematics](../../mathematics/legacy.md)

## mesh_family_floating_point

```c
extern const MeshFamily mesh_family_floating_point;
```

The legacy grouped-moments descriptor in the static family registry.

## mesh_fp_model_encoder

```c
extern const MeshEncoder mesh_fp_model_encoder;
```

Pass `MeshFpModel` with finite bias, weights, and probabilities in [0, 1] to `mesh_encode`.

## mesh_fp_compute_moments

```c
extern const MeshOperation mesh_fp_compute_moments;
```

Apply to one grouped Bernoulli model to enclose population mean and variance. Requires the supported binary64 environment.

## mesh_fp_decode_moments

```c
extern const MeshDecoder mesh_fp_decode_moments;
```

Decode a moments code with a null query into caller-provided `MeshFpMoments`.
