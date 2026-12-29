# system.energy

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S27.energy.v1

[S27](../../specialists/S27.md) · registry default exact · available

Use the original response and a symmetric n×n matrix in row-major order with IDs 0 through n²−1. Q accepts Q, Z or NAT. Interval requires interval. A sensitivity is ineligible.

**Inputs in order**  `system.rank1_response@1`, `vector.number@1`

**Nominal output**  `function.rank1_observable@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `function.rank1_observable@1` | INTERVAL | enclosed | Both |
| Q, Q | `function.rank1_observable@1` | Q | exact | Both |
