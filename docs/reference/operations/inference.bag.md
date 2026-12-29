# inference.bag

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S51.inference.bag.v1

[S51](../../specialists/S51.md) · registry default exact · available

Read width, maximum product, bag and separator products, and separator positions.

**Inputs in order**  `inference.tree@1`

**Nominal output**  `vector.u64@1`

**Attributes**  Required `bag` (U64). Use the zero-based bag index. Bag zero is the root.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `vector.u64@1` | NAT | exact | Both |
| MINPLUS | `vector.u64@1` | NAT | exact | Both |
| NAT | `vector.u64@1` | NAT | exact | Both |
| Q | `vector.u64@1` | NAT | exact | Both |
