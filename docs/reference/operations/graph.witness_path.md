# graph.witness_path

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S36.csr.witness_path.v1

[S36](../../specialists/S36.md) · registry default exact · available

BFS predecessor chain to target

**Inputs in order**  `graph.csr@1`

**Nominal output**  `vector.u64@1`

**Attributes**  Required `source` (U64), `target` (U64). Use zero-based vertex indices below the vertex count.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `vector.u64@1` | NAT | exact | Both |
