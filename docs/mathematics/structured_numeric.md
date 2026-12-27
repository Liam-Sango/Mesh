# Interpolation, modular convolution and reduced linear systems

## Newton interpolation (S40)

`polynomial.interpolate` accepts node and value `vector.number@1` operands,
with equal nonzero lengths and matching labels. Nodes must be distinct in Q,
or pairwise disjoint intervals. It builds Newton divided differences in
`polynomial.newton@1`. `polynomial.evaluate` takes a same-domain scalar and
uses nested multiplication. Starting from the final coefficient, step
back through the nodes using `p ← cᵢ + (x−xᵢ)p`. `polynomial.to_monomial` returns an existing
`polynomial.univariate@1` value using successive linear products. Interval
arithmetic encloses the interpolating polynomial result. Interpolation and
conversion use O(n²) arithmetic operations and O(n) stored coefficients.
Evaluation takes O(n) operations. If the node, Newton coefficient and query
widths are bounded by `b`, a node difference uses at most `2b+1` bits and
each Horner step adds at most `3b+2` bits to the running result. The planner
checks this width and reserves a fixed number of scalar temporaries before
evaluation. A divided difference on `n` nodes can use the product of the
value denominators and the numerators of all unordered node differences as
a common denominator. Each node pair contributes at most twice the node
width plus one bit to a lifted numerator or denominator. The subtraction
of two adjacent divided differences needs one extra carry bit. For monomial
conversion, the product of the coefficient and node denominators suffices.
Each expanded node factor adds one bit beyond the node width, and at most
`n` Newton terms contribute to each monomial coefficient.

## Finite-field convolution (S41)

`signal.modular@1` imports canonical residues modulo the fixed prime 998244353.
`spectral.ntt` computes the radix-2 transform using generator 3. Set the
boolean `inverse` attribute to compute the inverse. Transform lengths must be
nonzero powers of two at most 2^23, which divide the prime minus one.
`signal.convolve` computes linear convolution with zero-padding and inverse
transform. It uses a direct quadratic kernel when the product of input lengths
is at most 64. Empty inputs produce an empty signal. Results export as native
`uint32_t` residues with `array/u32`.

A transform uses O(L log L) modular arithmetic and O(L) result storage.
The padded route uses three transforms, O(L) scratch and an output of n+m-1
coefficients (zero for an empty operand). Length and allocation calculations
are checked before admission. The planner charges transform and temporary
storage bounds. Butterfly products fit in uint64_t because both operands are
less than the fixed prime.

For a padded length `L = 2^s`, there are `Ls/2` butterflies, fewer than `L`
block starts and `L-1` visits to the outer bit-reversal loop. The inner
bit-reversal carry count is bounded by `sum(k >= 1, floor((L-1)/2^k)) < L`.
There is one root power per stage, plus `s` inverse-root powers and a
normalization power for the inverse. Each power uses at most 32 exponent
steps. The transform work bound charges all of these loops, including
permutation swaps, and one scaling pass for the inverse. Convolution adds
the pointwise products, padding, input copies and the output copy. The
direct route charges each multiply-add and the outer loop separately.
Import charges its residue scan and copy before touching the array, with
output initialization charged by the allocator path. All work and byte
arithmetic is checked in `size_t`. On native i386, standalone transforms
can reach `2^23` points. With sufficient context allowances, the tested
convolution can reach `2^22` coefficients. A convolution padded to `2^23`
returns `MESH_BUDGET` there because its work bound exceeds `SIZE_MAX`.

## Low-rank inverse updates (S28)

`MeshWoodburyInput` supplies an explicit base matrix A0, factors U, V, C,
forcing f, and base solutions W and x0. Import checks that A0 is nonsingular
using exact elimination and verifies A0 W = U and A0 x0 = f exactly. The
`system.solve_updated` operation forms the small matrix I + C Vᵀ W, solves
the correction system `(I + C Vᵀ W)z = C Vᵀ x₀`, and returns `x₀ − Wz`.
Substituting this result into `(A₀ + UCVᵀ)x` leaves `f` because
`A₀W = U` and the terms multiplying `U` cancel. This formulation also
works when `C` itself is singular. `system.observe` takes an
observation vector and returns its inner product with that solution. Singular
base or correction systems are rejected. Base validation includes O(N³) exact
factorization and residual work. Solving retains O(Nr+r²) coefficients in
addition to the supplied base operator, and uses O(Nr²+r³) arithmetic.
To bound the rational solve, clear denominators separately in the correction
matrix and right-hand side. Schur entries are ratios of bordered minors.
After back substitution, the correction and the original base solution
share the determinant of the lifted matrix times the product of the base
solution denominators. An observation adds the denominators of its vector.
When import certifies unit denominators, the correction matrix and
right-hand side are already integral. For coefficient width `b`, each
entry uses at most `3b + ceil(log2(N*r+1))` bits, including the identity
entry on the diagonal. The solution has a common determinant denominator,
and projecting the correction through W adds at most one input width and
the carry bits for the row sum. Compiled plans retain the certificate in
their input signatures.

For enclosed execution, import the same exact rational input through
`system.woodbury@1/enclosed-input`. Mesh first validates it exactly, then
converts all inputs to enclosing intervals. The correction solver requires
certified nonzero interval pivots and can reject a poorly conditioned system.

## Low-rank ridge regression (S50)

`linear.design_low_rank@1` stores U, V, y and a strictly positive lambda for
X = UVᵀ. `optimization.ridge_solve` forms the two Gram matrices and solves
(lambda I + (UᵀU)(VᵀV))z = Uᵀy, returning w = Vz. `optimization.loss` takes
the descriptor and a weight vector and evaluates the squared residual plus
lambda times the squared weight norm without constructing X. Inputs and
outputs support exact Q or enclosed intervals. Interval elimination requires
certifiably nonzero pivots. The solve uses O((N+M)r²+r³) arithmetic and
O((N+M)r+r²) stored coefficients, with conservative rational bit and work
bounds. High ranks can exceed the configured resource limits.

For positive lambda, any solution of the homogeneous reduced system would
satisfy `lambda ||Vz||² + ||U(VᵀVz)||² = 0`, obtained by multiplying from
the left by `zᵀVᵀV`. This forces `Vz = 0` and then `z = 0`, so the reduced
system is nonsingular. Multiplying its equation by V gives the original
ridge normal equations for w. Rational admission uses determinant bounds
for the denominator-cleared reduced system and one additional row of V for
each output. When the imported entries all have unit denominators, the
reduced matrix is already integral. Each entry has at most `N*M*r`
products of four input entries plus the penalty, and each right-hand-side
entry has `N` pair products. The planner uses those bounds and records the
certificate in the plan input signature. The loss bound allows two copies of every input denominator
used in a squared term and one copy of the penalty denominator.
