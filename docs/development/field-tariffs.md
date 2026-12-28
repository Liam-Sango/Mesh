# Field, geometry, grid, Haar, and support work tariffs

The recount build checks each variable debit against the corresponding
event operands. The checks concern the price of a reached event. Work bounds
also need to establish the maximum number of events, transient scalar widths,
and the storage that can be live at the same time. Fixed structural visits,
core scalar operations, allocation, output emission, and scope accounting
use their respective shared recounts.

Write `U(d,B)` for the scalar work allowance for domain `d` and width `B`,
`S(d,B)` for scratch bytes, and `H(d,B,N)` for heap bytes supporting `N`
numbers. Use the width of the largest intermediate in the relevant phase
when applying those functions. The scalar work derivation is in
[scalar work bounds](scalar-work-bounds.md).

## S44 affine geometry

- `S44.affine3.instance_bounds.v1` visits each of the `g` physically
  retained groups once. The v1 aggregate debit `g*(512+12*U(d,B))`
  remains part of the v2 admission ceiling. In v2 import charges one
  visit per reached group. Execution charges a group visit before each
  hull and six endpoint visits after each successful hull. The first hull
  initializes the union. Each later interval hull compares six endpoints
  in the direction of expansion. Exact comparisons charge through the
  numeric kernel. Only replaced endpoints incur numeric copy charges.
  Repetition counts affect the semantics of the stored groups and do not
  replicate the hull or merge calls.
- `S44.affine3.aabb.v1` copies twelve affine coefficients into the
  downstream bounds format, then delegates to one three-dimensional
  `bounds.affine` call. Its two phases coexist with the converted affine
  payload. The outer probe adds converted retained bytes and 512 units
  to the downstream work, and adds converted retained bytes to the
  downstream peak. Let `L` be the number of 32-bit limbs in the input
  width. Each copy costs at most `5+2*L` units, allowing one wrapper, two
  component visits, and two limb allocations. Above 64 bits, the
  conversion metadata reserves at least `8*(L+1)` heap bytes per
  coefficient. At inline widths the twelve copies fit the 512-unit
  margin. The two native allocations cost two units plus one
  four-byte-rounded pass each over the header and payload. The
  converted retained bytes plus 512 therefore covers both construction
  and all twelve copies at any supported width.
- `S44.affine3.evaluate.v1` computes three dot products of length three,
  each with a bias. `S44.affine3.compose.v1` computes nine dot products
  of length three and three additional biased dot products. Each dot has
  three products and at most three additions. For rational arithmetic,
  a common denominator for the three products and the bias costs
  `3*(left_bits+right_bits)+left_bits` bits plus two bits for summation.
  The 128 scalar allowances and 4096 structural units must cover the
  arithmetic, copied inputs, and output construction. Live storage must
  cover the output, scalar scratch, and the probe's 16 temporary numbers.
- For the grouped hull work bound, the three-by-three downstream
  `bounds.affine` call fits 186 scalar allowances at the planned width
  `B`. It takes 36 corner products, up to 54 extremum comparisons,
  up to 72 extremum copies, 18 accumulation adds, and six bias
  copies. Numeric clear and release have no v2 debit. Its fixed box
  allocation fits within the 4096 structural units. The instance merge
  takes at most another 12 scalar allowances, for at most `198*U(d,B)`
  covering the hull and its merge. The child allowance of
  `512*U(d,B)+4096` covers the scalar work. The separate
  512 structural units per group cover at most 13 merge visits and comparisons. Each earlier child plus its subsequent
  merge therefore fits one full child allowance, leaving enough for the
  next child's admission and scoped work. The final 4096 units cover the
  fixed-size outer box allocation. The retained union and one current
  hull coexist with child scratch and possible replacement-copy limbs.
  The maximum input metadata bits bound every group, while existing
  group storage and newly retained output must be counted separately.

## S49 structured CP and TT fields

Use `n` axes, `k` eliminated axes, `p` requested rows or output cells,
`r` CP terms or maximum TT bond rank, and `s` for the sum of CP extents.
For legacy CP projection, projected tile, and sampling, scan sizes are `k*(n+1)+k*k`, the same form with factor 1 for an
unprojected tile, and the actual coordinate list length respectively.
For v2, calls carrying bytes round up each separate span to four-byte
units. CP projection charges scratch and output cleanup for `r*t` factor
cells, where `t` is the sum of kept extents. If all axes are eliminated,
`t=1` and the result uses one scalar slot per CP term. Its retained-axis
table has two 64-bit words per surviving axis. A tile temporary has one
scalar per CP term.

- CP `project` scans supplied axis IDs against the input axes and earlier
  selected IDs. Its variable preparation cost is bounded by
  `O(k*n+k*k)` comparisons. Each term visits at most `s` factor cells
  while summing eliminated factors, multiplying their sums, and
  rescaling retained factors. The ordering of the factor loops must
  preserve the input-row denominator bound rather than multiply across
  independent CP terms. Both temporary factors and the output can be live,
  requiring the doubled extent in the probe.
- CP `sample_points` validates `p*n` coordinates and runs at most
  `p*r*n` multiplications and `p*r` additions. A sample needs only one
  running sum and term product plus scalar scratch and the vector.
- CP `materialize_tile` and `materialize_projected_tile` share a dense
  row loop. Projection adds up to `r*s` axis-aggregation work. Mixed-radix
  coordinate recovery and axis membership can scan up to `n` entries
  inside the per-term axis visit, explaining the additional factor
  `n+1` in the structural allowance. The scale vector, temporary
  product and sum, and result can overlap. The scalar width must cover
  unprojected selected products and projected sums prior to each product.
- TT `sample_points` and both TT tile routes perform one matrix-vector
  transition per core per row. For core shape `l_i × d_i × r_i`, a row
  uses at most `l_i*r_i` multiply-adds and clears `l_i` entries.
  Both counts are bounded by the core's cell count. Projected tiles
  additionally visit every cell in each eliminated core to sum along the
  physical extent. Preparation may allocate an input-sized scratch core
  array and both bond vectors can coexist with it.
- TT `project` forms transfer matrices for disjoint eliminated gaps.
  The transfer clears full `r × r` buffers, and every multiply-add
  visits a predecessor bond, a successor bond, and a carried row.
  Nonempty gap work is therefore bounded by `r` times the total core
  cell count. Retained cores can grow on the left by at most `r`, and
  the right bond either survives or becomes the trailing unit bond.
  The probe bounds output cells by `r` times the total input cells
  and arithmetic by that output bound times `r²`. An all-eliminated
  output is scalar, with one cell. Two square scratch matrices, the
  prepared cores, and temporary bond vectors can coexist with the result.
  Recount prices square clears from the rank dimensions and output cell
  initialization from each actual output core's shape. Copying the
  train header visits two axis arrays and one bond array.
- Empty CP or TT `project` retains the existing object after a one-unit
  debit. CP and TT `slice` delegate to their conditioning routes. The
  field adapter adds up to six units per downstream registration row for
  two scans with up to three units per row.
- `from_cp` and `from_tt` create one label-pointer entry, retain the
  function, and perform no factor or core traversal. `to_cp` and
  `to_tt` must allow a full `2*C` lookup for `C` components, including
  an absent label. Each of the seven component routes adds that full
  lookup and two representation-specific scans of up to four units per
  inspected row, then runs the direct route for the selected value.
  Probe metadata takes the maximum child extents and widths. For vector
  field import, distinct labels and compatible axes force the worst case:
  two visits per unordered component pair, `C*n` axis checks, and linear
  validation, storage and retention. Legacy vector import budgets
  `C*C+C*n+payload_bytes` and legacy component lookup charges once per
  stored entry.

## S42 piecewise polynomial fields

- `evaluate.q` and `evaluate.interval` binary-search up to
  `ceil(log2(n+1))` breakpoints among `n` cells. Evaluation at a boundary
  can require an adjacent-cell check or comparison, including matching a
  derivative against its retained origin. The arithmetic width must
  cover the queried coordinate and the maximum term exponent, including
  derivative order where the origin is used.
- `integral.q` and `integral.interval` can clip and accumulate over all
  `n` cells. Each intersected cell evaluates the antiderivative at two
  endpoints; the probe allows `n+2` copies of the per-cell operation
  count plus clipping and accumulation work. Rational denominators can
  grow across cells, so a width from an isolated cell is insufficient.
  If all coefficients are integral, use a common antiderivative
  denominator divisible by the divisors up to degree plus one, with
  separate powers for the clipping endpoint denominators.
- `partial` builds one derived polynomial per cell and copies the
  `n+1` breakpoints. The route sums all cell derivative work, retains the
  original field, and adds the maximum one-cell scratch to its retained
  children. The import shadow derives the breakpoint debit from the
  allocated cell layout, including the final boundary.

## S47 stencils and S48 separable filters

Kernel import charges the axis square as one self visit plus two
ordered visits per unordered pair, and prices each array allocation
from its element count and element width. The kernel plan uses the
maximum taps per axis, so a bound must tolerate every axis taking that
maximum and every coordinate accessing every tap.

- `S47.grid.cp.v1` emits up to one CP term per source term and active
  axis. `S48.filter.cp.v1` and `S48.filter.field.v1` keep the source
  rank and produce one wrapped CP result. In either case, cell work is
  proportional to output-factor count times the maximum taps plus one.
  Check overlap of temporary factors with the constructed CP payload.
- `S47.grid.tt.v1` uses at most doubled interior bonds, at most four
  times the source cells, and up to the maximum taps plus one visits per
  produced cell. The width includes the tap products and the tap sum.
- `S47.grid.rayleigh.v1` requires a rank-one input. For each axis, the local energy and norm share
  the product of squared vector denominators. It cancels in their ratio.
  A denominator for the final sum must still allow the stencil
  denominators from every axis and each axis's lifted norm. With
  `S` the sum of extents, `T` the total taps, `n` the axis count,
  and `B_v` and `B_w` the vector and tap coefficient widths, the
  probe uses `2*S*B_v + T*B_w + S + T + ceil(log2(n))`. The `S+T`
  term covers the per-axis summand counts, and the logarithmic term
  covers addition of the lifted ratios. A tapless axis contributes no
  energy but the vector norm must still be validated. For maximum
  axis tap count `t`, there are at most `S*t` local multiply-adds
  and `2*S` more for numerator and norm. Add one division and one
  accumulation per axis. This gives `2*S*(t+2)+2*n` scalar calls.
  The common tail adds another `n` units of scalar allowance and
  prices output storage and setup separately. Multiplying this count
  by the generic four-operation factor again would double count work.
- `B11.grid.kronecker.v1` bounds explicit materialization by dense axis
  block cells (`n * sum(length_i^2)`) plus the sum of extents times maximum taps. Sparse taps
  can collide at periodic offsets, so a coefficient must allow all taps.
- `B10.separable.cp.v1` retains the CP in one debit. The S48 sum and
  evaluation routes forward to the corresponding CP route with the
  original attributes and a borrowed input. Their arithmetic and peak
  storage bounds inherit the downstream checks.

## S80 Haar

The recount prices initialized or retained coefficients from the
payload's entries, final width inspection at two units per output
coefficient, label generation by the output vector count, and a
one-unit terminal lookup comparison only when the cursor finds an
in-range entry. Legacy structural charging groups sixteen units per
visit plus one extra visit. Point lookup has one search per tree level
plus the root coefficient search, and each search allows
`ceil(log2(C))+2` visits for `C` stored coefficients.

- `analyze` on length `N` visits `2*N-1` recursive nodes and computes
  two results per internal node. With rational data, a level's
  denominator uses at most the product of the leaves in its subtree.
  Integer data needs only the leaf width plus the level count. Depth
  bounds simultaneously live recursion temporaries.
- `sparse` validates sorted, distinct, in-range labels and copies one
  coefficient per input entry. Logical length does not drive a dense
  allocation or recursion for this route.
- `reconstruct` enlarges the live output in place, processing from
  right to left at each level. The forward level-boundary scan advances
  at most `C` times and has at most one failed boundary test per level.
  The reverse cursor can miss at each of the `N-1` internal nodes,
  and all nodes together take `2*(N-1)` child transitions. `point`
  performs one child transition per level and looks up only its path.
  Both widths must cover dyadic divisions and all distinct rational
  denominators on a root-to-leaf path.
- `threshold` can discard all non-root coefficients, adding one
  squared, dyadically weighted contribution for each discarded value.
  The previous error stays live until the replacement is ready. Its
  width and denominator must be included in the loss accumulation, and
  the keep mask and new field overlap. `error` copies the accumulated
  scalar, whose width is independent of the current coefficient width.

## S99 support queries

The variable structural debit counts every flat source entry plus every
direction entry for vector requests. For observation pairs it counts two
direction vectors. A stored observation has one extra scalar cell for the
support value, allowing the shadow to derive the direction length from
the payload metadata independently of the leading layout extent.

- `vertices` computes one direction dot product per supplied vertex and
  one maximum comparison per subsequent vertex. `bounded` instead uses
  the LP plan, whose work, width and scratch allowances must include
  feasibility and the optimal candidate search.
- `sum` and `hull` compare both directions before adding or choosing the
  scalar values, then copy the direction. Equality validation can scan
  all direction entries and rational comparisons can cross-multiply.
- `pullback` computes one direction dot product per linear column.
  `affine` additionally processes the translation column and checks the
  child direction and combines with its support value. The width
  `(2*d+1)*B+ceil(log2(d))+2` allows two operands per each of the `d`
  products, an inherited support scalar, and summation growth.
- `value` simply copies the stored scalar and inherits its coefficient
  width. It does not execute the direction-length debit.

Shared descendant arithmetic and storage tariffs, work scopes, and
allocation/emit behavior must be checked where those implementations
live. Fixture recount compares the price of observed events. The
analytic event limits govern other shapes, operand widths, and
branches.
