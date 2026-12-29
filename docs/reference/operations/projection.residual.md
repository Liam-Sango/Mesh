# projection.residual

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S83.projection.residual.v1

[S83](../../specialists/S83.md) · registry default exact · available

Validate the basis and return the exact squared projection residual.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `rows` (U64). Validate the basis and return the exact squared projection residual.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
