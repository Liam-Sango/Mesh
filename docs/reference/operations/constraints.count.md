# constraints.count

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S11.constraints.count.v1

[S11](../../specialists/S11.md) · registry default exact · available

rank and consistency -> count

**Inputs in order**  `bool.constraints@1`

**Nominal output**  `count.dyadic_sparse@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `count.dyadic_sparse@1` | Z | exact | Both |

## S32.robdd.count.v1

[S32](../../specialists/S32.md) · registry default exact · available

account for skipped variable levels via powers of 2

**Inputs in order**  `bool.robdd@1`

**Nominal output**  `scalar.natural@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.natural@1` | NAT | exact | Both |
