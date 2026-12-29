# linear.schur_solve

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S72.schur.solve.v1

[S72](../../specialists/S72.md) · registry default exact · available

Solve for the boundary or reconstruct the selected zero-based interior block.

**Inputs in order**  `linear.schur@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  Optional `block` (U64). Omit block for the boundary or select one interior by zero-based index.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `vector.number@1` | Q | exact | Both |
