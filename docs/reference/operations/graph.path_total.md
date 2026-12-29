# graph.path_total

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S35.dag.path_total.v1

[S35](../../specialists/S35.md) · registry default exact · available

For MeshDagInput sum path products with nonnegative weights and checked i64 arithmetic. At most 60 edges are admitted.

**Inputs in order**  `graph.dag@1`

**Nominal output**  `scalar.natural@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.natural@1` | NAT | exact | Both |

## S35.numeric_dag.path_total.v1

[S35](../../specialists/S35.md) · registry default exact · available

MeshNumericDagInput sums path weights in the selected semiring across the source and sink sets. A shared source and sink contributes the empty path.

**Inputs in order**  `graph.dag@1`

**Nominal output**  `scalar.natural@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |
| MINPLUS | `scalar.minplus@1` | MINPLUS | exact | Both |
| NAT | `scalar.natural@1` | NAT | exact | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
