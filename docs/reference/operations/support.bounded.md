# support.bounded

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S99.support.bounded.v1

[S99](../../specialists/S99.md) · registry default exact · available

Compute a support observation from a bounded S89 inequality system.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `convex.support@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `convex.support@1` | Q | exact | Both |
