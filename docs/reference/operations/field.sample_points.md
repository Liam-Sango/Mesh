# field.sample_points

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S49.field.component.sample.v1

[S49](../../specialists/S49.md) · registry default exact · available

evaluate listed coordinates

**Inputs in order**  `field.cp_or_tt@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `component` (U64), `count` (U64), `points` (U64_LIST). Select an existing component label. Supply `count` points flattened in point-major order, one zero-based coordinate per axis at each point.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Z | `vector.number@1` | Z | exact | Benchmark |

## S49.field.cp.sample_points.v1

[S49](../../specialists/S49.md) · registry default exact · available

evaluate listed coordinates

**Inputs in order**  `function.cp@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `count` (U64), `points` (U64_LIST). Supply `count` points flattened in point-major order, one zero-based coordinate per axis at each point.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Z | `vector.number@1` | Z | exact | Both |

## S49.field.tt.sample.v1

[S49](../../specialists/S49.md) · registry default exact · available

evaluate listed coordinates

**Inputs in order**  `function.tt@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `count` (U64), `points` (U64_LIST). Supply `count` points flattened in point-major order, one zero-based coordinate per axis at each point. This TT route requires `allow_dense = true` and `compact_only = false`.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Z | `vector.number@1` | Z | exact | Both |
