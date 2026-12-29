# jet.build

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S79.jet.build.v1

[S79](../../specialists/S79.md) · registry default exact · available

Construct a dense Taylor jet from graded rational coefficients.

**Inputs in order**  `vector.number@1`

**Nominal output**  `algebra.jet@1`

**Attributes**  Required `dimensions` (U64), `order` (U64). Set a positive dimension count and nonnegative total order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `algebra.jet@1` | Q | exact | Both |
