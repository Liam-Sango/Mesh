# relation.endpoint

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S14.relation.endpoint.v1

[S14](../../specialists/S14.md) · registry default exact · available

Return the scalar entry at row and col, or retain the relation when neither is supplied.

**Inputs in order**  `relation.chain@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  Supply together `row` (U64), `col` (U64). An empty attribute list is also accepted. Use zero-based row and column positions for one entry. Without attributes the call returns a retained relation.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |
| MINPLUS | `scalar.minplus@1` | MINPLUS | exact | Both |
| NAT | `scalar.natural@1` | NAT | exact | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
