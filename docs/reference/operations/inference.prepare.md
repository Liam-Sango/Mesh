# inference.prepare

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S52.inference.prepare.v1

[S52](../../specialists/S52.md) · registry default exact · available

Cache both directions and unnormalized bag weights.

**Inputs in order**  `inference.tree@1`

**Nominal output**  `inference.messages@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `inference.messages@1` | BOOL | exact | Both |
| MINPLUS | `inference.messages@1` | MINPLUS | exact | Both |
| NAT | `inference.messages@1` | NAT | exact | Both |
| Q | `inference.messages@1` | Q | exact | Both |
