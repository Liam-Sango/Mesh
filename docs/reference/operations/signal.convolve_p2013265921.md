# signal.convolve_p2013265921

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S78.convolution.p2013265921.v1

[S78](../../specialists/S78.md) · registry default exact · available

Return linear convolution residues modulo 2013265921 with generator 31.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z, Z | `vector.number@1` | Z | exact | Both |
