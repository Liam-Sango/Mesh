# graph.reachability

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S35.dag.reachability.v1

[S35](../../specialists/S35.md) · registry default exact · available

MeshDagInput follows every stored edge, including edges with zero or negative weight.

**Inputs in order**  `graph.dag@1`

**Nominal output**  `scalar.bool@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |

## S35.numeric_dag.reachability.v1

[S35](../../specialists/S35.md) · registry default exact · available

MeshNumericDagInput follows edges whose weights differ from the semiring zero. Min-plus cost zero is present and positive infinity is absent.

**Inputs in order**  `graph.dag@1`

**Nominal output**  `scalar.bool@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |
| MINPLUS | `scalar.bool@1` | BOOL | exact | Both |
| NAT | `scalar.bool@1` | BOOL | exact | Both |
| Q | `scalar.bool@1` | BOOL | exact | Both |

## S36.csr.reachability.v1

[S36](../../specialists/S36.md) · registry default exact · available

Use breadth-first search to return a packed reachable bitset including the source.

**Inputs in order**  `graph.csr@1`

**Nominal output**  `vector.u64@1`

**Attributes**  Required `source` (U64). Use a zero-based vertex index below the vertex count.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `vector.u64@1` | NAT | exact | Both |
