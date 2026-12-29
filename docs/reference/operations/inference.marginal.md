# inference.marginal

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S52.inference.marginal.v1

[S52](../../specialists/S52.md) · registry default exact · available

Read one complete bag in row-major order.

**Inputs in order**  `inference.messages@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `bag` (U64), `length` (U64). Use the zero-based bag index. Set `length` to the product of its axis arities, one for an empty bag.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `vector.number@1` | BOOL | exact | Both |
| MINPLUS | `vector.number@1` | MINPLUS | exact | Both |
| NAT | `vector.number@1` | NAT | exact | Both |
| Q | `vector.number@1` | Q | exact | Both |
