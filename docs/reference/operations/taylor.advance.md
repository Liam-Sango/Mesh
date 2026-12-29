# taylor.advance

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S98.taylor.advance.v1

[S98](../../specialists/S98.md) · registry default exact · available

Certify the endpoint box after the specified positive number of equal signed steps.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `steps` (U64). Optional `arithmetic_work` (U64). Certify the endpoint box after the specified positive number of equal signed steps. Optional positive arithmetic_work sets the per-call arithmetic allowance in work units.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `vector.number@1` | Q | exact | Both |
