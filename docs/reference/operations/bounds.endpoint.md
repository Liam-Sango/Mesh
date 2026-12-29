# bounds.endpoint

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S43.box.endpoint.v1

[S43](../../specialists/S43.md) · registry default exact · available

Return the selected lower or upper endpoint on the requested box axis.

**Inputs in order**  `bounds.box@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `axis` (U64), `upper` (BOOL). Use a zero-based coordinate position. False selects the lower endpoint and true the upper endpoint.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
