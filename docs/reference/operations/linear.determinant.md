# linear.determinant

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S64.blocks.determinant.v1

[S64](../../specialists/S64.md) · registry default exact · available

Multiply the exact determinants of the transformed blocks.

**Inputs in order**  `linear.blocks@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.rational@1` | Q | exact | Both |

## S71.bareiss.determinant.v1

[S71](../../specialists/S71.md) · registry default exact · available

Return the determinant of the original matrix, correcting for scaling and pivot parity.

**Inputs in order**  `linear.bareiss@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.rational@1` | Q | exact | Both |
