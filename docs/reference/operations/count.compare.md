# count.compare

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S08.compare.sparse.v1

[S08](../../specialists/S08.md) · registry default exact · available

exact comparison via bounded materialization or disjoint-leading-bit certificate; otherwise refuse

**Inputs in order**  `count.dyadic_sparse@1`, `count.dyadic_sparse@1`

**Nominal output**  `scalar.i64@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z, Z | `scalar.i64@1` | Z | exact | Both |

## S08.compare.legacy.v1

[S08](../../specialists/S08.md) · registry default exact · available

exact comparison via bounded materialization or disjoint-leading-bit certificate; otherwise refuse

**Inputs in order**  `count.dyadic_sparse@1`, `count.dyadic_sparse@1`

**Nominal output**  `scalar.i64@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z, Z | `scalar.i64@1` | Z | exact | Both |

## S08.compare.left.v1

[S08](../../specialists/S08.md) · registry default exact · available

exact comparison via bounded materialization or disjoint-leading-bit certificate; otherwise refuse

**Inputs in order**  `count.dyadic_sparse@1`, `count.dyadic_sparse@1`

**Nominal output**  `scalar.i64@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z, Z | `scalar.i64@1` | Z | exact | Both |

## S08.compare.right.v1

[S08](../../specialists/S08.md) · registry default exact · available

exact comparison via bounded materialization or disjoint-leading-bit certificate; otherwise refuse

**Inputs in order**  `count.dyadic_sparse@1`, `count.dyadic_sparse@1`

**Nominal output**  `scalar.i64@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z, Z | `scalar.i64@1` | Z | exact | Both |
