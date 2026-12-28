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

## Reuse a checked factor model

Start with the axis labels, arities, factor tables and a proposed bag tree
in `MeshInferenceInput`. Each bag lists axis **positions** in ascending
order. For example, if the axis labels are 7, 11 and 19, a bag covering
labels 7 and 19 lists positions 0 and 2. With arities 2 and 3 on those
axes, the full bag table contains six entries.

1. Import `inference.input@1` and pass the resulting value to
   [inference.validate](../reference/operations/inference.validate.md).
   Alternatively, import `inference.tree@1` to perform both steps at once.
   Inspect the checked tree with [inference.bag](../reference/operations/inference.bag.md)
   before allocating space for observations.
2. With an empty cutset, pass the tree to
   [inference.prepare](../reference/operations/inference.prepare.md) once.
   Retain the messages value. Request the [total](../reference/operations/inference.total.md)
   or a [bag marginal](../reference/operations/inference.marginal.md) from that value.
   Supply the zero-based bag index as `bag` and its cardinality product as
   `length`, both U64 attributes. Read a marginal with `vector.entry`.
   The last bag axis varies fastest. Marginals are unnormalized.
3. With nonnegative rational weights and signed additive observations,
   [S54](../specialists/S54.md) reads weighted sums from those same messages.
   Normalization requires positive total mass. Changing the weights or
   observations requires new preparation.

For a nonempty cutset use [S53](../specialists/S53.md) on the checked tree.
For a bounded list of minimum-cost assignments use [S55](../specialists/S55.md)
on a min-plus tree with an empty cutset. Read the witness vector using
`array/row-major-u64`. The first word is the number of assignments. Each
record contains the signed cost encoded modulo 2^64, then one coordinate per
axis in input order. Release the export blob and each acquired value.

To use an existing [S33](../specialists/S33.md) descriptor, supply it with
the bags and factor owners in `MeshInferenceGraphInput` and import
`inference.input@1/from-factor-graph`. This path retains the S33 scope
mask limit. Use the native position lists for more than 63 axes.

## Keep conversions under control

A direct match still requires every dynamic guard. An automatic conversion must be eligible with an empty attribute list. For example, binding a modular affine width requires an explicit `bits` attribute. Pinned calls bypass input conversion. With `max_conversion_depth = 0`, inspect which edges remain valid without inserted steps.

Compare the selected plan with a second plan compiled using `disable_fusion = true`. Check exact outputs for equality. With intervals, compare containment and width against an independent reference, since reassociation can change the endpoints. To debug a refusal, expose just the failing edge in a small graph, then restore the full calculation.

[Conversions and fusions](../reference/conversions.md) · [Inspect a plan](graphs-and-plans.md)

## Evaluate several truncated series on the same points

Build one [S76 tree](../specialists/S76.md) with n rational points. For
each [S77 series](../specialists/S77.md) of length at most n, retain its
result vector and pass it directly after the tree to
`polynomial.tree_evaluate`. There is no need to export and reimport its
coefficients. Keep the tree alive until all requests finish. Release each
temporary vector after the call. If the tree used a wider `bits` allowance,
supply that allowance to the evaluation as well.

The [two-point example](../mathematics/transforms.md#using-a-series-as-a-polynomial)
shows why evaluating a formal reciprocal does not certify an analytic reciprocal.
