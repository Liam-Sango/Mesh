# convert.mpo

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## B06.kronecker_to_mpo.v1

[S19](../../specialists/S19.md) · registry default exact · available

Encode a Kronecker sum of products as a matrix product operator.

**Inputs in order**  `linear.kronecker_sum@1`

**Nominal output**  `linear.mpo@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `linear.mpo@1` | INTERVAL | enclosed | Both |
| Q | `linear.mpo@1` | Q | exact | Both |
| Z | `linear.mpo@1` | Z | exact | Both |
