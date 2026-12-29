# calculus.sensitivity

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S27.sensitivity.v1

[S27](../../specialists/S27.md) · registry default exact · available

derivative wrt a_i in compact form

**Inputs in order**  `system.rank1_response@1`

**Nominal output**  `system.rank1_response@1`

**Attributes**  Required `axis` (U64). Select a zero-based parameter position in a first-order response family.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `system.rank1_response@1` | INTERVAL | enclosed | Both |
| Q | `system.rank1_response@1` | Q | exact | Both |
