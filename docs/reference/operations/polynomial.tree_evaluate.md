# polynomial.tree_evaluate

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S76.tree.evaluate.v1

[S76](../../specialists/S76.md) · registry default exact · available

Propagate polynomial remainders to the leaves and return all values.

**Inputs in order**  `polynomial.tree@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  Optional `bits` (U64). The optional positive bit limit defaults to 64 and bounds rational widths.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `vector.number@1` | Q | exact | Both |
