# spectral.noise

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S24.walsh.noise.v1

[S24](../../specialists/S24.md) · registry default exact · available

coefficient times rho^|S|

**Inputs in order**  `function.walsh@1`

**Nominal output**  `function.walsh@1`

**Attributes**  Required `numerator` (I64), `denominator` (U64). Supply a noise multiplier between −1 and 1, with positive denominator. A Z spectrum requires denominator 1.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `function.walsh@1` | INTERVAL | enclosed | Both |
| Q | `function.walsh@1` | Q | exact | Both |
| Z | `function.walsh@1` | Z | exact | Both |
