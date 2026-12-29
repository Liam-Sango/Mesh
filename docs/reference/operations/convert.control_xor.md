# convert.control_xor

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## B02.legacy.control.v1

[S12](../../specialists/S12.md) · registry default exact · available

Embed the explicit legacy nonlinear map in shared-control XOR form.

**Inputs in order**  `legacy.nonlinear_map@1`

**Nominal output**  `bool.control_xor@1`

**Attributes**  Required `bits` (U64). Explicit width of the shared-control XOR map. Use at least four bits. The width and packed storage must fit the native size and context budgets.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `bool.control_xor@1` | GF2 | exact | Both |
