# Volume proof index

[Operations](operations.md) · [Equations](mathematics.md) · [Build and audit](../README.md) · [Trust report](evidence/axioms.txt)

Use the prefix `Volume.` for every local name below. The [package root](../formal/Volume.lean)
imports the complete development. [Audit](../formal/Audit.lean) prints all 98
theorems including helpers. E15 reports a clean build with Lean 4.36.0,
bundled Std (Apache-2.0) and no additional packages. The only permitted
foundations are `propext`, `Classical.choice` and `Quot.sound`. Closed
examples use kernel computation. C, the interval library, allocation
schedules, scalar export and machine arithmetic still require independent
checks. E16–17 record those reference checks.

## Instantiation and composition

Fix a validated input, geometry, boundary mode, physical metadata,
expanded history and query order. Index types are `Fin a`, `Fin b` and
`Fin c` with positive lengths. The same dimensions and axis labels must
reach every pass. Success at prefix t relates the complete conventional
field to the decode of the CP state, preserving the supplied term count.
Invalid queries or refusals have no successful observation. A failed
advance preserves the last complete history. Clock and energy permission
are functions of the validated prefix, including whether it is heat only.

1. Use `entry` for the CP import. Instantiate `stencil_value` on each
   axis, including a single zero-offset unit tap on identity axes.
   `step_correct`, `pipeline`, `rank_bound` and `resume` cover every
   finite prefix and extension. No approximation or refit intervenes.
2. Take observation rows from that prefix, never a sibling diagnostic.
   The classes below reduce each read to weighted rows. For example a
   gradient channel uses one difference row, two picks and one scale.
   A Laplacian uses three such reads with second differences and their
   own scales. `trace` preserves an ordered list of these sums, including
   duplicates and position zero. Validate positions before taking prefixes.
3. For intervals expand the scalar computation into finite sums and
   products. Leaves include signed weights, material constants and any
   externally calculated reciprocals. Enclose the exact rational leaves,
   then use `enclosed` and `width_error`. Reusing a field or summing
   aliased taps permits repeated leaf occurrences. Correlation may widen
   a result. Always check the final width and containment separately.

## Module obligations and assumptions

### [Rows](../formal/Volume/Rows.lean) · M02 · O02–O10

Imports Std. `Row`, `dot`, `locate` and `stencil` model ordered rational
weights, omitted exterior indices and signed Euclidean wrapping.
`dot_zero`, `dot_add`, `dot_scale`, `dot_right`, `dot_pick` and `dot_sum`
give linearity, selectors and unweighted sums. `stencil_value` relates
the filtered row to direct j−s convolution. Repeated indices remain
distinct terms. Check input order and the boundary flag at R02.

### [Field](../formal/Volume/Field.lean) · M01–05 · O01–O10

Imports Rows. `Term`, `outer`, `decode`, `dense` and `compact` have
independent definitions. `dense_add`, `dense_outer` and `observation`
establish the product contraction for any finite signed term list.
`step_correct` applies it coordinate by coordinate. `pipeline`,
`rank_bound` and `readout` induct over arbitrary histories with fixed
axis types. `depth`, `tile` and `branches` handle one-axis reductions,
arbitrary ordered coordinates and sums of independent paths. Branch sums
do not establish a rank-preserving general operator sum.

### [Bounds](../formal/Volume/Bounds.lean) · M03, M06–07 · O02–O05, O11–O12

Imports Field. `dot_mono`, `smooth_row` and `maximum_principle` require
nonnegative weights, row sum at most one and input in [0,M]. These
hypotheses restrict the stability claim only. `count`, `coefficients`,
`banks` and `schedule` count CP slots, two logical banks and equal-length
padded passes, including identities. `repeat_sum`, `dense_slots` and
`full_output` count all addresses and prove last-axis-fastest values
and length. `payload_example` checks the 2048³ payload arithmetic.

### [Example](../formal/Volume/Example.lean) · M03, M07 · O01–O03, O12

Imports Bounds. `heat_smooth` handles all exterior omissions and aliases.
`diffusion` specializes the maximum principle. `pulse_valid`,
`pulse_periodic` and `pulse_zero` give the two-cell T02 instances.
`diagonal_not_one` proves the T05 single-product obstruction by the
two opposite products. The 513-term policy rejects by supplied count.
It does not attempt a numerical rank test.

### [Projection](../formal/Volume/Projection.lean) · M03–04, M07 · O02–O07, O12

Imports Bounds. `project_correct`, `projected_tile` and `project_terms`
use the actual first-surviving-factor scale convention and ordered plane
points. `total` works for any index lists, including a proper box.
`resume` proves history concatenation. `axis_bound` and `pass_bound`
bound surviving taps by padded slots. `filter_publication` and
`projection_publication` model simultaneous source, temporary and
published coefficients. Source review supplies the lifetime assumptions.

### [Conservation](../formal/Volume/Conservation.lean) · M03 · O03, O06–O07

Imports Example. `shifted_at`, `next_sum` and `prev_sum` show that
periodic shifts permute each positive-length axis. `heat_total`,
`periodic_step` and `periodic_total` extend this through all terms and
all steps. There is no analogous region or zero-exterior premise.

### [Thermal](../formal/Volume/Thermal.lean) · M04, M07 · O06–O07, O12

Imports Projection and Conservation. `box_energy` distributes the
constant scale over every cell, including negative values. Apply it
to the validated heat prefix and selected indices. `periodic_energy`
requires the entire periodic grid and fixed material. `material_example`
and `larger_payloads` check T04 joules and 4096³ and 8192³ payloads.

### [Physical](../formal/Volume/Physical.lean) · M03–05 · O04–O10

Imports Thermal. `point_value` equates the point-tile path with decode.
`physical_row` derives the centered signs and factors from actual filter
taps. `gradient_second` applies this to each axis separately and
`laplacian` to their sum. Use positive spacings in metres. `fractional_range`
and `physical_inverse` prove the floor remainder and inverse coordinate
map. `blend_row` derives the two-corner weights using the locator at
index zero, with offset −l for absolute index l. `aligned` recovers
the original sample. `trilinear` nests the blends against actual point
reads. `resample` proves the values and number of outputs for any
target extents and axis-specific origins and strides. `line_integral`
and `box_integral` distribute spacing over the projected line and box.
`clock_change` proves the inverse duration change at doubled positive
diffusivity on a cubic grid.

### [Contract](../formal/Volume/Contract.lean) · M01–04 · O01–O10, O12

Imports Physical. `unpack` proves every offset in range using its finite
index type. `source_sum`, `entry` and `amplitude` prove term order,
count and single amplitude placement, including clipped tents and
indicators. `valid_offsets` characterizes allowed tap count, offsets
and distinctness. `energy_domain` and `clock_domain` give both success
and refusal conditions after geometry validation. `admissibility_examples`
checks the rank boundary, good and bad taps, regional deficit and time
labels. `trace` combines observations at different prefixes.

### [Accuracy](../formal/Volume/Accuracy.lean) · M06 · O11

Imports Example. `near_add`, `near_scale` and `dot_error` derive a
symmetric error bound from the actual absolute row sum `mass`.
`smooth_mass` gives the heat bound. `read_error` multiplies the three
axis norms. `forward_error` adds the local residual and `history_error`
gives the suffix-product formula at every finite horizon. The
`Approx` contract requires nonnegative residual and gain, actual row
bounds and uniform local error on the computed input. This conditional
estimate alone cannot certify a floating-point run.

For positive divisors, `inverse_order` and `reciprocal_covers` justify
the reversed reciprocal endpoint bounds used by T19 at index −1/3.
For enclosures, `add_covers`, `endpoint_covers` and `mul_covers` derive
containment from outward addition and the four signed product corners.
`hull_corners` constructs a witness for `rationalOutward`. `enclosed`
inducts over the finite expression, including all CP and observation
arithmetic once weights are determined. `width_error` bounds any pair
of values inside the interval. The public guarantee, outward host
rounding, range checks and exact coordinate decisions are runtime
premises. T19 tests their composite outcome against independent dyadics.

### [Cost](../formal/Volume/Cost.lean) · M07 · O01–O12

Imports Projection. `dense_schedule` counts separable sweeps over all
coordinates. `reconstruction_work` counts retained terms per output.
`reduction_work` counts the mathematical reduction with two products
per triple. [The cost ledger](operations.md) also charges unity seeds
in the public path. `cubic_comparison` relates positive input and
evolution counts for two rank-three cubic passes, by cross multiplication.
`tile_arithmetic` counts the public seeded reconstruction schedule.
`capacity_counts`, `physical_counts` and `capacity_arithmetic` check
the numerical instances and the T04 scalar ledger.
These are mathematical schedules, separate from charged work, observed
bytes and time.

### Exact thermal readout · T20

In [Thermal](../formal/Volume/Thermal.lean), `pulse_joules` evaluates
the full and singleton contractions of the VOL1 example under both
boundary rules. `box_energy` applies independently to each input sign,
box and positive capacity. E16 checks the public Q exports and bounded
conversion separately. The kernel proof makes no assumption about
the correctness of the text decoder.
