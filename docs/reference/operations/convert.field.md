# convert.field

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S49.field.from_cp.v1

[S49](../../specialists/S49.md) · registry default exact · available

Wrap the supplied CP or TT function as one labelled field component.

**Inputs in order**  `function.cp@1`

**Nominal output**  `field.cp_or_tt@1`

**Attributes**  Required `component` (U64). Label the single component in the new wrapper. The wrapper retains the input function.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `field.cp_or_tt@1` | INTERVAL | enclosed | Test |
| Q | `field.cp_or_tt@1` | Q | exact | Both |
| Z | `field.cp_or_tt@1` | Z | exact | Benchmark |

## S49.field.from_tt.v1

[S49](../../specialists/S49.md) · registry default exact · available

Wrap the supplied CP or TT function as one labelled field component.

**Inputs in order**  `function.tt@1`

**Nominal output**  `field.cp_or_tt@1`

**Attributes**  Required `component` (U64). Label the single component in the new wrapper. The wrapper retains the input function.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `field.cp_or_tt@1` | INTERVAL | enclosed | Both |
| Z | `field.cp_or_tt@1` | Z | exact | Benchmark |
