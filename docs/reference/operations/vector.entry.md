# vector.entry

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## mesh.vector.entry.v1

Core vectors · registry default exact · available

Read the explicitly stored numeric vector entry at an index.

**Inputs in order**  `vector.number@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  Required `index` (U64). Use a zero-based stored position below the length of the vector.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Test |
| Q | `scalar.rational@1` | Q | exact | Test |
| Z | `scalar.bigint@1` | Z | exact | Both |
