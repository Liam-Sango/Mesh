# lp.value

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S89.lp.value.v1

[S89](../../specialists/S89.md) · registry default exact · available

Return the maximum linear objective over a finite box and inequalities.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
