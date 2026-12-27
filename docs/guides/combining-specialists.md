# Combine specialists

Start with the requested output and work backward. Write down the required format for every operand of the last operation. Use the [format matrix](../reference/formats/index.md) to find producers. Confirm the full signature, arithmetic domain, labels and dimensions for each edge.

## Filter, project and extract

The [field example](../tutorials/fields.md) starts with a CP field and a separable kernel. The table shows one possible sequence through the registry. Inspect the actual plan to see which alternatives the planner chose.

| Step | Request | Result or condition |
| --- | --- | --- |
| Filter | [signal.filter](../reference/operations/signal.filter.md) | Kernel first and CP input second. S48 can return a separable discrete field. |
| Expose factors | [convert.cp](../reference/operations/convert.cp.md) | The S48 bridge exposes a CP value for compatible downstream routes. |
| Reduce depth | [field.project](../reference/operations/field.project.md) | Supply the depth label in `axes`. Check the surviving axes and their order. |
| Read a tile | [field.materialize_tile](../reference/operations/field.materialize_tile.md) | Provide matching `starts` and `sizes`. Permit a dense result for this bounded region. |

The example declares three mathematical operations. A conversion can be inserted without becoming a user graph node. A projection and tile extraction can also match a fusion pattern. Exposing the full projection as an additional output can change the available optimizations.

## Apply an operator and reduce the vector

A low-rank `linear.low_rank@1` matrix and a compatible `vector.number@1` input can use [linear.apply](../reference/operations/linear.apply.md). The resulting numeric vector can feed [function.sum](../reference/operations/function.sum.md). The explicit vector reduction needs `allow_dense = true` and `compact_only = false`. Check the numeric domain and expected output width before decoding.

## Keep conversions under control

A direct match still requires every dynamic guard. An automatic conversion must be eligible with an empty attribute list. For example, binding a modular affine width requires an explicit `bits` attribute. Pinned calls bypass input conversion. With `max_conversion_depth = 0`, inspect which edges remain valid without inserted steps.

Compare the selected plan with a second plan compiled using `disable_fusion = true`. Check exact outputs for equality. With intervals, compare containment and width against an independent reference, since reassociation can change the endpoints. To debug a refusal, expose just the failing edge in a small graph, then restore the full calculation.

[Conversions and fusions](../reference/conversions.md) · [Inspect a plan](graphs-and-plans.md)
