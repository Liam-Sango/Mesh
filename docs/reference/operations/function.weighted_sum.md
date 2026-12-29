# function.weighted_sum

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S60.add.weighted_sum.v1

[S60](../../specialists/S60.md) · registry default exact · available

Sum pointwise products with a second diagram of weights.

**Inputs in order**  `function.add@1`, `function.add@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
| Z, Z | `scalar.bigint@1` | Z | exact | Both |
