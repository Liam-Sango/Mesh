# linear.cg

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S69.cg.solve.v1

[S69](../../specialists/S69.md) · registry default exact · available

Run bounded preconditioned CG and certify the infinity error from the recomputed residual and dominance margin.

**Inputs in order**  `linear.csr@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `iterations` (U64), `jacobi` (U64). Optional `bits` (U64). Choose 1 to n iterations. Set jacobi to 0 for identity or 1 for diagonal scaling. Positive bits limits rational widths during iteration and defaults to 64.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `vector.number@1` | Q | exact | Both |
