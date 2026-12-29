# function.evaluate

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S15.cp.evaluate.v1

[S15](../../specialists/S15.md) · registry default exact · available

index tuple -> f(x)

**Inputs in order**  `function.cp@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  Required `indices` (U64_LIST). One zero-based coordinate per axis in declared order, each below its arity.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.bigint@1` | Z | exact | Both |

## S18.tt.evaluate.v1

[S18](../../specialists/S18.md) · registry default exact · available

selected matrix-chain product

**Inputs in order**  `function.tt@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  Required `indices` (U64_LIST). One zero-based coordinate per axis in declared order, each below its arity.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| NAT | `scalar.natural@1` | NAT | exact | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.bigint@1` | Z | exact | Both |

## S23.boolean.evaluate.v1

[S23](../../specialists/S23.md) · registry default exact · available

Boolean point

**Inputs in order**  `polynomial.boolean_sparse@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  Required `indices` (U64_LIST). One 0 or 1 per Boolean axis in declared order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `scalar.gf2@1` | GF2 | exact | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.bigint@1` | Z | exact | Both |

## S24.walsh.evaluate.v1

[S24](../../specialists/S24.md) · registry default exact · available

signed sum

**Inputs in order**  `function.walsh@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  Required `indices` (U64_LIST). One 0 or 1 per Boolean axis in declared order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.bigint@1` | Z | exact | Both |

## S26.cp.evaluate.v1

[S26](../../specialists/S26.md) · registry default exact · available

Supply a point in axis order. Q functions accept Q, Z or NAT coordinates. Interval functions require interval coordinates.

**Inputs in order**  `function.continuous_cp@1`, `vector.number@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q, Q | `scalar.rational@1` | Q | exact | Both |

## S27.response.evaluate.v1

[S27](../../specialists/S27.md) · registry default exact · available

Evaluate the response or sensitivity at a sign configuration and return a vector.

**Inputs in order**  `system.rank1_response@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `configuration` (U64_LIST). One bit per rank-one parameter in input order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Q | `vector.number@1` | Q | exact | Both |

## S27.observation.evaluate.v1

[S27](../../specialists/S27.md) · registry default exact · available

Evaluate the observable at the selected configuration and return a scalar in the observable domain.

**Inputs in order**  `function.rank1_observable@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `configuration` (U64_LIST). One bit per rank-one parameter in input order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q | `scalar.rational@1` | Q | exact | Both |

## S29.layered.evaluate.v1

[S29](../../specialists/S29.md) · registry default exact · available

config -> response vector

**Inputs in order**  `function.boolean_polynomial_vector@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `indices` (U64_LIST). One 0 or 1 per Boolean axis in declared order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `vector.number@1` | Q | exact | Both |
| Z | `vector.number@1` | Z | exact | Both |

## S32.robdd.evaluate.v1

[S32](../../specialists/S32.md) · registry default exact · available

Follow the supplied Boolean assignment through the ordered decision diagram.

**Inputs in order**  `bool.robdd@1`

**Nominal output**  `scalar.bool@1`

**Attributes**  Required `input` (U64_LIST). Supply one 0 or 1 per input axis in declared order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |

## S33.factor_graph.evaluate.v1

[S33](../../specialists/S33.md) · registry default exact · available

Multiply the local factor entries at the supplied assignment in the declared semiring.

**Inputs in order**  `factor.graph@1`

**Nominal output**  `scalar.natural@1`

**Attributes**  Required `input` (U64_LIST). One zero-based coordinate per factor-graph axis in order, below the axis arity.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| NAT | `scalar.natural@1` | NAT | exact | Both |
| Q | `scalar.rational@1` | Q | exact | Both |

## S34.tropical.evaluate.v1

[S34](../../specialists/S34.md) · registry default exact · available

minimum over terms

**Inputs in order**  `function.cp_tropical@1`

**Nominal output**  `scalar.minplus@1`

**Attributes**  Required `indices` (U64_LIST). One zero-based coordinate per axis in declared order, each below its arity.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MINPLUS | `scalar.minplus@1` | MINPLUS | exact | Both |

## S42.piecewise.evaluate.q.v1

[S42](../../specialists/S42.md) · registry default exact · available

locate interval and evaluate local polynomial

**Inputs in order**  `field.piecewise_polynomial@1`, `scalar.rational@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact | Both |

## S42.piecewise.evaluate.interval.v1

[S42](../../specialists/S42.md) · registry default enclosed · available

locate interval and evaluate local polynomial

**Inputs in order**  `field.piecewise_polynomial@1`, `scalar.interval@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |

## S48.field.eval.v1

[S48](../../specialists/S48.md) · registry default exact · available

sample selected point

**Inputs in order**  `field.separable_discrete@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `indices` (U64_LIST). One zero-based coordinate per axis in declared order, each below its arity.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q | `scalar.rational@1` | Q | exact | Both |

## S60.add.evaluate.v1

[S60](../../specialists/S60.md) · registry default exact · available

Read one exact leaf by following the supplied assignment.

**Inputs in order**  `function.add@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `input` (U64_LIST). Supply one 0 or 1 per input axis in declared order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.bigint@1` | Z | exact | Both |
