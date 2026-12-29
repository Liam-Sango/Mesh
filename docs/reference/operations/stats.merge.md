# stats.merge

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S39.stats.merge.v1

[S39](../../specialists/S39.md) · registry default exact · available

add summaries

**Inputs in order**  `stats.weighted_summary@1`, `stats.weighted_summary@1`

**Nominal output**  `stats.weighted_summary@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `stats.weighted_summary@1` | INTERVAL | enclosed | Both |
| Q, Q | `stats.weighted_summary@1` | Q | exact | Both |
| Z, Z | `stats.weighted_summary@1` | Z | exact | Both |
