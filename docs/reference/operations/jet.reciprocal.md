# jet.reciprocal

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S79.jet.reciprocal.v1

[S79](../../specialists/S79.md) · registry default exact · available

Compute the reciprocal in the truncated algebra.

**Inputs in order**  `algebra.jet@1`

**Nominal output**  `algebra.jet@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `algebra.jet@1` | Q | exact | Both |
