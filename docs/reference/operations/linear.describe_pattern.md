# linear.describe_pattern

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S66.pattern.describe.v1

[S66](../../specialists/S66.md) · registry default exact · available

Read fill, work, tree and column information as an integer vector.

**Inputs in order**  `linear.pattern@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Z | `vector.number@1` | Z | exact | Both |
