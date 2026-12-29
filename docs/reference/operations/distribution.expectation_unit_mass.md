# distribution.expectation_unit_mass

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S15.cp.expectation_unit_mass.v1

[S15](../../specialists/S15.md) · registry default exact · available

Contract a separated observable with certified unit-mass Q weights or interval weights returned by normalization.

**Inputs in order**  `function.cp@1`, `function.cp@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
| Q, Z | `scalar.rational@1` | Q | exact | Benchmark |

## S18.tt.expectation_unit_mass.v1

[S18](../../specialists/S18.md) · registry default exact · available

Contract a tensor-train observable with certified unit-mass Q weights or interval weights returned by normalization.

**Inputs in order**  `function.tt@1`, `function.tt@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
| Q, Z | `scalar.rational@1` | Q | exact | Benchmark |

## S33.factor_graph.expectation_unit_mass.v1

[S33](../../specialists/S33.md) · registry default exact · available

Eliminate the product of the observable and certified unit-mass Q weights or interval weights returned by normalization.

**Inputs in order**  `factor.graph@1`, `factor.graph@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
