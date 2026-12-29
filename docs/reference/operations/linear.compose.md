# linear.compose

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S17.kronecker.compose.v1

[S17](../../specialists/S17.md) · registry default exact · available

local matrix products, pairwise terms

**Inputs in order**  `linear.kronecker_sum@1`, `linear.kronecker_sum@1`

**Nominal output**  `linear.kronecker_sum@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `linear.kronecker_sum@1` | INTERVAL | enclosed | Both |
| Q, Q | `linear.kronecker_sum@1` | Q | exact | Both |
| Z, Z | `linear.kronecker_sum@1` | Z | exact | Both |

## S19.mpo.compose.v1

[S19](../../specialists/S19.md) · registry default exact · available

contract shared local axis; ranks multiply

**Inputs in order**  `linear.mpo@1`, `linear.mpo@1`

**Nominal output**  `linear.mpo@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `linear.mpo@1` | INTERVAL | enclosed | Both |
| Q, Q | `linear.mpo@1` | Q | exact | Both |
| Z, Z | `linear.mpo@1` | Z | exact | Both |

## S20.low_rank.compose.v1

[S20](../../specialists/S20.md) · registry default exact · available

U\*(V^T\*P)\*Q^T

**Inputs in order**  `linear.low_rank@1`, `linear.low_rank@1`

**Nominal output**  `linear.low_rank@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `linear.low_rank@1` | INTERVAL | enclosed | Both |
| Q, Q | `linear.low_rank@1` | Q | exact | Both |
| Z, Z | `linear.low_rank@1` | Z | exact | Both |

## S21.csr.compose.v1

[S21](../../specialists/S21.md) · registry default exact · available

sparse product, checked symbolic fill bound or bounded incremental accumulator

**Inputs in order**  `linear.csr@1`, `linear.csr@1`

**Nominal output**  `linear.csr@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2 | `linear.csr@1` | GF2 | exact | Both |
| INTERVAL, INTERVAL | `linear.csr@1` | INTERVAL | enclosed | Both |
| Q, Q | `linear.csr@1` | Q | exact | Both |
| Z, Z | `linear.csr@1` | Z | exact | Both |

## S22.banded.compose.v1

[S22](../../specialists/S22.md) · registry default exact · available

bandwidths add, clipped at dimension

**Inputs in order**  `linear.banded@1`, `linear.banded@1`

**Nominal output**  `linear.banded@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `linear.banded@1` | INTERVAL | enclosed | Both |
| Q, Q | `linear.banded@1` | Q | exact | Both |
| Z, Z | `linear.banded@1` | Z | exact | Both |
