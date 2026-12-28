# Linear specialist structural tariffs

Let `B(x) = ceil(x/4)` for a byte traversal of `x` bytes. Scalar calls
have their own debits and width-dependent prices. These recounts inspect the
layout, operands, or allocation at the point of the structural gate. The
gate can refuse before visiting those items, so the recount includes cleanup
or reserved work already covered by that gate.

## Tensor routes

Each tensor scratch array has an initialization pass of `B(b)` units and
an ownership pass of `b/sizeof(MeshNum)` units, where `b`
is its allocated size. Both arrays pay separately. The largest local state
fits in the product of the operand rank ceilings. A single-train state
needs one slot per outgoing or incoming bond. A two-train or bra–operator–ket
state needs one slot per pair or triple of bonds. The incoming bond products
count the slots cleared before switching scratch arrays.

Write `V` for the planner's bound on compatible cell visits over all
cores. Every bond and physical extent is positive, so each departing state
slot and nested loop prefix maps into at least one innermost visit. For a
single train evaluation only one physical coordinate is selected per
core. Unconditioned sum includes every coordinate. Conditioned sum adds a
selection-table fill of one slot per axis and may compare every requested
fixed axis against all train axes. The planner's selection allowance
covers both scans and storage. A train contraction allows 20 structural
units per visit and 14 per axis, in addition to the two scratch passes
described above. For the operator transfer the compatible visit count
pairs matching row and column positions with all local bond triples. The
bound prices the seven nested prefixes and departing bond against those
visits. An empty train takes the scalar path and has one stored number.

For tensor distribution normalization, the output gate scans the number
of physical core slots, or one scalar for zero axes. It copies two
axis-length arrays and one rank array of length axes plus one, at the byte
tariff. Validation can read every input cell and the two trains can
compare all their axis labels during expectation. Mass visits one input
cell at a time. Expectation adds a paired transfer at compatible physical
coordinates. The final divide or copy is separate from the output gate.
The transfer and scalar-width proof is in `docs/development/tensor-work-bounds.md`.

Tensor producers that publish measured coefficient bounds visit exactly
the number of output coefficient slots in their constructed shape. The
bound must include the full publication scan even if the arithmetic
produces all zero cells.

## Rounding

Identity rounding retains its input. For nonidentity rounding, let `r`
be the input rank ceiling and `c_i` the number of cells in core `i`.
The floating envelope contains `r c_i` units for work proportional to
core entries and `r^3` units for work on its square bond matrix. The
gate prices these envelopes at 4096 units each. Summing gives
`4096(r C + n r^3)` for `C = sum of c_i` across `n` cores. Rank
truncation can reduce the executed work but leaves this precharge at the
input envelope. The planner reserves this entire gate. It additionally
covers float conversion per input cell and the three exact paired
contractions. Each contraction performs two multiply-accumulate sweeps per core.
Each sweep has at most `C*r` iterations over the train because the
candidate's local ranks and coefficient count are bounded by the input's.
Thus each contraction takes up to `2*C*r` accumulations. Each
accumulation invokes a multiply and an add. The planner's
`16*C*r + 16` scalar allowance covers `12*C*r` calls for the three
contractions plus setup and the final error calculation.
The exact width includes the common product of input denominators and
one power of `2^32` per rounded core.

## Dense and structured routes

- Projection uses one unit per output ID, `B(r sizeof(MeshNum))`
  for clearing the column buffer initially, one unit for the start of
  each column and `r` for clearing it, then two units per output slot
  for measuring the projected result. Here `r` is the basis column count,
  `n` its row count and `m` the input panel column count. Orthogonality
  checks at most `r*(r+1)/2` inner products of length `n`. The accumulation
  uses `m*r` inner products of length `n` and at most `m*n` inner
  products of length `r`. The residual route uses the loss
  calculation in place of output IDs and publication. The dense entry
  walk pays two per slot and each dot iteration pays three before the
  separately metered multiply and add.
- The Sylvester preparation gate counts three `a × a` matrix
  blocks and `a` eigenvalues. Solving counts `a*b` output entries.
  Preparation checks two dot pairs per entry of the square blocks.
  Solving applies both bases and both inverse bases to the rectangular
  array, using at most `2*(a+b)*a*b` dot iterations in addition to the
  `a*b` spectral divisions and their denominator sums.
- Quadratic verification visits an `n × n` Hessian, `n`
  linear coefficients, `m` rows of length `n+1`, and `n+m` witness
  entries. The Schur elimination touches fewer than `n^3` cells, and
  the objective and KKT dot products visit at most the input matrix and
  constraint extents. Proximal verification visits two entries per
  point and one full fixed-stride tuple per piece. Ordered joins and
  ordered point traversal keep the number of evaluations linear in the
  piece count plus the point count, which the input shape bounds by the
  piece count.
- H-matrix gates price each packed coefficient at 16. An application
  uses the input coefficients. Construction uses the new payload's
  coefficient area, computed by removing the instruction suffix. Leaf
  construction copies its factors, and composition copies both
  operands' coefficient areas. Application visits each primitive
  coefficient at most once in the instruction walk.
- Banded solve's scratch gate prepays `B(b)` for zero-fill and one
  cleanup visit per numeric slot. The forward and backward passes
  visit at most one temporary slot per row in each direction. The
  tridiagonal scalar count and widths are derived in
  `docs/development/linear-discrete-work-bounds.md`.
- A grounded network reserves 64 units for each free vertex and the
  omitted anchor. A source/sink pair or supplied load generates one
  right-hand side with one slot per free vertex. The supplied load's
  validity and the energy calculation use at most the full vertex
  count. The factor solve uses the separately planned LDLT bound.
- A pivot swap in the small dense solver visits one matrix cell in
  each column. Across the whole solve there are at most `n-1` swaps
  and `n*(n+1)/2` pivot candidates. Forward elimination and backward
  substitution have at most cubic and quadratic scalar counts,
  respectively.

## Optimization and model reduction

The LP pure box gate reserves 12 units per coordinate. Otherwise, for
`d` variables and `R` rows, there are `choose(R, d)` bases. The
counter updates at most `d` times. The smaller Euclidean operand
halves every two remainder steps, so a word of `w` bits gives at most
`2*w` iterations charged at three units each, plus twelve units per
update. The independent gate recount cancels the recurrence denominator
against the previous binomial coefficient before dividing the next
factor. For each basis, reserve `2*R*(d+1)` units for checks,
`2*d*(d+1)^2` for the augmented solve, and `4d+4` for objective
and basis bookkeeping, plus the initial problem cell traversal. Singular
bases, early rejected constraints and a failed gate only shorten the
execution. Both route outputs share this envelope. The scalar operand
width and output admission are described in
`docs/development/linear-discrete-work-bounds.md`.

Reduced-model construction prepays 32 units for each stored cell,
including the defect cell, and for each of `r` visits per sparse entry
in A and V and twice per sparse entry in W. The model stores two
`n× r` projections and an `r× r` reduced operator.
Evolution counts `n+r` initial visits and `r^2` per requested step.
The lift adds `n*r` visits once. The certificate adds `n*r` at each
level including level zero. The reduced state alone adds no lift.
The traversal price is again 32 per visit, plus the bytes of the two
`r`-cell scratch arrays. The planner adds separate scalar work for
up to eight calls per accounted visit and reserves output storage.

## Registry cross-check

The 29 specialist IDs registered in `src/specialists/linear` are listed
below with their operation IDs. S16 is registered in the separated algebra
module and included here because its grouped contractions feed the same
linear workflow. B05 and B06 are implementation IDs on the S18 and S19
signatures. B11 is the grid-to-Kronecker entry into the linear matrix
family.

| Specialist | Registered operations | Work envelope and source |
| --- | --- | --- |
| S16 grouped products | `function.sum`, `function.evaluate_counts`, `function.contract` | A binary contraction pairs left and right terms. Each pair visits the represented groups and their counts. Repeated powers use binary powering, with at most two products per exponent bit. Price the group and term scans plus the multiplication envelope at the planner's lifted width. See `src/specialists/algebra/s16_grouped_products.c` and `src/specialists/algebra/separated_module.c`. |
| S17 Kronecker | `linear.apply`, `linear.compose`, `linear.trace`, `linear.transpose`, one `linear.contract_applied` signature | Apply or compose visits each compatible local factor product. A term pair can enumerate the full local row, shared-index and column extents, with two arithmetic calls per multiply-accumulate. Transpose copies each factor cell once. Trace visits the factor diagonals, multiplies those local traces inside each term, then sums terms. Applied contraction may visit every triple of terms and compatible local coordinates. See `s17_kronecker.c`, `s19_matrix_product.c` and `tensor_module.c`. |
| S18 tensor train | `distribution.normalize`, `distribution.expectation`, `function.evaluate`, `function.sum`, `function.sum_conditioned`, `function.condition`, `function.add`, `function.multiply`, `convert.tt`, `function.contract` | The transfer and normalization bounds are above. Condition scans selected axes and can contract each selected core across its local bond pairs. Addition builds direct-sum internal bonds and fills the enlarged core storage. Multiplication pairs both local bonds at every shared physical coordinate. B05 embeds CP factors on term-index diagonals, with rank at most the term count and one output slot for each left bond, coordinate and right bond. The bound includes the full zero-initialized core size even when few diagonal positions are populated. See `s18_tensor_train.c` and `tensor_module.c`. |
| S19 matrix products | `linear.contract_applied`, `convert.mpo`, `linear.apply`, `linear.compose`, `linear.transpose`, `linear.trace` | Each binary output core can visit every compatible local pair of operator/train cells. Product bonds multiply the input bond extents. Trace sums matching row/column coordinates and contracts the ranks. Transpose copies all coefficients with swapped physical indices. B06 embeds each Kronecker term on matching term bonds, so admission must count the entire output operator core, including unused bond pairs. See `s19_matrix_product.c` and `tensor_module.c`. |
| S20 low-rank matrices | `linear.apply`, `linear.transpose`, `linear.add`, `linear.compose`, `linear.trace` | For rows m, columns n and rank r, apply uses the two factors at a cost proportional to (m+n)*r. Transpose exchanges factor roles and copies their cells. Addition concatenates factors at rank at most the sum of ranks. Composition uses the shared extent k for a cross-factor product of size r_left*r_right, at k multiply-accumulates per cell, plus the output factor construction. Trace evaluates each of the r rank-one diagonal sums. See `s20_low_rank.c` and `matrix_module.c`. |
| S21 CSR | `linear.apply`, `linear.transpose`, `linear.add`, `linear.compose` | Apply processes every stored entry and initializes one result per row. Transpose counts destination row lengths before scattering every entry. Addition merges the sorted columns in each row, consuming at least one entry per iteration. In composition let A and B be the left and right nonzero counts. Active rows P are at most min(rows,A), and active columns Q are at most min(columns,B). There are at most min(A*Q,B*P) matched products and at most P*Q candidate output slots. Each product can inspect Q accumulator positions and requires a multiply and an add. Row sorting can use up to P*Q*floor(Q/2) adjacent swaps across all rows. See `s21_sparse.c` and `matrix_module.c`. |
| S22 banded | `linear.apply`, `linear.transpose`, `linear.compose`, `linear.solve_tridiagonal` | Apply visits at most n*w stored band slots. Transpose visits the same storage and swaps lower and upper widths. Composition can visit n*w_left*w_right combinations. Tridiagonal solve uses the forward/backward and scratch bounds above. See `s22_banded.c` and `matrix_module.c`. |
| S28 Woodbury | `system.solve_updated`, `system.observe` | The two observe signatures and the solve both form a rank-sized correction to the diagonal solve. Rank r and dimension n give at most n*r*r terms in forming the correction matrix and cubic work in the small solver, followed by n*r reconstruction and the observation dot when requested. See `s28_woodbury.c` and `structured_numeric_module.c`. |
| S40 interpolation | `polynomial.interpolate`, `polynomial.evaluate`, `polynomial.to_monomial` | The interpolation table has n*(n-1)/2 divided differences. Evaluation can scan all n stored Newton coefficients for a supplied point, including the two evaluation signatures. Converting the Newton basis expands at most n coefficients at each of n stages. See `s40_interpolation.c` and `structured_numeric_module.c`. |
| S41 transforms | `spectral.ntt`, `signal.convolve` | A radix-2 transform on padded length N visits N/2 butterflies per stage for log2(N) stages, with permutation and scalar setup. Convolution additionally transforms both inputs, multiplies N pairs pointwise and applies the inverse transform. See `s41_convolution.c` and `structured_numeric_module.c`. |
| S43 bounds | `bounds.intersect`, `bounds.dot`, `bounds.affine`, `bounds.endpoint`, `bounds.is_empty` | Intersection and affine updates may visit both endpoints for every component. Dot uses the interval product envelope once per paired component and adds the resulting intervals. Endpoint extraction and emptiness inspect the requested result extent or traverse the represented intervals. See `s43_bounds.c`. |
| S50 ridge | `optimization.ridge_solve`, `optimization.loss` | For n observations and r columns, forming the regularized Gram matrix visits up to n*r*r products, the rank-sized solve is cubic, and prediction/residual work is linear in n*r. Both loss signatures account for their prediction or supplied residual traversal. See `s50_ridge.c` and `structured_numeric_module.c`. |
| S64 blocks | `linear.block_apply`, `linear.solve`, `linear.block_trace`, `linear.determinant` | Apply visits all block cells. Solve admits the sum of the diagonal block solve costs and, where applicable, updates from off-diagonal blocks. Trace visits the diagonal block diagonals. Determinant multiplies the diagonal block determinants, with the determinant cost bounded separately by each block size. See `s64_blocks.c` and `exact_module.c`. |
| S66 elimination pattern | `linear.elimination_pattern`, `linear.describe_pattern` | Elimination joins each pivot's remaining neighbors into a clique. The pair count is bounded by the sum of squares of the remaining degrees, with a separate allowance for scanning and emitting the filled pattern. Description visits the stored pattern. See `s66_pattern.c` and `exact_module.c`. |
| S67 LDLT | `linear.ldlt`, `linear.solve` | Factorization scans fill columns and their possible shared predecessors. The filled-column degree squares bound update visits. The solve makes a forward pass and a backward pass through the stored triangular factors plus one diagonal division per row. See `s67_ldlt.c` and `exact_module.c`. |
| S68 verified QR | `linear.qr_factor`, `linear.qr_apply`, `linear.qr_transpose`, `linear.qr_solve`, `linear.qr_norms` | Factorization can apply every scheduled rotation to the full affected row suffix. Applying Q or its transpose traverses the stored rotations in the corresponding order. Solve also back-substitutes through the triangular factor. Norm extraction scans its stored certificate entries. See `s68_qr.c` and `verified_module.c`. |
| S69 CG | `linear.cg` | Per requested iteration the worst case includes one sparse matrix-vector pass and a fixed number of full-vector dots and updates. Include the initial residual and vector workspace. Early completion shortens the run. See `s69_cg.c` and `verified_module.c`. |
| S70 GMRES | `linear.gmres` | Each restart cycle at depth m includes m sparse passes plus residual initialization and up to m*(m-1)/2 previous-vector projections. Reorthogonalization doubles those projections. Multiply the full cycle envelope by the requested cycle count and retain the basis vectors. See `s70_gmres.c` and `verified_module.c`. |
| S71 Bareiss | `linear.solve`, `linear.determinant` | The fraction-free update visits each trailing matrix cell at most once per pivot, giving a cubic factorization ceiling. Solve adds transformations of the right-hand side and back substitution. Numeric width depends on minors and temporary products before exact division. See `s71_bareiss.c` and `exact_module.c`. |
| S72 Schur | `linear.condense`, `linear.schur_solve` | Condensation applies the stored coupling and eliminated-block solve to the right-hand side. Full solve additionally solves on the retained block and recovers eliminated coordinates. The bound includes each invoked factor solve and full coupling traversal. See `s72_schur.c` and `exact_module.c`. |
| S73 Sylvester | `sylvester.prepare`, `sylvester.solve` | See the square spectral checks and rectangular basis passes above. |
| S74 inverse certification | `linear.certify_inverse` | Certification traverses the supplied inverse approximation and matrix when forming residual information. Charge two scalar steps per stored matrix-vector term, three per compatible inverse/matrix product term and twelve per row for the norm and certificate scans. Any failed certificate can shorten the computation. See `s74_inverse.c` and `verified_module.c`. |
| S75 network | `network.potential`, `network.energy`, `network.resistance` | See the grounded load scan and S67 solve above. Energy and resistance contract the solved potential with the supplied load or source/sink pair. |
| S81 rounding | `rounding.compress`, `rounding.train`, `rounding.error` | See the floating envelope and three exact transfers above. Train extraction retains the stored train. Error extraction copies one scalar at its certificate width. |
| S82 hierarchical matrices | `hmatrix.dense`, `hmatrix.factor`, `hmatrix.hstack`, `hmatrix.vstack`, `hmatrix.add`, `hmatrix.multiply`, `hmatrix.matvec` | See the packing and instruction-buffer traversal above. Multiplication adds an intermediate vector at the shared dimension while concatenating both instruction streams. |
| S83 projection | `projection.apply`, `projection.residual` | See the basis checks, column passes and result charges above. |
| S85 reduced models | `reduced.build`, `reduced.state`, `reduced.lift`, `reduced.error` | See the model cell and evolution traversal derivations above. |
| S88 quadratic | `quadratic.optimality` | See the Hessian, constraints and witness scans above. |
| S89 bounded LP | `lp.maximize`, `lp.value` | See the pure-box and exhaustive-basis envelopes above. |
| S90 proximal | `proximal.solve` | See the piece and point scans above. |

B11 `linear.to_kronecker` is registered as S47 in
`src/specialists/fields/grid_module.c`. Its stored factors encode the
per-axis stencil and identity factors. Count each output factor's full
local matrix extent, including explicit zeros, instead of multiplying
all coordinate extents into a global dense matrix. For n axes and D total local dense cells per term, the bound
counts n*D output cells for the Kronecker sum. Stencil accumulation adds
at most the sum of axis lengths times the largest tap count. B10 `convert.cp` is the corresponding S48 separated-field
producer in the same registry. It visits the stored per-axis factor
extents and accounts for the CP output shape.

The registry cross-check establishes coverage of dispatch and dimension
arguments. These envelopes do not establish independent measured tariff
coverage for routes absent from the observed site list or prove all
shared scalar constants at each signature.
