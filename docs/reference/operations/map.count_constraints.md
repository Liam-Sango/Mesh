# map.count_constraints

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S12.control.count_constraints.v1

[S12](../../specialists/S12.md) · registry default exact · available

linear input/output constraints -> sum disjoint per-context solution counts

**Inputs in order**  `bool.control_xor@1`, `bool.constraints@1`, `bool.constraints@1`

**Nominal output**  `scalar.natural@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2, GF2 | `scalar.natural@1` | NAT | exact | Both |
