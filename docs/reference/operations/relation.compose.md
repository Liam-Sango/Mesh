# relation.compose

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S14.relation.compose.v1

[S14](../../specialists/S14.md) · registry default exact · available

semiring matrix multiply

**Inputs in order**  `relation.chain@1`, `relation.chain@1`

**Nominal output**  `relation.chain@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL, BOOL | `relation.chain@1` | BOOL | exact | Both |
| MINPLUS, MINPLUS | `relation.chain@1` | MINPLUS | exact | Both |
| NAT, NAT | `relation.chain@1` | NAT | exact | Both |
| Q, Q | `relation.chain@1` | Q | exact | Both |
