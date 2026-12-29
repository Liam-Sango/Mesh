# function.pullback

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S15.cp.control_pullback.v1

[S15](../../specialists/S15.md) · registry default exact · available

Evaluate a separated observable after a shared-control XOR map.

**Inputs in order**  `function.cp@1`, `bool.control_xor@1`

**Nominal output**  `function.cp@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z, GF2 | `function.cp@1` | Q | exact | Both |

## S24.walsh.pullback.v1

[S24](../../specialists/S24.md) · registry default exact · available

affine Boolean map, support A^T\*S, sign from b

**Inputs in order**  `function.walsh@1`, `bool.affine@1`

**Nominal output**  `function.walsh@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, GF2 | `function.walsh@1` | INTERVAL | enclosed | Test |
| Q, GF2 | `function.walsh@1` | Q | exact | Both |
| Z, GF2 | `function.walsh@1` | Z | exact | Both |
