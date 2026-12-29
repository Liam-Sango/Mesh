# rounding.train

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S81.rounding.train.v1

[S81](../../specialists/S81.md) · registry default exact · available

Read the accepted approximation as a rational tensor train.

**Inputs in order**  `tensor.rounding@1`

**Nominal output**  `function.tt@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `function.tt@1` | Q | exact | Both |
