# expression.evaluate

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S45.expression.evaluate.v1

[S45](../../specialists/S45.md) · registry default exact · available

topological evaluate

**Inputs in order**  `expression.dag@1`, `vector.number@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
