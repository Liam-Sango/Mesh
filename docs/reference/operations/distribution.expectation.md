# distribution.expectation

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S15.cp.expectation.v1

[S15](../../specialists/S15.md) · registry default exact · available

Contract weights with the observable and divide by positive total weight.

**Inputs in order**  `function.cp@1`, `function.cp@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
| Z, Z | `scalar.rational@1` | Q | exact | Both |

## S18.tt.expectation.v1

[S18](../../specialists/S18.md) · registry default exact · available

Contract tensor-train weights with the observable and divide by positive total weight.

**Inputs in order**  `function.tt@1`, `function.tt@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| NAT, NAT | `scalar.rational@1` | Q | exact | Both |
| NAT, Z | `scalar.rational@1` | Q | exact | Both |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
| Z, NAT | `scalar.rational@1` | Q | exact | Both |
| Z, Z | `scalar.rational@1` | Q | exact | Both |

## S23.boolean.expectation.v1

[S23](../../specialists/S23.md) · registry default exact · available

independent Bernoulli probabilities -> sum c_S product p_i

**Inputs in order**  `polynomial.boolean_sparse@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `numerators` (U64_LIST), `denominators` (U64_LIST). One probability per input axis in order. Each denominator is positive and each numerator is at most its denominator. The probabilities are independent.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.rational@1` | Q | exact | Both |

## S29.layered.expectation.v1

[S29](../../specialists/S29.md) · registry default exact · available

independent probabilities, apply monomial expectations

**Inputs in order**  `function.boolean_polynomial_vector@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `numerators` (U64_LIST), `denominators` (U64_LIST). One probability per input axis in order. Each denominator is positive and each numerator is at most its denominator. The probabilities are independent.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `vector.number@1` | Q | exact | Both |
| Z | `vector.number@1` | Q | exact | Benchmark |

## S33.factor_graph.expectation.v1

[S33](../../specialists/S33.md) · registry default exact · available

Eliminate the product of the weights and observable, then divide by positive total weight.

**Inputs in order**  `factor.graph@1`, `factor.graph@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q, Q | `scalar.rational@1` | Q | exact | Both |

## S37.markov.expectation.v1

[S37](../../specialists/S37.md) · registry default exact · available

evolved distribution dot reward

**Inputs in order**  `distribution.markov@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `steps` (U64), `numerators` (U64_LIST), `denominators` (U64_LIST). Optional `negative` (U64_LIST). Supply one reward magnitude fraction per state with positive denominator. Optional signs are one 0 or 1 per state, with 1 meaning negative. Zero steps use the initial distribution.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
