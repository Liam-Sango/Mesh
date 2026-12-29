# linear.gmres

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S70.gmres.solve.v1

[S70](../../specialists/S70.md) · registry default exact · available

Run restarted GMRES and verify the proposal using the supplied approximate inverse.

**Inputs in order**  `linear.inverse@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `restart` (U64), `cycles` (U64), `reorthogonalize` (U64). Optional `bits` (U64). Set restart from 1 to n, cycles positive and reorthogonalize to 0 or 1 for one or two passes. Positive bits limits iteration widths and defaults to 64.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `vector.number@1` | Q | exact | Both |
