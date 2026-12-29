# count.materialize

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S08.materialize.sparse.v1

[S08](../../specialists/S08.md) · registry default exact · available

explicit signed bigint under bit/output cap

**Inputs in order**  `count.dyadic_sparse@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z | `scalar.bigint@1` | Z | exact | Both |

## S08.materialize.legacy.v1

[S08](../../specialists/S08.md) · registry default exact · available

explicit signed bigint under bit/output cap

**Inputs in order**  `count.dyadic_sparse@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z | `scalar.bigint@1` | Z | exact | Both |
