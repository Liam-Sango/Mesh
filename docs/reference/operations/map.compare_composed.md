# map.compare_composed

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## F04.control.compare_composed.v1

[S12](../../specialists/S12.md) · registry default exact · available

Compare the composed shared-control XOR map with a third map.

**Inputs in order**  `bool.control_xor@1`, `bool.control_xor@1`, `bool.control_xor@1`

**Nominal output**  `tuple@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2, GF2 | `tuple@1` | Z | exact | Both |
