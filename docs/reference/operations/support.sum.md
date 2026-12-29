# support.sum

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S99.support.sum.v1

[S99](../../specialists/S99.md) · registry default exact · available

Add observations of two sets for their Minkowski sum.

**Inputs in order**  `convex.support@1`, `convex.support@1`

**Nominal output**  `convex.support@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `convex.support@1` | Q | exact | Both |
