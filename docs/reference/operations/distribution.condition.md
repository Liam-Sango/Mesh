# distribution.condition

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S37.markov.condition.v1

[S37](../../specialists/S37.md) · registry default exact · available

Normalize on an event of positive mass. Preserve state order and length, with zeros outside the event.

**Inputs in order**  `distribution.markov@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `indices` (U64_LIST). Optional `steps` (U64). Use distinct state indices below the state count. The selected event must have proved positive probability. Omitting `steps` uses the initial distribution.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Q | `vector.number@1` | Q | exact | Both |
