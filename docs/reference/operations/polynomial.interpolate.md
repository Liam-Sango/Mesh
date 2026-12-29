# polynomial.interpolate

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S40.interpolate.v1

[S40](../../specialists/S40.md) · registry default exact · available

nodes,values -> Newton code

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `polynomial.newton@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `polynomial.newton@1` | INTERVAL | enclosed | Both |
| Q, Q | `polynomial.newton@1` | Q | exact | Both |
