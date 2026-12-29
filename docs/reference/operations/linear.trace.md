# linear.trace

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S17.kronecker.trace.v1

[S17](../../specialists/S17.md) · registry default exact · available

sum of products of local traces

**Inputs in order**  `linear.kronecker_sum@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.bigint@1` | Z | exact | Both |

## S19.mpo.trace.v1

[S19](../../specialists/S19.md) · registry default exact · available

sum diagonal local slices, chain contraction

**Inputs in order**  `linear.mpo@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.bigint@1` | Z | exact | Both |

## S20.low_rank.trace.v1

[S20](../../specialists/S20.md) · registry default exact · available

sum_j V\[:,j\]^T U\[:,j\] for square

**Inputs in order**  `linear.low_rank@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.bigint@1` | Z | exact | Both |
