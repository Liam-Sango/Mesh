# field.project

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S49.field.component.project.cp.v1

[S49](../../specialists/S49.md) · registry default exact · available

aggregate selected axes, return compact remaining field

**Inputs in order**  `field.cp_or_tt@1`

**Nominal output**  `function.cp@1`

**Attributes**  Required `component` (U64), `axes` (U64_LIST). Select an existing component label. List distinct axis IDs to sum out. An empty list keeps all axes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `function.cp@1` | INTERVAL | enclosed | Both |
| Z | `function.cp@1` | Z | exact | Benchmark |

## S49.field.component.project.tt.v1

[S49](../../specialists/S49.md) · registry default exact · available

aggregate selected axes, return compact remaining field

**Inputs in order**  `field.cp_or_tt@1`

**Nominal output**  `function.tt@1`

**Attributes**  Required `component` (U64), `axes` (U64_LIST). Select an existing component label. List distinct axis IDs to sum out. An empty list keeps all axes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `function.tt@1` | INTERVAL | enclosed | Both |
| Z | `function.tt@1` | Z | exact | Benchmark |

## S49.field.cp.project.v1

[S49](../../specialists/S49.md) · registry default exact · available

aggregate selected axes, return compact remaining field

**Inputs in order**  `function.cp@1`

**Nominal output**  `function.cp@1`

**Attributes**  Required `axes` (U64_LIST). List distinct axis IDs to sum out. An empty list keeps all axes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `function.cp@1` | INTERVAL | enclosed | Both |
| Z | `function.cp@1` | Z | exact | Benchmark |

## S49.field.tt.project.v1

[S49](../../specialists/S49.md) · registry default exact · available

aggregate selected axes, return compact remaining field

**Inputs in order**  `function.tt@1`

**Nominal output**  `function.tt@1`

**Attributes**  Required `axes` (U64_LIST). List distinct axis IDs to sum out. An empty list keeps all axes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `function.tt@1` | INTERVAL | enclosed | Both |
| Q | `function.tt@1` | Q | exact | Test |
| Z | `function.tt@1` | Z | exact | Benchmark |
