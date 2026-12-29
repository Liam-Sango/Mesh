# function.marginal

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S33.factor_graph.marginal.v1

[S33](../../specialists/S33.md) · registry default exact · available

retain requested scope

**Inputs in order**  `factor.graph@1`

**Nominal output**  `factor.graph@1`

**Attributes**  No attributes. The elimination order supplied at import determines the scope. The one-factor result keeps unlisted axes in their original order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `factor.graph@1` | INTERVAL | enclosed | Both |
| NAT | `factor.graph@1` | NAT | exact | Both |
| Q | `factor.graph@1` | Q | exact | Both |
