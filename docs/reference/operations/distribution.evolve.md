# distribution.evolve

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S37.markov.evolve.v1

[S37](../../specialists/S37.md) · registry default exact · available

pi times P raised to the requested number of steps (matrix power, not transpose)

**Inputs in order**  `distribution.markov@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `steps` (U64). Number of transition steps. Zero uses the initial distribution.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Q | `vector.number@1` | Q | exact | Both |
