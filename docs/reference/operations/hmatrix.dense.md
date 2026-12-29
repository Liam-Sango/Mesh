# hmatrix.dense

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S82.hmatrix.dense.v1

[S82](../../specialists/S82.md) · registry default exact · available

Build a dense leaf with the supplied column count.

**Inputs in order**  `vector.number@1`

**Nominal output**  `linear.hmatrix@1`

**Attributes**  Required `cols` (U64). Build a dense leaf with the supplied column count.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `linear.hmatrix@1` | Q | exact | Both |
