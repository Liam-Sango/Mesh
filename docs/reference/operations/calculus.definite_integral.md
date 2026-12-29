# calculus.definite_integral

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S25.poly.integral.v1

[S25](../../specialists/S25.md) · registry default exact · available

Evaluate the antiderivative difference exactly over Q or with outward interval bounds.

**Inputs in order**  `polynomial.univariate@1`, `scalar.rational@1`, `scalar.rational@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q, Q | `scalar.rational@1` | Q | exact | Both |
| Z, Q, Q | `scalar.rational@1` | Q | exact | Test |

## S25.poly.integral.interval.v1

[S25](../../specialists/S25.md) · registry default enclosed · available

Evaluate the antiderivative difference exactly over Q or with outward interval bounds.

**Inputs in order**  `polynomial.univariate@1`, `scalar.interval@1`, `scalar.interval@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |

## S42.piecewise.integral.q.v1

[S42](../../specialists/S42.md) · registry default exact · available

split at breakpoints, integrate intersected cells

**Inputs in order**  `field.piecewise_polynomial@1`, `scalar.rational@1`, `scalar.rational@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q, Q | `scalar.rational@1` | Q | exact | Both |

## S42.piecewise.integral.interval.v1

[S42](../../specialists/S42.md) · registry default enclosed · available

split at breakpoints, integrate intersected cells

**Inputs in order**  `field.piecewise_polynomial@1`, `scalar.interval@1`, `scalar.interval@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
