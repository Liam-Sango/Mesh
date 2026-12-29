# bounds.dot

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S43.box.dot.v1

[S43](../../specialists/S43.md) · registry default exact · available

Bound independent component products using all four endpoint pairs.

**Inputs in order**  `bounds.box@1`, `bounds.box@1`

**Nominal output**  `bounds.box@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `bounds.box@1` | INTERVAL | enclosed | Both |
| Q, Q | `bounds.box@1` | Q | exact | Both |
