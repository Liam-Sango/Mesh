# linear.certify_inverse

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S74.inverse.certify.v1

[S74](../../specialists/S74.md) · registry default exact · available

Return the proposal followed by the true residual infinity norm, contraction factor and verified infinity error bound.

**Inputs in order**  `linear.inverse@1`, `vector.number@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q, Q | `vector.number@1` | Q | exact | Both |
