# function.sum

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S15.cp.sum.v1

[S15](../../specialists/S15.md) · registry default exact · available

all indices -> sum_r product_i sum_x a\[r,i\](x)

**Inputs in order**  `function.cp@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed |
| Q | `scalar.rational@1` | Q | exact |
| Z | `scalar.bigint@1` | Z | exact |

## S16.grouped.sum.v1

[S16](../../specialists/S16.md) · registry default exact · available

product over groups (sum local coefficients)^m

**Inputs in order**  `function.grouped_product@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed |
| NAT | `scalar.natural@1` | NAT | exact |
| Q | `scalar.rational@1` | Q | exact |
| Z | `scalar.bigint@1` | Z | exact |

## S18.tt.sum.v1

[S18](../../specialists/S18.md) · registry default exact · available

product of local matrix sums

**Inputs in order**  `function.tt@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed |
| NAT | `scalar.natural@1` | NAT | exact |
| Q | `scalar.rational@1` | Q | exact |
| Z | `scalar.bigint@1` | Z | exact |

## S24.walsh.sum.v1

[S24](../../specialists/S24.md) · registry default exact · available

2^n\*c_empty

**Inputs in order**  `function.walsh@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed |
| Q | `scalar.rational@1` | Q | exact |
| Z | `scalar.bigint@1` | Z | exact |

## S33.factor_graph.sum.v1

[S33](../../specialists/S33.md) · registry default exact · available

eliminate all variables (semiring)

**Inputs in order**  `factor.graph@1`

**Nominal output**  `scalar.natural@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed |
| MINPLUS | `scalar.minplus@1` | MINPLUS | exact |
| NAT | `scalar.natural@1` | NAT | exact |
| Q | `scalar.rational@1` | Q | exact |

## S48.field.sum.v1

[S48](../../specialists/S48.md) · registry default exact · available

Sum over all axes and return a scalar.

**Inputs in order**  `field.separable_discrete@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed |
| Q | `scalar.rational@1` | Q | exact |

## S60.add.sum.v1

[S60](../../specialists/S60.md) · registry default exact · available

Sum over all Boolean assignments, counting skipped variables.

**Inputs in order**  `function.add@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| Q | `scalar.rational@1` | Q | exact |
| Z | `scalar.bigint@1` | Z | exact |

## mesh.vector.sum.v1

Core vectors · registry default exact · available

Sum the entries of an explicitly stored numeric vector.

**Inputs in order**  `vector.number@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| Z | `scalar.bigint@1` | Z | exact |
