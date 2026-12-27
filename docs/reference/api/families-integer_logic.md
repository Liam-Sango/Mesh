# mesh/families/integer_logic.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Family, encoder, operation, and decoder descriptors are static borrowed objects. Pass their addresses to the legacy core API. On success, encode and apply return owned codes and decode writes to caller storage. Family calculations with enclosed results require binary64 round-to-nearest with gradual underflow. Incompatible environments return `MESH_STATUS_UNSUPPORTED_ENVIRONMENT`, and finite arithmetic overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`.

[Legacy mathematics](../../mathematics/legacy.md)

## mesh_family_integer_logic

```c
extern const MeshFamily mesh_family_integer_logic;
```

The legacy checked affine descriptor in the static family registry.

## mesh_integer_affine_encoder

```c
extern const MeshEncoder mesh_integer_affine_encoder;
```

Pass `MeshIntegerAffine` to `mesh_encode` to store one scale and offset pair.

## mesh_integer_affine_compose

```c
extern const MeshOperation mesh_integer_affine_compose;
```

Apply to two affine codes, with outer first. Checked coefficient overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`.

## mesh_integer_affine_compare

```c
extern const MeshOperation mesh_integer_affine_compare;
```

Apply to two affine codes to construct a reusable agreement profile under a later width query.

## mesh_integer_agreement

```c
extern const MeshDecoder mesh_integer_agreement;
```

Decode an affine comparison profile using a pointer to a uint64_t width into `MeshIntegerAgreement`.

## mesh_integer_compile_pipeline

```c
MeshStatus mesh_integer_compile_pipeline(MeshExecution *execution,
                                         const MeshIntegerAffine *stages,
                                         size_t stage_count, MeshCode **code);
```

Compile borrowed affine stages in array order. An empty array gives the identity. Coefficient overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`. Release the owned result using `mesh_code_destroy`.
