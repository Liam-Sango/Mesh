# support.affine

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S99.support.affine.v1

[S99](../../specialists/S99.md) · registry default exact · available

Verify the child direction Aᵀu and add the translation contribution bᵀu.

**Inputs in order**  `convex.support@1`, `vector.number@1`, `vector.number@1`

**Nominal output**  `convex.support@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q, Q | `convex.support@1` | Q | exact | Both |
