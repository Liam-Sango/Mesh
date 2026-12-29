# reduced.error

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S85.reduced.error.v1

[S85](../../specialists/S85.md) · registry default exact · available

Bound the infinity norm of the lifted state error.

**Inputs in order**  `linear.reduced@1`, `vector.number@1`, `vector.number@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `steps` (U64). Bound the infinity norm of the lifted state error.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q, Q | `scalar.rational@1` | Q | exact | Both |
