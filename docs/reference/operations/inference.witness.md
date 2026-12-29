# inference.witness

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S53.inference.witness.v1

[S53](../../specialists/S53.md) · registry default exact · available

Recover one feasible or minimum-cost assignment.

**Inputs in order**  `inference.tree@1`

**Nominal output**  `vector.u64@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `vector.u64@1` | NAT | exact | Both |
| MINPLUS | `vector.u64@1` | NAT | exact | Both |
