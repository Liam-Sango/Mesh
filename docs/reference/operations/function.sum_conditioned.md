# function.sum_conditioned

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S15.cp.sum_conditioned.v1

[S15](../../specialists/S15.md) · registry default exact · available

Sum a separated function after fixing the designated axes.

**Inputs in order**  `function.cp@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  Required `axes` (U64_LIST), `indices` (U64_LIST). Use equally long lists. Each axis ID must be present and distinct, and each coordinate is zero-based and below its arity. Both lists can be empty.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Z | `scalar.bigint@1` | Z | exact | Both |

## S18.tt.sum_conditioned.v1

[S18](../../specialists/S18.md) · registry default exact · available

Sum the tensor train with the given axes fixed, using selected core slices.

**Inputs in order**  `function.tt@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  Required `axes` (U64_LIST), `indices` (U64_LIST). Use equally long lists. Each axis ID must be present and distinct, and each coordinate is zero-based and below its arity. Both lists can be empty.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| NAT | `scalar.natural@1` | NAT | exact | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.bigint@1` | Z | exact | Both |
