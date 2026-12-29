# moments.apply

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S91.moments.apply.v1

[S91](../../specialists/S91.md) · registry default exact · available

Apply an exact affine transfer to a compatible raw mixed-moment vector.

**Inputs in order**  `moments.raw@1`, `moments.transfer@1`

**Nominal output**  `moments.raw@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `moments.raw@1` | Q | exact | Both |
