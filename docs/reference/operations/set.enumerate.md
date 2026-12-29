# set.enumerate

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S58.zdd.enumerate.v1

[S58](../../specialists/S58.md) · registry default exact · available

Return a count followed by up to limit membership vectors in lexicographic order.

**Inputs in order**  `set.zdd@1`

**Nominal output**  `vector.u64@1`

**Attributes**  Required `limit` (U64). Read the number emitted first, followed by that many membership vectors in lexicographic order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `vector.u64@1` | NAT | exact | Both |
