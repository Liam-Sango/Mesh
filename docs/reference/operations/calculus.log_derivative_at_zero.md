# calculus.log_derivative_at_zero

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S07.sensitivity.v1

[S07](../../specialists/S07.md) · registry default enclosed · available

group model -> enclosure of sum m\*slope/base

**Inputs in order**  `legacy.calculus_groups@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.interval@1` | INTERVAL | enclosed | Both |
