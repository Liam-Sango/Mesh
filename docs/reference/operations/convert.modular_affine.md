# convert.modular_affine

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## B01.affine.modular.v1

[S01](../../specialists/S01.md) · registry default exact · available

Bind an explicit bits width to the legacy modular affine map.

**Inputs in order**  `legacy.integer_affine@1`

**Nominal output**  `map.modular_affine@1`

**Attributes**  Required `bits` (U64). Width of the modular arithmetic, including zero.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MODULAR | `map.modular_affine@1` | MODULAR | exact | Both |
