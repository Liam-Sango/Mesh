# graph.scc

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S36.csr.scc.v1

[S36](../../specialists/S36.md) · registry default exact · available

strongly connected components

**Inputs in order**  `graph.csr@1`

**Nominal output**  `vector.u64@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `vector.u64@1` | NAT | exact | Both |
