# set.intersect

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S13.product.intersect.v1

[S13](../../specialists/S13.md) · registry default exact · available

per-axis intersection

**Inputs in order**  `set.product@1`, `set.product@1`

**Nominal output**  `set.product@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL, BOOL | `set.product@1` | BOOL | exact | Both |
