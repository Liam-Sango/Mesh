# convert.polynomial_boolean

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## B08.walsh.boolean.v1

[S24](../../specialists/S24.md) · registry default exact · available

Expand Z or Q Walsh characters in the sparse Boolean monomial basis.

**Inputs in order**  `function.walsh@1`

**Nominal output**  `polynomial.boolean_sparse@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `polynomial.boolean_sparse@1` | Q | exact | Both |
| Z | `polynomial.boolean_sparse@1` | Z | exact | Both |
