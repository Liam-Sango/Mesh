# calculus.hvp

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S86.expression.hvp.v1

[S86](../../specialists/S86.md) · registry default exact · available

Apply the Hessian of a scalar expression to the supplied direction.

**Inputs in order**  `expression.dag@1`, `vector.number@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q, Q | `vector.number@1` | Q | exact | Both |
