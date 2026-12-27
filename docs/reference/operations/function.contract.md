# function.contract

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S15.cp.contract.v1

[S15](../../specialists/S15.md) · registry default exact · available

Full inner product over all coordinates of the two CP functions.

**Inputs in order**  `function.cp@1`, `function.cp@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| BOOL, BOOL | `scalar.bool@1` | BOOL | exact |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed |
| Q, Q | `scalar.rational@1` | Q | exact |
| Z, Z | `scalar.bigint@1` | Z | exact |

## S16.grouped.contract.v1

[S16](../../specialists/S16.md) · registry default exact · available

grouped matching factors -> local contraction powers

**Inputs in order**  `function.grouped_product@1`, `function.grouped_product@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| BOOL, BOOL | `scalar.bool@1` | BOOL | exact |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed |
| NAT, NAT | `scalar.natural@1` | NAT | exact |
| Q, Q | `scalar.rational@1` | Q | exact |
| Z, Z | `scalar.bigint@1` | Z | exact |

## S18.tt.contract.v1

[S18](../../specialists/S18.md) · registry default exact · available

inner product via transfer matrices

**Inputs in order**  `function.tt@1`, `function.tt@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| BOOL, BOOL | `scalar.bool@1` | BOOL | exact |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed |
| NAT, NAT | `scalar.natural@1` | NAT | exact |
| Q, Q | `scalar.rational@1` | Q | exact |
| Z, Z | `scalar.bigint@1` | Z | exact |

## mesh.vector.contract.v1

Core vectors · registry default exact · available

Compute the sum of products of entries with matching ordered vector labels.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact |
