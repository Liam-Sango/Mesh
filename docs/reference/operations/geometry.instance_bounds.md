# geometry.instance_bounds

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S44.affine3.instance_bounds.v1

[S44](../../specialists/S44.md) · registry default exact · available

Return one enclosing box spanning all transformed instance groups.

**Inputs in order**  `geometry.affine3_instances@1`

**Nominal output**  `bounds.box@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `bounds.box@1` | INTERVAL | enclosed | Both |
| Q | `bounds.box@1` | Q | exact | Both |
