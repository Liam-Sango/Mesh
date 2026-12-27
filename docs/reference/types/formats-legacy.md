# mesh/formats/legacy.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshModularAffineInput

Width-bound form. Stages run in array order; a zero-stage pipeline is
identity. map.compose and map.compare require equal widths and no attrs.
convert.modular_affine binds a legacy affine to the U64 'bits' attribute.

```c
typedef struct {
    uint64_t bits;
    const MeshIntegerAffine *stages;
    size_t stage_count;
} MeshModularAffineInput;
```
