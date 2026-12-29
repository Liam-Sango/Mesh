# parse.gradient

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S92.parse.gradient.v1

[S92](../../specialists/S92.md) · registry default exact · available

Differentiate the total inside weight with respect to each production weight in row order.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `nonterminals` (U64). Differentiate the total inside weight with respect to each production weight in row order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `vector.number@1` | Q | exact | Both |
