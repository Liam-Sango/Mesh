# set.contains

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S13.product.contains.v1

[S13](../../specialists/S13.md) · registry default exact · available

coordinate membership

**Inputs in order**  `set.product@1`

**Nominal output**  `scalar.bool@1`

**Attributes**  Required `point` (U64_LIST). One zero-based coordinate per product axis in order, each below its arity.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |

## S58.zdd.contains.v1

[S58](../../specialists/S58.md) · registry default exact · available

Test membership of one subset given by its characteristic vector.

**Inputs in order**  `set.zdd@1`

**Nominal output**  `scalar.bool@1`

**Attributes**  Required `input` (U64_LIST). Supply one 0 or 1 per input axis in declared order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |
