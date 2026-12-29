# linear.apply

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S17.kronecker.apply.v1

[S17](../../specialists/S17.md) · registry default exact · available

on CP vector, local matvec per pair of terms

**Inputs in order**  `linear.kronecker_sum@1`, `function.cp@1`

**Nominal output**  `function.cp@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `function.cp@1` | INTERVAL | enclosed | Test |
| Q, Q | `function.cp@1` | Q | exact | Test |
| Z, Z | `function.cp@1` | Z | exact | Both |

## S19.mpo.apply.v1

[S19](../../specialists/S19.md) · registry default exact · available

MPO times TT -> TT by contracting local input axis, ranks multiply

**Inputs in order**  `linear.mpo@1`, `function.tt@1`

**Nominal output**  `function.tt@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `function.tt@1` | INTERVAL | enclosed | Test |
| Q, Q | `function.tt@1` | Q | exact | Test |
| Z, Z | `function.tt@1` | Z | exact | Both |

## S20.low_rank.apply.v1

[S20](../../specialists/S20.md) · registry default exact · available

U\*(V^T\*x)

**Inputs in order**  `linear.low_rank@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Q, Q | `vector.number@1` | Q | exact | Both |
| Z, Z | `vector.number@1` | Z | exact | Both |

## S21.csr.apply.v1

[S21](../../specialists/S21.md) · registry default exact · available

row dot products

**Inputs in order**  `linear.csr@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2 | `vector.number@1` | GF2 | exact | Both |
| INTERVAL, INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Q, Q | `vector.number@1` | Q | exact | Both |
| Z, Z | `vector.number@1` | Z | exact | Both |

## S22.banded.apply.v1

[S22](../../specialists/S22.md) · registry default exact · available

iterate stored bands

**Inputs in order**  `linear.banded@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Q, Q | `vector.number@1` | Q | exact | Both |
| Z, Z | `vector.number@1` | Z | exact | Both |

## S47.grid.cp.v1

[S47](../../specialists/S47.md) · registry default exact · available

apply to CP/TT via local stencil actions and sum terms

**Inputs in order**  `linear.grid_stencil@1`, `function.cp@1`

**Nominal output**  `function.cp@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `function.cp@1` | INTERVAL | enclosed | Both |
| Q, Q | `function.cp@1` | Q | exact | Both |

## S47.grid.tt.v1

[S47](../../specialists/S47.md) · registry default exact · available

apply to CP/TT via local stencil actions and sum terms

**Inputs in order**  `linear.grid_stencil@1`, `function.tt@1`

**Nominal output**  `function.tt@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `function.tt@1` | INTERVAL | enclosed | Both |
| Q, Q | `function.tt@1` | Q | exact | Both |
