# moments.get

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S91.moments.get.v1

[S91](../../specialists/S91.md) · registry default exact · available

Read one raw moment by its vector of nonnegative exponents.

**Inputs in order**  `moments.raw@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `orders` (U64_LIST). Supply one exponent per coordinate. Total degree must not exceed the retained order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.rational@1` | Q | exact | Both |
