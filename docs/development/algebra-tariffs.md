# Algebra work bounds and benchmark recounts

The recount compares the next v2 debit with an independently computed
number of tariff units. It runs only in benchmark builds. A byte pass
costs one unit per group of four bytes, with a final partial group
rounded up. The operation bounds below refer to successful or
partially completed kernels. A validation failure can shorten a scan,
and a budget failure can stop before the next admitted debit.

## Variable debits

| Site | Recount |
| --- | --- |
| Expression tape allocation | Multiply the requested cell count by the size of the cell. Each byte is cleared once at this site. |
| HVP allocation | Four numeric cells per expression node, measured in bytes. |
| Dense polynomial setup and reset | Count cells from the scratch allocation for setup and from the span traversed by reset. Setup includes a byte pass. |
| Dense vector publication | Divide the output payload extent by one ID plus one numeric cell. This counts the ID writes. |
| Product tree and jet publication | Divide the payload extent by a numeric cell. Every cell can be visited by destruction. |
| Jet composition | Count one visit per scratch cell. Charge one byte pass before initialization and two before the copy and clear in a Horner step. |
| Jet derivative and basis generation | Count the four-byte groups in a row of exponents. Generation charges an additional visit for each row after the initial zero row. |
| CP evaluation and two-input transforms | The validated index list has one entry per axis. Addition and multiplication separately debit a one-unit setup plus one shape comparison per input axis. |
| CP distributions | Validation charges one setup, each weight axis and every declared weight factor slot. Normalize also charges one release visit per output factor slot and one byte pass over its axis IDs and arities. |
| Tropical witness replacement | Copy exactly one coordinate per axis. There are two four-byte groups per coordinate. |
| Sparse univariate import | The checked term payload capacity is the number of input terms to validate. |
| Chebyshev evaluation and quadrature | The total payload extents of the two vectors determine the number of explicit entries to scan. |
| Contraction | Input vectors contribute one visit per entry. Each monomial row and each matrix output row contributes a square of the dimension. |
| Taylor advance | Each requested step and the initial pass cost the combined input length times 32 for a constant field and 128 for a longer field. |

## Dense arithmetic routes

These bounds multiply scalar-operation counts by the width-dependent
tariff. The live envelope includes the payload, owned coefficient
storage, and scratch. The structural budgets also cover probe work,
cell visits and byte passes. The paths in `src/specialists/algebra/s76_multipoint.c`,
`src/specialists/algebra/s77_series.c`, `src/specialists/algebra/s78_reconstruction.c`,
and `src/specialists/algebra/s79_jet.c` are detailed below.

- **S76 tree build** splits a degree-`n` tree into floor and ceiling
  halves until each leaf is degree one. The sum of the products of
  child degrees is `n(n-1)/2`, since each pair of leaves has a unique
  lowest common ancestor. The remaining convolution terms and all
  stored coefficients contribute at most linear work per level.
  All `2n-1` nodes include a monic coefficient.
- **S76 tree evaluate** uses monic remainders. Reducing a parent of
  extent at most the parent degree at its children takes at most
  twice the product of their degrees in coefficient updates, plus
  linear copies and visits. Scratch along the active path is less
  than `3n` cells.
- **S76 tree interpolate** adds a derivative evaluation, an `n`-element
  weight vector and the upward recombination. Recombination again
  charges for pair products at their lowest common ancestor. The
  probe doubles the base operation count and keeps `4n` scratch cells.
- **S77 series add** makes one sum per cell. **Multiply** visits
  `n(n+1)/2` admissible pairs, using up to a product and an addition
  per pair. **Reciprocal** doubles the known prefix and computes two
  high-band products at each step. Each high band is computed once,
  so the same quadratic envelope and a linear setup cover the bands.
  **Log** adds the derivative product and integration to reciprocal.
  **Exp** uses one recurrence over the triangular pairs and an initial
  linear preweighting. Their operation envelopes are respectively
  `n`, `n(n+1)`, `n(n+1)+4n`, `2n(n+1)+6n`, and `n(n+1)+4n`.
- **S79 jet build** copies `n` coefficients, where `n` is the
  number of monomials through order `p` in `d` dimensions.
  **Add** makes one sum per coefficient. **Multiply** and **reciprocal**
  consider at most `n²` pairs with at most four scalar calls each.
  Reciprocal coefficients through degree `p` can use the denominator
  `A[0]^(p+1)` for an input represented as `A/D`.
  **Compose** uses the same pair bound in at most `p+1` Horner
  stages, with each sum bounded by `n` terms. For these three routes,
  index work per pair includes a scan of `d` coordinates and up
  to `d` suffixes, each requiring at most `min(p,d)` binomial
  recurrence steps. A nonzero exponent at the last coordinate can
  make every suffix nonzero. **Derivative**
  advances at most `n` basis elements and applies up to `p`
  derivative factors to the selected coefficient. It keeps one
  `d`-coordinate row.
- **S78 `signal.convolve_p2013265921` and `signal.convolve_p1811939329`** pad to the first power of
  two `N` covering the result. A pass uses two forward transforms
  and one inverse, each with `N/2` butterflies per stage. The
  separate linear terms cover conversion and pointwise products.
  **`signal.convolve_integer`** uses both passes and combines their residues
  within the output width checked by the probe. All three routes
  reuse three length-`N` word buffers.

## Separated and tropical routes

Let `r` and `s` be the input ranks, `a` the number of axes, and
`S` the sum of arities, using a single scalar slot when there are
no axes. The registrations are in `src/specialists/algebra/separated_module.c`.
The transform and distribution kernels are in `src/specialists/algebra/s15_separated_functions.c`.
The other reduction kernels are in `src/specialists/algebra/s16_grouped_products.c`
and `src/specialists/algebra/s34_tropical.c`.

- **S15 evaluate** validates `a` supplied indices and reads one
  entry per row and axis. **Sum** and **sum conditioned** read at
  most `S` entries per row. Conditioning can only shorten the
  reduction once the selected axes have been validated.
  **Contract** visits each of the `r*s` row pairs for at most
  `S` factor products and reductions. A local sum or dot product
  combines into one row product in each case. The basic reduction
  probe allows `4*p*(S+a+2)` scalar calls for `p` row or row-pair
  visits, substituting `a+2` for the axisful evaluation path.
- **S15 condition** copies at most `r*S` factors and folds one
  selected factor per removed axis into each row. **Add** writes
  `r+s` rows. **Multiply** writes `r*s` rows, each with up to
  `S` scalar products. **Control pullback** visits each allowed
  control context per source row and writes at most one row of
  the declared stride for each such pair, including the masking
  of fixed axes.
- **S15 normalize** checks all weight slots, computes row masses
  and divides the first axis's factor table in each row, or the
  single scalar for an axisless row. The other factors are copied.
  **Expectation** computes the weight mass and the paired
  contraction, with up to `r*s` row pairs. **Unit mass expectation**
  uses the same paired limit and skips the mass reduction. The
  validation reservation still covers the declared weight slots.
  Each mass row allows `S+2a+2` scalar calls, and each paired
  row allows `2S+2a+2`. The probe adds one initial scalar call
  per reduction and separate validation, result and structural visits.
- **S16 grouped sum** reduces the stored entries of each group
  and raises its reduction to the multiplicity. **Evaluate counts**
  raises each selected entry to its supplied count. **Contract**
  adds one local multiplication for each paired stored entry before
  raising the reduction. A binary power needs at most two calls
  per bit of its multiplicity or count, bounded by the bit length
  of the logical axis count.
- **S34 tropical evaluate** takes one entry per axis per row.
  **Extrema** scans up to `S` entries per row, sums the local
  minima and updates the winner at most once per row. For a witness
  each replacement copies one coordinate per axis. **Condition**
  shares the S15 condition row and factor bounds. In a tropical
  row the denominator may use at most one selected denominator per
  axis, plus numerator headroom for the row sum.

## Expression, sparse, and certificate routes

The expression routes are in `src/specialists/algebra/expression_module.c`
and `src/specialists/algebra/s86_hvp.c`. The sparse polynomial routes
are registered in `src/specialists/algebra/polynomial_module.c` and
run through `src/specialists/algebra/s25_univariate.c` or
`src/specialists/algebra/s26_continuous.c`.

- **S45 expression evaluate** walks the DAG in node order and
  stores one primal per node. **Directional derivative** stores
  one primal and one tangent per node and propagates a seed along
  each operand edge. **S46 gradient** and **VJP** store primal
  and adjoint arrays, traverse edges in reverse order and
  publish one derivative per input slot. VJP uses its scalar seed,
  including the interval seed in the interval registration.
  The expression metadata bounds edge arithmetic including
  powers. **S86 HVP** also differentiates the adjoint tape and
  stores four cells per node. The bound includes four times the
  general expression arithmetic envelope or the tighter unit-power
  branch.
- **S25 evaluate** in either numeric domain has at most one
  sparse-Horner update per term and powers whose exponent gaps are
  bounded by the declared maximum exponent. **Integral** in either
  domain allows two evaluations and divides each term by its new
  exponent. For `t` terms and exponent bound `e`, evaluation
  allows `1+t*(2*bit_length(e)+5)` scalar calls, with a smaller
  unit-point branch. Integration increases `e` by one and doubles
  the per-term power allowance before adding division and difference
  work. **Derivative** needs one scaled coefficient per surviving
  term. **Add** merges the two sorted term streams with at most
  `a+b` visits. **Multiply** produces at most `a*b` candidates.
  Inserting one can scan and shift the entire candidate prefix,
  giving up to `(a*b)²` term visits and moves.
- **S26 CP evaluate** makes one local polynomial evaluation per
  factor with one rank product per row. **Integral** uses two
  local antiderivative evaluations per factor before the same
  rank reduction. **Derivative** changes one axis factor per
  row. **Add** copies both lists of rows and **multiply** forms
  a row for each input row pair. The local sparse-product and
  coefficient-width derivations are in
  [Polynomial and contraction work bounds](polynomial-work-bounds.md).
- **S84 Chebyshev evaluate** validates one header and `n`
  center/radius pairs. Validation and Clenshaw recurrence each have
  constant work per pair, including a constant-size tail and result.
  **S96 quadrature integrate** validates that same sequence per
  factor, uses at most `n/2` even moments per local integral and
  at most four endpoint products per interval multiplication.
  The shared probe in `src/specialists/algebra/s84_chebyshev.c`
  budgets `18n+32` scalar calls per factor. The integration path
  is in `src/specialists/algebra/s96_quadrature.c`.
- **S87 implicit directional** streams each sparse row for
  each Jacobian direction and one right-hand-side direction.
  A degree-`d` term depends on at most `min(d, dimension)`
  coordinates. The augmented elimination updates at most a
  square of entries per pivot, followed by a quadratic residual
  check. Separate coefficient widths cover streamed polynomial
  arithmetic and elimination minors. The probe in
  `src/specialists/algebra/s87_implicit.c` allows
  `2n³+8(n²+n)` solve calls for dimension `n`.
- **S97 contraction enclose** and **point** process the same
  monomial rows, endpoint pairs and preconditioner. The Jacobian
  evaluation processes each monomial for every direction. Multiplying
  square matrices uses at most `n³` scalar products, and each
  certificate performs a quadratic check before publishing `2n`
  endpoints or `n` point coordinates. The probe in
  `src/specialists/algebra/s97_contraction.c` allocates
  `n²*(6n+24)+20n` matrix and endpoint calls in addition
  to the monomial work. The denominator-width
  argument is in [Polynomial and contraction work bounds](polynomial-work-bounds.md).
- **S98 Taylor advance** in `src/specialists/algebra/s98_taylor.c` reserves structural work for an initial
  pass and each requested step. The constant-field branch skips
  convolution. For the other branch the arithmetic ledger charges
  the actual scalar operations up to the admitted arithmetic allowance,
  which can be set explicitly by the caller. A budget failure can
  therefore precede the full requested step count. The live bound
  separately reserves `32 + STRIDE*n` numeric cells for the
  scratch and the rolling state.

## Boolean polynomial and Walsh routes

Write `a` and `b` for term counts and `w` for the number of packed
words in a support. One support comparison visits at most `w` words.
The registration and probe paths are in `src/specialists/algebra/symbolic_module.c`.
The kernels are in `src/specialists/algebra/s23_boolean_polynomial.c`
and `src/specialists/algebra/s24_walsh.c`.

- **S23 Boolean evaluate** and **S24 Walsh evaluate** visit each
  support. Boolean evaluation may reject a term on the first
  absent coordinate. Walsh evaluation determines the parity of its
  support intersection with the point. Each surviving term
  contributes at most one signed coefficient to the result.
  For `a` terms on `n` axes the probe allows `3a+4` scalar calls
  and `16(a+1)n` structural units.
- **S23 Boolean add** admits at most `a+b` insertion candidates.
  **Partial** emits at most `a` candidates after testing the
  differentiated axis. A candidate can compare against the entire
  prefix, yielding a bound of `(cap+1)^2*(w+2)` visit and scalar
  units before the width multiplier. **S23 Boolean multiply** and
  **S24 Walsh multiply** emit at most `a*b` candidates. Their
  supports use union and symmetric difference respectively.
  Candidate sorting and collision reduction cover at most that
  many terms. Over Q a shared product of the input denominator
  bounds covers every collision, with one extra product denominator
  allowed during the unreduced addition.
- **S23 expectation** multiplies each term by its support
  probability before it accumulates into the mean. **Box integral**
  scans the declared axes and contracts each supported monomial
  with its local moments. With `a` terms on `n` axes, there are
  at most `a*n` contributing factors plus the axis preflight.
- **S24 sum** uses the constant support and multiplies its
  coefficient by the cube cardinality. **Inner mean** makes at
  most `a+b` sparse merge steps, with up to `min(a,b)`
  scalar product contributions. **Laplacian** and **inverse**
  weigh each term by its support degree or its reciprocal,
  allowing two scalar calls per term and constant setup.
  **Noise** uses one power and one coefficient multiplication
  per term. Binary powering reads at most the bit length of the
  degree in exponent steps.
- **S24 pullback** generates at most one mapped support per
  term. It scans the affine outputs and XORs at most one input
  row per active coordinate. For input degree `k` and affine
  output count `n`, this gives at most `a*(n+k*w)+n` structural
  steps before sorting and merging the `a` candidates.
- **B07 Boolean to Walsh** and **B08 Walsh to Boolean** expand an
  individual support of degree `k` into at most `2^k` subsets.
  Sum the expansions over all supports for the checked candidate
  capacity. Sorting and collisions process that capacity.
  **B09 Boolean to CP** generates at most one separated row per
  monomial and initializes at most two entries per axis in each row.

## Coverage limits

The benchmark recounts apply to the sampled variable debit sites.
They do not establish that a route samples every branch or that
every structural instruction has a separate debit. Some import and
certificate-only debit sites are outside the sampled inventory.
