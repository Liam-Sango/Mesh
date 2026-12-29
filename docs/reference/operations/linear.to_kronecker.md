# linear.to_kronecker

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## B11.grid.kronecker.v1

[S47](../../specialists/S47.md) · registry default exact · available

construct sum-of-products description without dense grid

**Inputs in order**  `linear.grid_stencil@1`

**Nominal output**  `linear.kronecker_sum@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `linear.kronecker_sum@1` | INTERVAL | enclosed | Both |
| Q | `linear.kronecker_sum@1` | Q | exact | Both |
