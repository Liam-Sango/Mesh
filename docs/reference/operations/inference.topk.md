# inference.topk

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S55.inference.topk.v1

[S55](../../specialists/S55.md) · registry default exact · available

List up to k feasible assignments by cost then lexicographic coordinates.

**Inputs in order**  `inference.tree@1`

**Nominal output**  `vector.u64@1`

**Attributes**  Required `k` (U64). Request a positive number of witnesses. Use a min-plus model with an empty cutset.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MINPLUS | `vector.u64@1` | NAT | exact | Both |
