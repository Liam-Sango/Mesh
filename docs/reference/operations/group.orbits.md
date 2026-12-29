# group.orbits

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S63.group.orbits.v1

[S63](../../specialists/S63.md) · registry default exact · available

Average fixed-set counts over a checked permutation group. Require exact divisibility.

**Inputs in order**  `group.action@1`

**Nominal output**  `scalar.natural@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| NAT | `scalar.natural@1` | NAT | exact | Both |
