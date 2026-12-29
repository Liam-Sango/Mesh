# quadratic.optimality

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S88.quadratic.optimality.v1

[S88](../../specialists/S88.md) · registry default exact · available

Verify global optimality for the supplied variable count and return the objective.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `variables` (U64). Verify global optimality for the supplied variable count and return the objective.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
