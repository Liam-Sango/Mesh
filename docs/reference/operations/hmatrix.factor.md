# hmatrix.factor

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S82.hmatrix.factor.v1

[S82](../../specialists/S82.md) · registry default exact · available

Build a leaf from two row-major factors with the supplied column count.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `linear.hmatrix@1`

**Attributes**  Required `rank` (U64). Build a leaf from two row-major factors with the supplied column count.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `linear.hmatrix@1` | Q | exact | Both |
