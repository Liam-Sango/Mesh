# map.image_count

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S09.unary.image_count.v1

[S09](../../specialists/S09.md) · registry default exact · available

2^(number of nonconstant tables)

**Inputs in order**  `bool.unary_product@1`

**Nominal output**  `count.dyadic_sparse@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `count.dyadic_sparse@1` | Z | exact | Both |

## S10.affine.image_count.v1

[S10](../../specialists/S10.md) · registry default exact · available

2^rank(A)

**Inputs in order**  `bool.affine@1`

**Nominal output**  `count.dyadic_sparse@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `count.dyadic_sparse@1` | Z | exact | Both |
