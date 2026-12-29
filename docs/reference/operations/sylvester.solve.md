# sylvester.solve

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S73.sylvester.solve.v1

[S73](../../specialists/S73.md) · registry default exact · available

Solve using the left and right spectra and return row-major X.

**Inputs in order**  `linear.spectrum@1`, `linear.spectrum@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q, Q | `vector.number@1` | Q | exact | Both |
