# convert.function

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S49.field.to_cp.v1

[S49](../../specialists/S49.md) · registry default exact · available

Retain the selected field component in its underlying CP or TT format.

**Inputs in order**  `field.cp_or_tt@1`

**Nominal output**  `function.cp@1`

**Attributes**  Required `component` (U64). Select an existing component label. The route returns a retained reference to the selected function.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `function.cp@1` | INTERVAL | enclosed | Test |
| Z | `function.cp@1` | Z | exact | Both |

## S49.field.to_tt.v1

[S49](../../specialists/S49.md) · registry default exact · available

Retain the selected field component in its underlying CP or TT format.

**Inputs in order**  `field.cp_or_tt@1`

**Nominal output**  `function.tt@1`

**Attributes**  Required `component` (U64). Select an existing component label. The route returns a retained reference to the selected function.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `function.tt@1` | INTERVAL | enclosed | Test |
| Z | `function.tt@1` | Z | exact | Both |
