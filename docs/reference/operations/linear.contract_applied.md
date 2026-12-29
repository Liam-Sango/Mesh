# linear.contract_applied

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S17.kronecker.contract_applied.v1

[S17](../../specialists/S17.md) · registry default exact · available

Compute the inner product of the first function with the operator applied to the third operand.

**Inputs in order**  `function.cp@1`, `linear.kronecker_sum@1`, `function.cp@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q, Q, Q | `scalar.rational@1` | Q | exact | Both |
| Z, Z, Z | `scalar.bigint@1` | Z | exact | Both |

## S19.mpo.contract_applied.v1

[S19](../../specialists/S19.md) · registry default exact · available

Compute the inner product of the first tensor train with the operator applied to the third operand.

**Inputs in order**  `function.tt@1`, `linear.mpo@1`, `function.tt@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q, Q, Q | `scalar.rational@1` | Q | exact | Both |
| Z, Z, Z | `scalar.bigint@1` | Z | exact | Both |
