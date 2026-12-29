# series.reciprocal

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S77.series.reciprocal.v1

[S77](../../specialists/S77.md) · registry default exact · available

Invert a series with nonzero constant using Newton lifting.

**Inputs in order**  `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  Optional `bits` (U64). The optional positive bit limit defaults to 64 and bounds rational widths.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `vector.number@1` | Q | exact | Both |
