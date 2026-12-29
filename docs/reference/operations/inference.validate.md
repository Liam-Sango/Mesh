# inference.validate

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S51.inference.validate.v1

[S51](../../specialists/S51.md) · registry default exact · available

Check coverage, ownership and connected variable occurrences.

**Inputs in order**  `inference.input@1`

**Nominal output**  `inference.tree@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `inference.tree@1` | BOOL | exact | Both |
| MINPLUS | `inference.tree@1` | MINPLUS | exact | Both |
| NAT | `inference.tree@1` | NAT | exact | Both |
| Q | `inference.tree@1` | Q | exact | Both |
