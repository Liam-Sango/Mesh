# constraints.intersect

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S11.constraints.intersect.v1

[S11](../../specialists/S11.md) · registry default exact · available

stack rows and rhs

**Inputs in order**  `bool.constraints@1`, `bool.constraints@1`

**Nominal output**  `bool.constraints@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2 | `bool.constraints@1` | GF2 | exact | Both |
