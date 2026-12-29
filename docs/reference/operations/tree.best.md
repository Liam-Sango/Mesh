# tree.best

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S93.tree.best.v1

[S93](../../specialists/S93.md) · registry default exact · available

Return the maximum product over all runs including the final weight.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `states` (U64). Return the maximum product over all runs including the final weight.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
