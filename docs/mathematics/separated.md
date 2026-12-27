# Separated and grouped functions

## S15 · Sums of products

A CP value stores factors in term, axis, coordinate order. Its value is the
semiring sum of the products of the selected local factors. Distributivity
allows the full sum to be calculated as the sum over terms of the products of
local sums. Contraction of two CP values similarly uses the products of local
pairwise sums. This takes `O(R S Σ d_i)` scalar operations for contraction,
without allocating an R S rank intermediate. Addition concatenates terms and
multiplication forms their Cartesian product, so rank growth must be checked
before allocation.

In a conditioned sum, each fixed axis contributes its selected factor.
Each free axis contributes the sum of its factors. Their product in
each term and the sum over terms give the aggregate without a separate
conditioned CP value. F03 uses this formula when the graph consumes the
conditioned value only through the sum. For interval inputs, the same
formula uses outward rounding and the final scalar is checked against
any requested width. The interval can differ from that of a separate
condition and sum because the order of interval operations differs.

For rational reductions, a common denominator is the product of the stored
factor denominators. Each expanded term replaces at most one denominator per
selected factor with its numerator. The remaining numerator growth is bounded
by the number of CP terms times the product of the axis arities. Contraction
uses denominators from both inputs, with separate copies when both operands
are the same handle. Expectation divides the contracted numerator by the
positive mass and bounds the widths of both reductions.

The polynomial-to-CP bridge places each monomial coefficient in the first
factor of its term. All other factors take values zero or one. Its width
bound therefore uses the coefficient slots and the multiplicity from local
sums. For rational inputs, the original term denominators supply a common
denominator. Adding or multiplying two certified values can use the product
of their two common denominators even when multiplication pairs every term.

## S16 · Repeated factors

A grouped product stores one local factor for a range of identical axes. Its
sum is the product of each local sum raised to the group's repeat count.
Evaluation from multiplicities and aligned contractions use the same identity.
Exponentiation by squaring needs O(log m) multiplications per power. The
coefficient bit lengths and any refusal at configured limits must also be
accounted for. Empty products equal one. Boolean AND is idempotent, so
positive Boolean powers can use the local result directly.

## S34 · Tropical minima

For min-plus CP, the minimum over all coordinates and terms is the minimum,
over terms, of the sum of each local minimum. Selecting a minimizing coordinate
for the winning term gives a witness. This does not give the maximum of the
function. Infinity is a separate sentinel, and no finite witness exists if
every term is infeasible.

## Imports and attributes

`function.cp@1` accepts `MeshCpI64Input` or `MeshCpInput`.
The explicit `function.cp@1/i64-input` selector accepts
`MeshCpI64Input` and stores a canonical `function.cp@1` value in Z.
`function.grouped_product@1` accepts `MeshGroupedProductI64Input` or
`MeshGroupedProductInput`. General inputs carry an explicit coefficient domain.
`function.cp_tropical@1` accepts `MeshTropicalI64Input`, or `MeshCpInput`
with the min-plus domain and individually tagged infinity values. All imports
copy their inputs. Ordinary CP domains are Z, N, Q, Boolean, intervals, and min-plus.
Tropical CP uses min-plus rationals and positive infinity. The CP-to-TT bridge
accepts Z, N, Q, Boolean and interval coefficients but excludes min-plus.

`function.evaluate` takes the U64_LIST attribute `indices` in axis order.
`function.condition` and `function.sum_conditioned` take U64_LIST attributes
`axes` (axis IDs) and `indices`, in matching order. `function.evaluate_counts`
uses U64_LIST `counts`, concatenated by group and coordinate. Tropical extrema
accepts `mode` of `min` or `min_with_witness`. The latter returns a tuple of
the minimum, zero-based term index, and coordinates. Ties select the earliest
term and then the earliest coordinate in each axis. For an infeasible function, `min` returns positive infinity
and `min_with_witness` returns `MESH_INVALID`. For `n` finite rational factors of width at most `b`,
one term can use the product of their denominators. Its numerator then fits
in `n*b + ceil(log2(n))` bits. An axisless term is a single scalar and keeps
its original width bound.

## Pullback through a binary control map

The `function.pullback` route accepts a binary CP observable and a validated
shared-control XOR map, in that order. It enumerates control and character
assignments and uses the finite Fourier identity for the control equality
indicator. It returns exact rational CP with rank at most R·4^k, rejecting
mismatched axes, nonbinary factors, unsupported domains, and bounds that do
not fit. The map's control matrix must have the full-rank certificate required
by its importer. For integer or natural source coefficients, each resulting
term has a single denominator dividing `2^k`. The reduction charges that
shared denominator once per operand. A point or block export visits one
coordinate per axis and sums at most one contribution per term for each
requested point. For rank `R` and `n` axes, at most `R max(n, 1)` coefficients
and their denominators enter the point bound. Work includes one validation
scan of the point coordinates.

## Grouped evaluation bounds

For grouped point evaluation, the counts for a group sum to its repeat count.
The result is the product of the selected factors with those multiplicities.
With coefficient width `b` and `n` logical axes, the numerator and denominator
each need at most `n b` bits. Products of signed units and zeros use one bit
at any repeat count. The work bound accounts for binary powering in each
factor slot. The stored descriptor size is independent of the repeat counts.
Boolean CP operations use one-bit coefficients. Enclosed CP operations retain
64-bit interval metadata through multiplication, conditioning and reduction.

## Probability weights

`distribution.normalize` and `distribution.expectation` certify
nonnegativity by checking every weight factor and require a strictly positive
normalizer. This is a sufficient condition. Some nonnegative functions with
negative factors are rejected. The former returns a CP value labelled as a
distribution, while the latter contracts weights and observable and divides by
the total. Integer operands are lifted exactly to rationals. The unit-mass
operation accepts the exact normalized result or an interval result carrying
Mesh's normalization certificate. Each normalized realization in that
interval has mass one, so a contraction encloses the expectation of the
original family. The certificate follows the normalization result, including
when several plan outputs share it. Ordinary expectation on a coefficient box
computes a positive denominator for that box.

## Dense certificates and bounded export

The bounded B15 export `array/row-major-i64` accepts U64 attributes `offset`
and `length` and evaluates only that block. It rejects out-of-domain indices,
non-integral entries, arithmetic range failures, and output-budget excess.
`function.dense_constant_certified@1` scans every supplied dense i64 value,
checks that all are equal, and builds a rank-one CP. A failed equality check is
not treated as approximate compression.

`function.dense_product_certified@1` accepts a signed i64 table and one supplied
CP term. It requires the dense entry count to equal the checked product of the
axis arities and compares each entry with the exact product of its selected
factors. Row-major decoding visits the last axis first. The sign and magnitude
checks allow `INT64_MIN` and account for a zero factor even when earlier
factors exceed the signed magnitude limit. Out-of-range final products are
refused. The verifier charges its table scan and copies only the validated
factors into `function.cp@1`. Validation takes `O(n² + (n+1)D + Σ d_i)`
fixed-width steps for `n` axes, arities `d_i`, and `D = ∏ d_i` dense entries.
