# calculus.partial

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S23.boolean.partial.v1

[S23](../../specialists/S23.md) · registry default exact · available

derivative of canonical continuous multilinear extension (not Boolean finite derivative)

**Inputs in order**  `polynomial.boolean_sparse@1`

**Nominal output**  `polynomial.boolean_sparse@1`

**Attributes**  Required `axis` (U64). Select an existing axis ID.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| GF2 | `polynomial.boolean_sparse@1` | GF2 | exact |
| Q | `polynomial.boolean_sparse@1` | Q | exact |
| Z | `polynomial.boolean_sparse@1` | Z | exact |

## S25.poly.derivative.v1

[S25](../../specialists/S25.md) · registry default exact · available

d/dx

**Inputs in order**  `polynomial.univariate@1`

**Nominal output**  `polynomial.univariate@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| INTERVAL | `polynomial.univariate@1` | INTERVAL | enclosed |
| Q | `polynomial.univariate@1` | Q | exact |

## S26.cp.derivative.v1

[S26](../../specialists/S26.md) · registry default exact · available

differentiate one local factor

**Inputs in order**  `function.continuous_cp@1`

**Nominal output**  `function.continuous_cp@1`

**Attributes**  Required `axis` (U64). Select an existing axis ID.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| INTERVAL | `function.continuous_cp@1` | INTERVAL | enclosed |
| Q | `function.continuous_cp@1` | Q | exact |

## S42.piecewise.partial.v1

[S42](../../specialists/S42.md) · registry default exact · available

derivative within cells (not distributional derivative at breaks)

**Inputs in order**  `field.piecewise_polynomial@1`

**Nominal output**  `field.piecewise_polynomial@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| INTERVAL | `field.piecewise_polynomial@1` | INTERVAL | enclosed |
| Q | `field.piecewise_polynomial@1` | Q | exact |
