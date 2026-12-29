# implicit.directional

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S87.implicit.directional.v1

[S87](../../specialists/S87.md) · registry default exact · available

Return the exact state derivative along the supplied parameter direction.

**Inputs in order**  `vector.number@1`, `vector.number@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `degree` (U64). Return the exact state derivative along the supplied parameter direction.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q, Q | `vector.number@1` | Q | exact | Both |
