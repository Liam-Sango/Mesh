# frontier.bdd

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S57.frontier.bdd.v1

[S57](../../specialists/S57.md) · registry default exact · available

Compile binary axes with implicit unit weights to a reduced ordered Boolean diagram.

**Inputs in order**  `frontier@1`

**Nominal output**  `bool.robdd@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `bool.robdd@1` | BOOL | exact | Both |
