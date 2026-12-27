# polynomial.evaluate

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S25.poly.evaluate.v1

[S25](../../specialists/S25.md) · registry default exact · available

Evaluate each sparse term by powering its argument.

**Inputs in order**  `polynomial.univariate@1`, `scalar.rational@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact |
| Z, Q | `scalar.rational@1` | Q | exact |

## S25.poly.evaluate.interval.v1

[S25](../../specialists/S25.md) · registry default enclosed · available

Evaluate each sparse term by powering its argument.

**Inputs in order**  `polynomial.univariate@1`, `scalar.interval@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed |

## S40.evaluate.v1

[S40](../../specialists/S40.md) · registry default exact · available

nested Newton evaluation

**Inputs in order**  `polynomial.newton@1`, `scalar.rational@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact |

## S40.evaluate.interval.v1

[S40](../../specialists/S40.md) · registry default enclosed · available

nested Newton evaluation

**Inputs in order**  `polynomial.newton@1`, `scalar.interval@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed |
