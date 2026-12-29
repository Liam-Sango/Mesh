# haar.analyze

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S80.haar.analyze.v1

[S80](../../specialists/S80.md) · registry default exact · available

Transform canonical samples into rational Haar coefficients.

**Inputs in order**  `vector.number@1`

**Nominal output**  `field.haar@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `field.haar@1` | Q | exact | Both |
