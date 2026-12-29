# convert.interval

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S08.interval.bigint.v1

[S08](../../specialists/S08.md) · registry default enclosed · available

Enclose an exact scalar in finite binary64 with outward bounds.

**Inputs in order**  `scalar.bigint@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z | `scalar.interval@1` | INTERVAL | enclosed | Both |

## S08.interval.i64.v1

[S08](../../specialists/S08.md) · registry default enclosed · available

Enclose an exact scalar in finite binary64 with outward bounds.

**Inputs in order**  `scalar.i64@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z | `scalar.interval@1` | INTERVAL | enclosed | Both |

## S08.interval.rational.v1

[S08](../../specialists/S08.md) · registry default enclosed · available

Enclose an exact scalar in finite binary64 with outward bounds.

**Inputs in order**  `scalar.rational@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.interval@1` | INTERVAL | enclosed | Both |

## S08.interval.natural.v1

[S08](../../specialists/S08.md) · registry default enclosed · available

Enclose an exact scalar in finite binary64 with outward bounds.

**Inputs in order**  `scalar.natural@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| NAT | `scalar.interval@1` | INTERVAL | enclosed | Both |
