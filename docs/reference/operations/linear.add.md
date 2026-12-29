# linear.add

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S20.low_rank.add.v1

[S20](../../specialists/S20.md) · registry default exact · available

concatenate factors

**Inputs in order**  `linear.low_rank@1`, `linear.low_rank@1`

**Nominal output**  `linear.low_rank@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `linear.low_rank@1` | INTERVAL | enclosed | Both |
| Q, Q | `linear.low_rank@1` | Q | exact | Both |
| Z, Z | `linear.low_rank@1` | Z | exact | Both |

## S21.csr.add.v1

[S21](../../specialists/S21.md) · registry default exact · available

row merge

**Inputs in order**  `linear.csr@1`, `linear.csr@1`

**Nominal output**  `linear.csr@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2 | `linear.csr@1` | GF2 | exact | Both |
| INTERVAL, INTERVAL | `linear.csr@1` | INTERVAL | enclosed | Both |
| Q, Q | `linear.csr@1` | Q | exact | Both |
| Z, Z | `linear.csr@1` | Z | exact | Both |
