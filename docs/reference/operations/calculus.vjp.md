# calculus.vjp

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S46.expression.vjp.v1

[S46](../../specialists/S46.md) · registry default exact · available

seed scalar output cotangent and return scaled gradients

**Inputs in order**  `expression.dag@1`, `vector.number@1`, `scalar.rational@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q, Q | `vector.number@1` | Q | exact | Both |

## S46.expression.vjp.interval.v1

[S46](../../specialists/S46.md) · registry default enclosed · available

seed scalar output cotangent and return scaled gradients

**Inputs in order**  `expression.dag@1`, `vector.number@1`, `scalar.interval@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL, INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
