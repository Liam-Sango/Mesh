# sylvester.prepare

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S73.sylvester.prepare.v1

[S73](../../specialists/S73.md) · registry default exact · available

Verify a square rational eigensystem of the supplied size.

**Inputs in order**  `vector.number@1`

**Nominal output**  `linear.spectrum@1`

**Attributes**  Required `size` (U64). Verify a square rational eigensystem of the supplied size.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `linear.spectrum@1` | Q | exact | Both |
