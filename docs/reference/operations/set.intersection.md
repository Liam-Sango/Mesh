# set.intersection

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S58.zdd.intersection.v1

[S58](../../specialists/S58.md) · registry default exact · available

Construct the family of sets present in both inputs.

**Inputs in order**  `set.zdd@1`, `set.zdd@1`

**Nominal output**  `set.zdd@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL, BOOL | `set.zdd@1` | BOOL | exact | Both |
