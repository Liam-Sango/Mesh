# linear.rayleigh

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S03.rayleigh.v1

[S03](../../specialists/S03.md) · registry default enclosed · available

groups -> enclosure of sum m\*(v^T A v)/(v^T v)

**Inputs in order**  `legacy.linear_groups@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.interval@1` | INTERVAL | enclosed | Both |

## S47.grid.rayleigh.v1

[S47](../../specialists/S47.md) · registry default exact · available

product vector local contractions (general local dimension)

**Inputs in order**  `linear.grid_stencil@1`, `function.cp@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
