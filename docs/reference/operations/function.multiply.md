# function.multiply

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S15.cp.multiply.v1

[S15](../../specialists/S15.md) · registry default exact · available

pairwise products of factors, rank <= R\*S

**Inputs in order**  `function.cp@1`, `function.cp@1`

**Nominal output**  `function.cp@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL, BOOL | `function.cp@1` | BOOL | exact | Both |
| INTERVAL, INTERVAL | `function.cp@1` | INTERVAL | enclosed | Both |
| Z, Z | `function.cp@1` | Z | exact | Benchmark |

## S18.tt.multiply.v1

[S18](../../specialists/S18.md) · registry default exact · available

Kronecker-product cores

**Inputs in order**  `function.tt@1`, `function.tt@1`

**Nominal output**  `function.tt@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL, BOOL | `function.tt@1` | BOOL | exact | Both |
| INTERVAL, INTERVAL | `function.tt@1` | INTERVAL | enclosed | Both |
| NAT, NAT | `function.tt@1` | NAT | exact | Both |
| Q, Q | `function.tt@1` | Q | exact | Both |
| Z, Z | `function.tt@1` | Z | exact | Both |

## S23.boolean.multiply.v1

[S23](../../specialists/S23.md) · registry default exact · available

union supports and merge products

**Inputs in order**  `polynomial.boolean_sparse@1`, `polynomial.boolean_sparse@1`

**Nominal output**  `polynomial.boolean_sparse@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2 | `polynomial.boolean_sparse@1` | GF2 | exact | Both |
| Q, Q | `polynomial.boolean_sparse@1` | Q | exact | Both |
| Z, Z | `polynomial.boolean_sparse@1` | Z | exact | Both |

## S24.walsh.multiply.v1

[S24](../../specialists/S24.md) · registry default exact · available

XOR support convolution

**Inputs in order**  `function.walsh@1`, `function.walsh@1`

**Nominal output**  `function.walsh@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `function.walsh@1` | INTERVAL | enclosed | Both |
| Q, Q | `function.walsh@1` | Q | exact | Both |
| Z, Z | `function.walsh@1` | Z | exact | Both |

## S26.cp.multiply.v1

[S26](../../specialists/S26.md) · registry default exact · available

pairwise local polynomial products

**Inputs in order**  `function.continuous_cp@1`, `function.continuous_cp@1`

**Nominal output**  `function.continuous_cp@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `function.continuous_cp@1` | INTERVAL | enclosed | Both |
| Q, Q | `function.continuous_cp@1` | Q | exact | Both |

## S60.add.multiply.v1

[S60](../../specialists/S60.md) · registry default exact · available

Construct the pointwise product on the shared ordered Boolean cube.

**Inputs in order**  `function.add@1`, `function.add@1`

**Nominal output**  `function.add@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `function.add@1` | Q | exact | Both |
| Z, Z | `function.add@1` | Z | exact | Both |
