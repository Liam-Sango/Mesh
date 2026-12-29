# stats.summarize

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S39.stats.summarize.v1

[S39](../../specialists/S39.md) · registry default exact · available

Retain the summary already accumulated during import.

**Inputs in order**  `stats.weighted_summary@1`

**Nominal output**  `stats.weighted_summary@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `stats.weighted_summary@1` | INTERVAL | enclosed | Both |
| Q | `stats.weighted_summary@1` | Q | exact | Both |
| Z | `stats.weighted_summary@1` | Z | exact | Both |
