# map.evaluate

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S09.unary.evaluate.v1

[S09](../../specialists/S09.md) · registry default exact · available

bit vector -> bit vector

**Inputs in order**  `bool.unary_product@1`

**Nominal output**  `vector.u64@1`

**Attributes**  Required `input` (U64_LIST). Supply one 0 or 1 per input axis in declared order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `vector.u64@1` | NAT | exact | Both |

## S10.affine.evaluate.v1

[S10](../../specialists/S10.md) · registry default exact · available

A,b,x -> Ax xor b

**Inputs in order**  `bool.affine@1`

**Nominal output**  `vector.u64@1`

**Attributes**  Required `input` (U64_LIST). Supply one 0 or 1 per input axis in declared order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `vector.u64@1` | NAT | exact | Both |

## S12.control.evaluate.v1

[S12](../../specialists/S12.md) · registry default exact · available

x -> F_H(x)

**Inputs in order**  `bool.control_xor@1`

**Nominal output**  `vector.u64@1`

**Attributes**  Required `input` (U64_LIST). Supply one 0 or 1 per input axis in declared order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `vector.u64@1` | NAT | exact | Both |

## S44.affine3.evaluate.v1

[S44](../../specialists/S44.md) · registry default exact · available

point -> transformed point

**Inputs in order**  `geometry.affine3@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Q, Q | `vector.number@1` | Q | exact | Both |
