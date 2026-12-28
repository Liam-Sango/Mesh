# inference.condition

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S53.inference.condition.v1

[S53](../../specialists/S53.md) · registry default exact · available

Stream the reduction over cutset assignments.

**Inputs in order**  `inference.tree@1`

**Nominal output**  `scalar.natural@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact |
| MINPLUS | `scalar.minplus@1` | MINPLUS | exact |
| NAT | `scalar.natural@1` | NAT | exact |
| Q | `scalar.rational@1` | Q | exact |
