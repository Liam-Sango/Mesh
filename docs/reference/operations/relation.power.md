# relation.power

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S14.relation.power.v1

[S14](../../specialists/S14.md) · registry default exact · available

binary exponentiation for square relation

**Inputs in order**  `relation.chain@1`

**Nominal output**  `relation.chain@1`

**Attributes**  Required `power` (U64). The relation must be square with matching row and column labels. Zero requests its semiring identity.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `relation.chain@1` | BOOL | exact | Both |
| MINPLUS | `relation.chain@1` | MINPLUS | exact | Both |
| NAT | `relation.chain@1` | NAT | exact | Both |
| Q | `relation.chain@1` | Q | exact | Both |
