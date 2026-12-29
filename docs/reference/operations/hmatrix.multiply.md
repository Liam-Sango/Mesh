# hmatrix.multiply

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S82.hmatrix.multiply.v1

[S82](../../specialists/S82.md) · registry default exact · available

Compose compatible matrices in operand order.

**Inputs in order**  `linear.hmatrix@1`, `linear.hmatrix@1`

**Nominal output**  `linear.hmatrix@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `linear.hmatrix@1` | Q | exact | Both |
