# haar.sparse

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S80.haar.sparse.v1

[S80](../../specialists/S80.md) · registry default exact · available

Construct a field from labelled coefficients with zeros omitted.

**Inputs in order**  `vector.number@1`

**Nominal output**  `field.haar@1`

**Attributes**  Required `size` (U64). Set the power-of-two grid length.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `field.haar@1` | Q | exact | Both |
