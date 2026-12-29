# distribution.parity_odd

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S05.parity.v1

[S05](../../specialists/S05.md) · registry default enclosed · available

grouped trials -> probability enclosure using p⊕q=p(1-q)+q(1-p)

**Inputs in order**  `legacy.parity_groups@1`

**Nominal output**  `scalar.interval@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.interval@1` | INTERVAL | enclosed | Both |
