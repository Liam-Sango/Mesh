# Spectral solves, compression and reduced models

These operations use existing rational inputs. For a dense matrix, import
a `vector.number@1` in domain Q with consecutive labels starting at zero.
Store rows consecutively, with no padding. All dimensions and step counts
below are U64 attributes. Read dense outputs with `vector.entry`.

| Goal | First operation | What to check |
| --- | --- | --- |
| Solve a matrix equation repeatedly | [S73](../specialists/S73.md) | Spectral separation |
| Shrink a tensor train | [S81](../specialists/S81.md) | Squared Frobenius loss against this input |
| Combine dense and factored blocks | [S82](../specialists/S82.md) | Ordered dimensions and total stored factors |
| Assess a proposed column space | [S83](../specialists/S83.md) | Orthogonality and squared residual |
| Lift a reduced trajectory | [S85](../specialists/S85.md) | Initial error and accumulated infinity norm bound |

The exact guarantee describes the result of each request. For example,
an exact squared error can accompany an approximate tensor. Work and memory
admission include rational widths. A mathematically valid problem can exceed
a context budget or the range of a checked size calculation. The bounds below
count scalar operations before accounting for limb costs.

## S73 · Diagonalized Sylvester solves

To prepare an order n operator, call `sylvester.prepare` with `size = n`
and one vector containing, in order, A, U, its supplied inverse and the
eigenvalue list λ. The three square matrices and n eigenvalues occupy
3n² + n entries. Mesh verifies U U⁻¹ = I and A U = U diag(λ) over Q.
The returned `linear.spectrum@1` retains the input. Prepare the right
operator B in the same way, using basis V and eigenvalues μ.

For AX + XB = C, call `sylvester.solve` with the two spectra in that order
and the a × b right side C, where a and b are the respective orders.
It computes D = U⁻¹ C V, divides Dᵢⱼ by λᵢ + μⱼ and transforms back with
U on the left and V⁻¹ on the right. This follows by multiplying the equation
on the left by U⁻¹ and on the right by V. Invalid algebraic witnesses and
zero spectral sums return `MESH_GUARANTEE`, even if the corresponding
right side is zero. The result is a row-major rational vector.

For A = [[1,1],[0,2]], use [1,1,0,2, 1,1,0,1, 1,−1,0,1, 1,2].
For B = [1] use [1,1,1,1]. With C = [1,1]ᵀ the solution is
[1/3,1/3]ᵀ. Preparation costs O(a³ + b³). Each solve takes
O(ab(a + b)) operations and two ab-cell scratch matrices, without storing
an ab by ab linear system. Reuse each prepared spectrum across right sides.

## S81 · Tensor-train rounding with error

Pins are `S81.rounding.<name>.v1`. The exact Q contract covers the returned coefficients
and the measured squared error. The smaller tensor is an explicitly requested
approximation.

* `rounding.compress(A, limit)` takes a Q `function.tt@1`, a nonnegative
  `scalar.rational@1` absolute **squared** Frobenius tolerance and the positive U64
  attribute `rank`. It returns an opaque `tensor.rounding@1` retaining the output train
  and its error. When all bond ranks already fit, it retains A unchanged with zero loss,
  including scalar trains.
* `rounding.train(result)` returns the Q train with the original axis IDs and arities. All
  bonds are at most the requested rank. Each call to compress measures loss against its
  own input.
* `rounding.error(result)` returns the exact Q squared Frobenius distance between A and
  the stored output. Neither accessor takes attributes.

The proposal uses right-to-left modified Gram–Schmidt on rows, absorbing triangular
factors into the preceding core. A left-to-right one-sided Jacobi SVD uses up to 32 sweeps
per bond and keeps the leading columns up to the rank and row limits. Singular values and
right vectors propagate into the next core. The candidate cores are rounded to signed
64-bit multiples of 2⁻³² (nearest, ties away from zero). Out-of-range conversions or
nonfinite results can return `MESH_RANGE`. This fixed grid and the finite sweeps limit
proposal quality. There is no optimal-rank or convergence claim.

For stored candidate B, three exact inner products give ⟨A,A⟩ + ⟨B,B⟩ − 2⟨A,B⟩. This
includes truncation, numerical and storage errors together. `MESH_GUARANTEE` rejects
excess loss without publishing a candidate. A rejection does not establish infeasibility.
Each transfer propagates E as the sum of A[x]ᵀ(E B[x]) over physical coordinates. With n
cores, maximum arity d and supplied maximum rank r, total scalar work is O(ndr³) and
storage O(ndr²), without dense expansion. Admission separately allows rational widths from
clearing all input denominators and one 2³² factor per rounded core. Conservative work
bounds can require increasing the default work budget.

For diag(1,3) the rank-one result retains 3 and reports loss 1. For the symmetric
two-by-two matrix with diagonal 3 and off-diagonal 1, the ideal squared tail is 4. The
stored candidate has all entries 576460752312515625/288230376151711744, so tolerance 4
fails and 5 succeeds. The benchmark uses diag(2s,s,0,…) of sizes 2, 4, 8 and reports s²
for seed s. It includes imports, compression, error extraction and i64 decoding, compared
with the known diagonal tail and a materialized matrix residual.

## S82 · Hierarchical low-rank matrices

All operations are exact over Q. Pins are `S82.hmatrix.<name>.v1` and operations are
`hmatrix.<name>`. All vector arguments are nonempty `vector.number@1` with canonical
zero-based labels.

* `dense(a, cols)` uses the positive U64 attribute `cols` and reads a complete row-major
  rectangle.
* `factor(u,v,rank)` reads two row-major rectangles with the positive U64 attribute `rank`
  as their common column count. It represents U Vᵀ without requiring independence or
  minimal rank.
* `hstack(A,B)` partitions columns with A first. It requires equal row counts.
  `vstack(A,B)` partitions rows with A first and requires equal column counts. Nest these
  binary splits to build a hierarchy.
* `add(A,B)` superposes same-shape contributions, including distinct subdivisions.
  `multiply(A,B)` stores the ordered factorization AB for compatible inner dimensions.
  Both return another hierarchical operator. They retain independent copies of every block
  factor, including repeats, with no recompression. A product reserves a separate inner
  vector at application time.
* `matvec(A,x)` returns the explicit Q vector Ax with canonical labels. It requires one
  input per column.

A flat traversal records source and destination slices. Each step accumulates a dense
rectangle times a source slice. A factored leaf writes Vᵀx to a private range and then
accumulates U(Vᵀx). Stacking shifts only external slices. Addition concatenates
traversals, and multiplication redirects B's outputs and A's inputs through a shared range
in that order. All other temporary ranges stay disjoint. Each construction copies O(L)
scalars and indices of the resulting representation. Storage and application are O(L)
cells and scalar/index work plus explicit output, where L counts all stored coefficients
and indices. Scratch ranges are bounded by the number of coefficients because each slot
has a producer. The cost bound accounts for exact rational widths separately. Each path
uses a stored coefficient at most once, so clearing all input denominators and allowing a
bit per coefficient for path sums bounds intermediate widths. No near-linear storage
assumption in matrix dimension, approximate compression, or error certificate is used.

The benchmark assembles an n by n matrix from two rank-one column blocks with U entries
equal to the seed and V entries one. At n = 8, 16, 32 the last coordinate on ones is n
times the seed. Pinned and routed trials include import, assembly, application, vector
access and i64 decode. Reference paths contract the two blocks or materialize the dense
matrix first.

## S83 · Projection residual certification

Pass two row-major vectors Q and A with the same positive `rows` value n.
Their lengths divided by n give r basis columns and m data columns.
Require 1 ≤ r ≤ n and m ≥ 1. Both operations verify QᵀQ = I exactly.
An invalid basis returns `MESH_GUARANTEE`. A rounded numerical basis can
fail this test even if it is close to orthogonal.

* `projection.apply` returns P = Q(QᵀA) as a row-major vector.
* `projection.residual` returns ‖A − P‖²_F = ‖A‖²_F − ‖QᵀA‖²_F.
  The cross term equals the captured energy by orthonormality. Exact
  subtraction preserves small differences between nearly equal energies.

For Q = [3/5,4/5]ᵀ and A = [1,0]ᵀ, the projection is [9/25,12/25]ᵀ
and the squared residual is 16/25. The basis can come from any source.
The check and application take O(nr(r + m)) operations. One r-cell
column suffices as scratch. Neither call constructs an n × n projector.

## S85 · Reduced linear dynamics with defect

`S85.reduced.build.v1` (`reduced.build`, no attributes) takes three exact rational
`linear.csr@1` matrices in order A (n × n), V (n × r), W (n × r), 1 ≤ r ≤ n. It checks
every entry of WᵀV = I, then constructs an owned `linear.reduced@1` containing κ = maxᵢ Σⱼ
|Aᵢⱼ|, V, D = AV − V Ar and Ar = WᵀAV. Construction rejects non-biorthogonal bases and
inconsistent dimensions with `MESH_INVALID`. Non-Q domains are unsupported.

Each query takes the model, full x₀ and reduced z₀ (two Q `vector.number@1` values of
lengths n and r with consecutive zero-based IDs) and one U64 `steps` attribute t. With
zⱼ₊₁ = Ar zⱼ, `S85.reduced.state.v1` returns zₜ and `S85.reduced.lift.v1` returns Vzₜ.
Both are Q vectors. `S85.reduced.error.v1` returns the exact rational Eₜ. Operation names
drop the S85 prefix and v1 suffix. State and lift validate x₀ but only the certificate
uses it. The caller supplies z₀, with no implicit projection.

E₀ = ‖x₀ − Vz₀‖∞ and Eⱼ₊₁ = κEⱼ + ‖Dzⱼ‖∞. For xⱼ₊₁ = Axⱼ the identity xⱼ₊₁ − Vzⱼ₊₁ = A(xⱼ
− Vzⱼ) + Dzⱼ proves the bound by induction. Exact rational arithmetic contributes zero
local evolution error. No stability assumption, numerical basis discovery, time skipping
or floating-point approximation is used.

Construction costs O(nr + r² + r(nnz(A) + nnz(V) + nnz(W))) rational operations and stores
1 + 2nr + r² cells. State costs O(n + r + tr²), lift adds O(nr), certification adds
O((t+1)nr) for initial and local residuals. Queries use two r-cell buffers plus scalar
scratch and output. Conservative admission uses checked sizes, common denominator products
for construction (A, V twice, W), a measured common-denominator bound for the model when
tighter and at most t+1 model denominator factors for evolution. Overflow refuses before
looping. The engine charges actual limb operations as well as allocation and traversal
work.

Manual test A=[[1,0],[-1,1]], V=e₁, W=(1,1/2)ᵀ, x₀=(2,1)ᵀ and z₀=2 gives Ar=1/2,
D=(1/2,−1)ᵀ and κ=2. For t=0,1,2,3 the states are 2,1,1/2,1/4 and bounds are 1,4,9,37/2.
Swapping coordinates with V=W=[[0,1],[1,0]] and z₀=(1,2)ᵀ yields lift (2,−5)ᵀ at t=3 and
zero bound.

The benchmark uses A=[[1,0],[1,0]], V=W=e₁, z₀=seed, x₀=Vz₀ and t=2,4,8. The observed
integer Eₜ=t·seed follows from κ=1 and constant defect norm seed, while the actual error
equals seed after the first step. The specialized reference evaluates the formula
directly. The explicit reference multiplies the dense matrix by the lifted state at each
step and accumulates the second coordinate discarded by projection.
