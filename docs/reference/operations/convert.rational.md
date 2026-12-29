# convert.rational

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S08.rational.bigint.v1

[S08](../../specialists/S08.md) · registry default exact · available

Embed an exact integral scalar in the rationals with denominator one.

**Inputs in order**  `scalar.bigint@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z | `scalar.rational@1` | Q | exact | Both |

## S08.rational.i64.v1

[S08](../../specialists/S08.md) · registry default exact · available

Embed an exact integral scalar in the rationals with denominator one.

**Inputs in order**  `scalar.i64@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z | `scalar.rational@1` | Q | exact | Both |

## S08.rational.natural.v1

[S08](../../specialists/S08.md) · registry default exact · available

Embed an exact integral scalar in the rationals with denominator one.

**Inputs in order**  `scalar.natural@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| NAT | `scalar.rational@1` | Q | exact | Both |
