# dynamics.event_count

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S06.event_count.v1

[S06](../../specialists/S06.md) · registry default exact · available

summary; horizon T -> c\*2^m, T=0 gives 0

**Inputs in order**  `legacy.dynamics_summary@1`

**Nominal output**  `count.dyadic_sparse@1`

**Attributes**  Required `horizon` (U64). Finite query horizon. Zero yields no counted events.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| NAT | `count.dyadic_sparse@1` | Z | exact | Both |
