# linear.elimination_pattern

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S66.pattern.analyze.v1

[S66](../../specialists/S66.md) · registry default exact · available

Construct a symbolic factor pattern in the supplied elimination order.

**Inputs in order**  `linear.csr@1`

**Nominal output**  `linear.pattern@1`

**Attributes**  Required `order` (U64_LIST). Optional `width` (U64). Supply the vertex permutation in elimination order and optionally cap the later-neighbour count.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `linear.pattern@1` | Z | exact | Both |
