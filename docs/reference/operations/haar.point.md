# haar.point

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S80.haar.point.v1

[S80](../../specialists/S80.md) · registry default exact · available

Return one sample by following its ancestors.

**Inputs in order**  `field.haar@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `index` (U64). Choose a zero-based sample index.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.rational@1` | Q | exact | Both |
