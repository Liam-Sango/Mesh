# jet.derivative

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S79.jet.derivative.v1

[S79](../../specialists/S79.md) · registry default exact · available

Return the indexed derivative including factorial scaling.

**Inputs in order**  `algebra.jet@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `index` (U64). Use the graded, zero-based monomial index.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.rational@1` | Q | exact | Both |
