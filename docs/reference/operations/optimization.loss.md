# optimization.loss

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S50.loss.v1

[S50](../../specialists/S50.md) · registry default exact · available

evaluate residual norm and penalty with factors

**Inputs in order**  `linear.design_low_rank@1`, `vector.number@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact | Both |

## S50.loss.interval.v1

[S50](../../specialists/S50.md) · registry default enclosed · available

evaluate residual norm and penalty with factors

**Inputs in order**  `linear.design_low_rank@1`, `vector.number@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
