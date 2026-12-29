# math.multiply

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S25.poly.multiply.v1

[S25](../../specialists/S25.md) · registry default exact · available

exponent addition plus convolution

**Inputs in order**  `polynomial.univariate@1`, `polynomial.univariate@1`

**Nominal output**  `polynomial.univariate@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `polynomial.univariate@1` | INTERVAL | enclosed | Both |
| Q, Q | `polynomial.univariate@1` | Q | exact | Both |
| Z, Z | `polynomial.univariate@1` | Z | exact | Both |
