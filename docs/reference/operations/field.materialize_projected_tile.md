# field.materialize_projected_tile

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S49.field.component.projected_tile.v1

[S49](../../specialists/S49.md) · registry default exact · available

Sum the projected axes and emit the requested bounded row-major tile.

**Inputs in order**  `field.cp_or_tt@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `component` (U64), `axes` (U64_LIST), `starts` (U64_LIST), `sizes` (U64_LIST). Select an existing component label. Supply distinct `axes` to sum out, then one zero-based start and extent per remaining axis in its original order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Z | `vector.number@1` | Z | exact | Benchmark |

## S49.field.cp.projected_tile.v1

[S49](../../specialists/S49.md) · registry default exact · available

Sum the projected axes and emit the requested bounded row-major tile.

**Inputs in order**  `function.cp@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `axes` (U64_LIST), `starts` (U64_LIST), `sizes` (U64_LIST). Supply distinct `axes` to sum out, then one zero-based start and extent per remaining axis in its original order.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Z | `vector.number@1` | Z | exact | Both |

## S49.field.tt.projected_tile.v1

[S49](../../specialists/S49.md) · registry default exact · available

Sum the projected axes and emit the requested bounded row-major tile.

**Inputs in order**  `function.tt@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `axes` (U64_LIST), `starts` (U64_LIST), `sizes` (U64_LIST). Supply distinct `axes` to sum out, then one zero-based start and extent per remaining axis in its original order. This TT route requires `allow_dense = true` and `compact_only = false`.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `vector.number@1` | INTERVAL | enclosed | Both |
| Z | `vector.number@1` | Z | exact | Both |
