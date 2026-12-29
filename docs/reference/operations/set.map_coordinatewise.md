# set.map_coordinatewise

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S13.product.map.v1

[S13](../../specialists/S13.md) · registry default exact · available

apply a local map and deduplicate each image

**Inputs in order**  `set.product@1`

**Nominal output**  `set.product@1`

**Attributes**  Required `images` (U64_LIST). One image per stored set element, in factor order and stored element order. Each image must be below the arity of its axis.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `set.product@1` | BOOL | exact | Both |
