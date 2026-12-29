# optimization.ridge_solve

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S50.ridge.v1

[S50](../../specialists/S50.md) · registry default exact · available

lambda>0: solve (lambda I+ (U^T U)\*(V^T V)) z=U^T y, return w=V z

**Inputs in order**  `linear.design_low_rank@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Q | `vector.number@1` | Q | exact | Both |
