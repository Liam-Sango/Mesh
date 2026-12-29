# graph.shortest_path

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S35.dag.shortest_path.v1

[S35](../../specialists/S35.md) · registry default exact · available

For MeshDagInput return a signed i64 distance and a vertex path. Equal distances keep the first predecessor.

**Inputs in order**  `graph.dag@1`

**Nominal output**  `tuple@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `tuple@1` | Z | exact | Both |

## S35.numeric_dag.shortest_path.v1

[S35](../../specialists/S35.md) · registry default exact · available

MeshNumericDagInput requires min-plus weights. Return the minimum distance and a vertex path, choosing the lowest numbered sink on a tie.

**Inputs in order**  `graph.dag@1`

**Nominal output**  `tuple@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MINPLUS | `tuple@1` | Z | exact | Both |
