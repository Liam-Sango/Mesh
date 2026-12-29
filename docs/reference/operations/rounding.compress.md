# rounding.compress

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S81.rounding.compress.v1

[S81](../../specialists/S81.md) · registry default exact · available

Propose a bounded-rank train and verify its squared Frobenius error.

**Inputs in order**  `function.tt@1`, `scalar.rational@1`

**Nominal output**  `tensor.rounding@1`

**Attributes**  Required `rank` (U64). Propose a bounded-rank train and verify its squared Frobenius error.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `tensor.rounding@1` | Q | exact | Both |
