# network.resistance

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S75.network.resistance.v1

[S75](../../specialists/S75.md) · registry default exact · available

Return the effective resistance for a unit injection at source and withdrawal at sink.

**Inputs in order**  `linear.laplacian@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `source` (U64), `sink` (U64). Choose two zero-based vertices. Equal endpoints give zero.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.rational@1` | Q | exact | Both |
