# convert.walsh

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## B07.boolean.walsh.v1

[S23](../../specialists/S23.md) · registry default exact · available

Expand Z or Q Boolean monomials in the Walsh basis with Q coefficients.

**Inputs in order**  `polynomial.boolean_sparse@1`

**Nominal output**  `function.walsh@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `function.walsh@1` | Q | exact | Both |
| Z | `function.walsh@1` | Q | exact | Both |
