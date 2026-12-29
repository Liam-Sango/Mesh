# histogram.argmax

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S61.histogram.argmax.v1

[S61](../../specialists/S61.md) · registry default exact · available

Reconstruct a sorted assignment for the first maximum in histogram order.

**Inputs in order**  `histogram@1`

**Nominal output**  `vector.u64@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `vector.u64@1` | NAT | exact | Both |
