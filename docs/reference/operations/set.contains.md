# set.contains

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S13.product.contains.v1

[S13](../../specialists/S13.md) · registry default exact · available

coordinate membership

**Inputs in order**  `set.product@1`

**Nominal output**  `scalar.bool@1`

**Attributes**  Required `point` (U64_LIST). One zero-based coordinate per product axis in order, each below its arity.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact |
