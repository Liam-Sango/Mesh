# dynamics.summarize

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S06.summarize.v1

[S06](../../specialists/S06.md) · registry default exact · available

next\[8\], event mask -> first-hit table in 1..8 or never

**Inputs in order**  `legacy.dynamics@1`

**Nominal output**  `legacy.dynamics_summary@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `legacy.dynamics_summary@1` | NAT | exact | Both |
