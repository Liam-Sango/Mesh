# system.observe

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S27.observe.v1

[S27](../../specialists/S27.md) · registry default exact · available

Use the original response and n coefficients labelled 0 through n−1 to form a linear observable. Q accepts Q, Z or NAT. Interval requires interval. Sensitivities cannot be used as responses here.

**Inputs in order**  `system.rank1_response@1`, `vector.number@1`

**Nominal output**  `function.rank1_observable@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `function.rank1_observable@1` | INTERVAL | enclosed | Both |
| Q, Q | `function.rank1_observable@1` | Q | exact | Both |
| Q, Z | `function.rank1_observable@1` | Q | exact | Both |

## S28.observe.v1

[S28](../../specialists/S28.md) · registry default exact · available

apply observation to correction without dense inverse

**Inputs in order**  `system.woodbury@1`, `vector.number@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact | Both |

## S28.observe.interval.v1

[S28](../../specialists/S28.md) · registry default enclosed · available

apply observation to correction without dense inverse

**Inputs in order**  `system.woodbury@1`, `vector.number@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
