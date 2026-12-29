# distribution.normalize

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S15.cp.normalize.v1

[S15](../../specialists/S15.md) · registry default exact · available

Divide separated nonnegative weights by their positive total.

**Inputs in order**  `function.cp@1`

**Nominal output**  `function.cp@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `function.cp@1` | INTERVAL | enclosed | Both |
| Q | `function.cp@1` | Q | exact | Both |
| Z | `function.cp@1` | Q | exact | Both |

## S18.tt.normalize.v1

[S18](../../specialists/S18.md) · registry default exact · available

Divide tensor-train nonnegative weights by their positive total.

**Inputs in order**  `function.tt@1`

**Nominal output**  `function.tt@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `function.tt@1` | INTERVAL | enclosed | Both |
| NAT | `function.tt@1` | Q | exact | Both |
| Q | `function.tt@1` | Q | exact | Both |
| Z | `function.tt@1` | Q | exact | Both |

## S33.factor_graph.normalize.v1

[S33](../../specialists/S33.md) · registry default exact · available

Represent a factor graph with nonnegative weights divided by their positive total.

**Inputs in order**  `factor.graph@1`

**Nominal output**  `factor.graph@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `factor.graph@1` | INTERVAL | enclosed | Both |
| Q | `factor.graph@1` | Q | exact | Both |
