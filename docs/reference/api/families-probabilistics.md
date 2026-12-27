# mesh/families/probabilistics.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Family, encoder, operation, and decoder descriptors are static borrowed objects. Pass their addresses to the legacy core API. On success, encode and apply return owned codes and decode writes to caller storage. Family calculations with enclosed results require binary64 round-to-nearest with gradual underflow. Incompatible environments return `MESH_STATUS_UNSUPPORTED_ENVIRONMENT`, and finite arithmetic overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`.

[Legacy mathematics](../../mathematics/legacy.md)

## mesh_family_probabilistics

```c
extern const MeshFamily mesh_family_probabilistics;
```

The legacy grouped parity descriptor in the static family registry.

## mesh_probability_encoder

```c
extern const MeshEncoder mesh_probability_encoder;
```

Pass `MeshProbabilityModel` with valid Bernoulli probabilities to `mesh_encode`.

## mesh_probability_parity

```c
extern const MeshOperation mesh_probability_parity;
```

Apply to one grouped model to enclose the probability of an odd number of successes. Requires the supported binary64 environment.

## mesh_probability_decode

```c
extern const MeshDecoder mesh_probability_decode;
```

Decode the parity code with a null query into caller-provided `MeshFpInterval`.
