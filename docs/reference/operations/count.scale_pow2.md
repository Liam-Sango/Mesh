# count.scale_pow2

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S08.scale_pow2.sparse.v1

[S08](../../specialists/S08.md) · registry default exact · available

shift exponents, checked overflow

**Inputs in order**  `count.dyadic_sparse@1`

**Nominal output**  `count.dyadic_sparse@1`

**Attributes**  Required `exponent` (U64). Shift each dyadic exponent by this amount, subject to checked U64 addition.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z | `count.dyadic_sparse@1` | Z | exact | Both |

## S08.scale_pow2.legacy.v1

[S08](../../specialists/S08.md) · registry default exact · available

shift exponents, checked overflow

**Inputs in order**  `count.dyadic_sparse@1`

**Nominal output**  `count.dyadic_sparse@1`

**Attributes**  Required `exponent` (U64). Shift each dyadic exponent by this amount, subject to checked U64 addition.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z | `count.dyadic_sparse@1` | Z | exact | Both |
