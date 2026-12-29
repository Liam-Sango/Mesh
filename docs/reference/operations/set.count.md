# set.count

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S13.product.count.v1

[S13](../../specialists/S13.md) · registry default exact · available

product of cardinalities

**Inputs in order**  `set.product@1`

**Nominal output**  `scalar.natural@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.natural@1` | NAT | exact | Both |

## S58.zdd.count.v1

[S58](../../specialists/S58.md) · registry default exact · available

Count distinct members of the family.

**Inputs in order**  `set.zdd@1`

**Nominal output**  `scalar.natural@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.natural@1` | NAT | exact | Both |
