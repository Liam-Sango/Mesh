# matroid.linear_independent

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S95.matroid.linear_independent.v1

[S95](../../specialists/S95.md) · registry default exact · available

Return a maximum-weight independent column set after checking the matrix rank.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `rank` (U64). Return a maximum-weight independent column set after checking the matrix rank.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `vector.number@1` | Q | exact | Both |
