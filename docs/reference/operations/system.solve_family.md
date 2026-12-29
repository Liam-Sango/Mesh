# system.solve_family

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S27.solve.v1

[S27](../../specialists/S27.md) · registry default exact · available

Factor the symmetric base and solve for the forcing and update direction to construct a compact response.

**Inputs in order**  `system.rank1_family@1`

**Nominal output**  `system.rank1_response@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `system.rank1_response@1` | INTERVAL | enclosed | Test |
| Q | `system.rank1_response@1` | Q | exact | Both |

## S29.layered.solve.v1

[S29](../../specialists/S29.md) · registry default exact · available

propagate sparse Boolean-polynomial vector through d layers

**Inputs in order**  `system.nilpotent_family@1`

**Nominal output**  `function.boolean_polynomial_vector@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `function.boolean_polynomial_vector@1` | Q | exact | Test |
| Z | `function.boolean_polynomial_vector@1` | Z | exact | Both |
