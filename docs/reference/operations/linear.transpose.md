# linear.transpose

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S17.kronecker.transpose.v1

[S17](../../specialists/S17.md) · registry default exact · available

transpose local matrices

**Inputs in order**  `linear.kronecker_sum@1`

**Nominal output**  `linear.kronecker_sum@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `linear.kronecker_sum@1` | INTERVAL | enclosed | Both |
| Q | `linear.kronecker_sum@1` | Q | exact | Both |
| Z | `linear.kronecker_sum@1` | Z | exact | Both |

## S19.mpo.transpose.v1

[S19](../../specialists/S19.md) · registry default exact · available

swap local input/output axes

**Inputs in order**  `linear.mpo@1`

**Nominal output**  `linear.mpo@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `linear.mpo@1` | INTERVAL | enclosed | Both |
| Q | `linear.mpo@1` | Q | exact | Both |
| Z | `linear.mpo@1` | Z | exact | Both |

## S20.low_rank.transpose.v1

[S20](../../specialists/S20.md) · registry default exact · available

swap U,V

**Inputs in order**  `linear.low_rank@1`

**Nominal output**  `linear.low_rank@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `linear.low_rank@1` | INTERVAL | enclosed | Both |
| Q | `linear.low_rank@1` | Q | exact | Both |
| Z | `linear.low_rank@1` | Z | exact | Both |

## S21.csr.transpose.v1

[S21](../../specialists/S21.md) · registry default exact · available

count/scatter transpose

**Inputs in order**  `linear.csr@1`

**Nominal output**  `linear.csr@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `linear.csr@1` | GF2 | exact | Both |
| INTERVAL | `linear.csr@1` | INTERVAL | enclosed | Both |
| Q | `linear.csr@1` | Q | exact | Both |
| Z | `linear.csr@1` | Z | exact | Both |

## S22.banded.transpose.v1

[S22](../../specialists/S22.md) · registry default exact · available

swap lower/upper bands

**Inputs in order**  `linear.banded@1`

**Nominal output**  `linear.banded@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `linear.banded@1` | INTERVAL | enclosed | Both |
| Q | `linear.banded@1` | Q | exact | Both |
| Z | `linear.banded@1` | Z | exact | Both |
