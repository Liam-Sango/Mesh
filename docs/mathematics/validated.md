# Validated continuous calculations

[Mathematics](index.md) · [Arithmetic guarantees](../guides/precision.md)

The five specialists below use rational input vectors. The exact precision
tag refers to arithmetic on the supplied data and to the endpoints of any
returned bounds. A nonzero-width interval represents uncertainty even when
both endpoints are exact. Read coordinates with `vector.entry` and retain
the original mathematical assumptions when passing results onward.

## S84 · Chebyshev series enclosures

For [S84](../specialists/S84.md), call `chebyshev.evaluate` with canonical
`vector.number@1` inputs over Q. The model is
`[a,b,A,r,c0,e0,...,cm,em]` with m ≥ 0. The point is `[x]`.
Require a < b and a ≤ x ≤ b. Map x to t = (2x − a − b)/(b − a).
Use T₀ = 1, T₁ = t and Tₖ₊₁ = 2t Tₖ − Tₖ₋₁. The constant coefficient
has full weight. The model determines the function in one of two ways.

* For A = r = 0, the function is the polynomial Σ cₖ Tₖ(t).
  Require every eₖ = 0.
* For 0 < |r| < 1, the function is the infinite sum Σ A rᵏ Tₖ(t).
  Multiplying by 1 − 2rt + r² and applying the recurrence gives
  A(1 − rt)/(1 − 2rt + r²). The denominator is at least (1 − |r|)².
  Check eₖ ≥ 0 and |A rᵏ − cₖ| ≤ eₖ at every supplied index.
  A failed containment returns `MESH_GUARANTEE`.

Since Tₖ(cos θ) = cos(kθ), each term has basis magnitude at most one.
The infinite series therefore converges uniformly. Its omitted terms
contribute at most |A| |r|^(m+1)/(1 − |r|). Add Σ eₖ to obtain the
uniform radius E. For an exact polynomial E = 0. The geometric law supplies
the tail proof directly. There is no caller-supplied tail, ellipse bound
or inference about an unknown function from point samples.

To evaluate the supplied polynomial, set bₘ₊₁ = bₘ₊₂ = 0 and work down
from k = m to 1 using bₖ = cₖ + 2t bₖ₊₁ − bₖ₊₂. Substitution of the
basis recurrence gives p = c₀ + t b₁ − b₂. The output is the exact rational
vector `[p−E,p+E]`. The exact arithmetic guarantee applies to the endpoints.
For example, `[0,2,4,−1/2,4,0,−2,0,1,0]` at x = 0 gives p = 7 and
E = 1. The closed form equals 8, attaining the upper endpoint.

Validation and evaluation take O(m+1) rational operations with a constant
number of temporary scalars. For n = m+1 and W input bits, planning allows
O(n(W + log(n+1))) bits per scalar. The mapped argument denominator divides
the product of the point denominator and the cross-multiplied difference
of the interval endpoints. Its powers up to degree m and products of
coefficient denominators account for linear bit growth. A ratio close to
unit magnitude can leave a large residual even at high degree.

## S87 · Implicit solution sensitivities

For z² = θ at θ = 4, increasing θ at rate 3 moves the root 2 at rate 3/4 and the root −2 at rate −3/4. The caller chooses the branch by supplying its exact state. At θ = z = 0, the state derivative of the equation vanishes. Even a zero direction cannot certify a regular branch there.

### Encoding and example

Call `implicit.directional` with three nonempty `vector.number@1` operands over Q, each with labels 0,1,… in order. Set the U64 attribute `degree` to a positive upper bound D on total degree that fits in both a signed 64-bit integer and the platform index type.

1. Flatten the polynomial system into rows [i,c,α₀,…,αₙ₋₁,β₀,…,βₚ₋₁]. Each row adds c z^α θ^β to equation i. Duplicate terms add. Equation indices run from 0 through n−1. Require nonnegative integer exponents whose sum in each row is at most D, including rows with zero coefficient.
2. Supply the exact n-coordinate state z.
3. Concatenate the p parameters θ and the p components of their direction v.

The square root example uses rows [0,1,2,0] and [0,−1,0,1], state [2], parameter data [4,3] and D = 2. To certify the state first, substitute θ = 4 and pass rows [0,1,2] and [0,−4,0] to S97 `contraction.point` with box and preconditioner [1,3,1/4]. Its result [2] can feed the second operand directly. S87 checks the zero again against the original parameterized equations.

### Derivative and certificate

The equations are polynomials, hence continuously differentiable throughout a neighborhood of every state and parameter. S45 propagates values and tangents through integer powers and products, including factors with zero base. Directions (eⱼ,0) yield the columns of the state Jacobian A. Direction (0,v) yields b = (∂F/∂θ)v. The kernel checks F(z,θ) = 0, then uses exact Gaussian elimination with row pivoting to solve A x = −b. Each nonzero pivot certifies one elimination step. Completing all n steps proves invertibility.

The implicit function theorem now gives a unique differentiable solution near the supplied point. Differentiating F(z(θ),θ) = 0 identifies x as its derivative along v. The kernel checks A x + b = 0 against the original entries before returning x as a canonical rational vector. The root and derivative errors at this point are both zero. No claim extends to distant branches or approximate input data. Malformed rows yield `MESH_INVALID`. A nonroot, singular pivot system or failed residual check yields `MESH_GUARANTEE`.

### Resources and checks

For r rows, the n+1 directional sweeps cost O(r(n+1)(n+p) log(D+1)) scalar operations. Elimination costs O(n³) and the final residual check costs O(n²). The kernel streams the monomials and keeps O(n²) extra rational cells including a copy of the Jacobian. The caller also pays for any preceding S97 certification.

For input width W, a common denominator includes every coefficient denominator once, each state and parameter denominator D times and each direction denominator once. Each cleared term uses at most W(r+D(n+p)+p) bits before summation. Differentiation and summation contribute at most rD terms. If the resulting width is B, a determinant of order at most n uses at most n(B+⌈log₂ n⌉) bits by expansion into permutations. Cramer ratios give the output width. The planner allows additional products of minors and common denominators for elimination, back substitution and residual checks, charging the corresponding rational work and live storage.

When planning S97 → S87, the second node must budget for the first
node's declared output width before seeing the actual root. In the
`--validated-scale` degree sweep, even the linear graph exceeded the
default 100 million work units. With 2⁴⁴ units on a 64-bit build, both
box variants returned checked derivatives through degree 16. Degree 32
still returned `MESH_BUDGET`. These observations apply to this graph.
They do not set an algebraic degree limit for a direct call.

The tests check the S97 handoff, both square root branches, rejection of a singular state, and a coupled system requiring a row swap. The benchmark uses z^D = θ at z = θ = 1, comparing the derivative v/D with repeated product differentiation.

## S96 · Separable quadrature with error

For [S96](../specialists/S96.md), `quadrature.integrate` takes two canonical
`vector.number@1` inputs over Q and a positive U64 `dimensions` value d.
The represented function is the sum of R products, where each product
contains one univariate factor for each of the d coordinates. The measure
is the product of ordinary length measures on a finite box.

List factors term by term, in axis order within each term. The first vector
contains R d headers `[a,b,A,r]`. The second contains one matching block
`[c0,e0,...,cm,em]` per header, with a common m ≥ 0 inferred from the
lengths. Require R ≥ 1 and complete blocks. Every axis must use the same
interval in all terms. A mismatch returns `MESH_GUARANTEE`. The factorization
is part of the input definition. No check against an external integrand
is implied.

Use [S84](../specialists/S84.md) for each header and coefficient block.
The exact polynomial and uniformly convergent geometric modes both define
continuous integrable factors. For the mapped coordinate t, the mean of
Tₖ over [−1,1] is zero for odd k and 1/(1−k²) for even k, including k = 0.
This follows by integrating cos(kθ) sin θ from 0 to π and dividing by two.
Thus the polynomial mean μ is the sum of cₖ/(1−k²) over even k. Given the
checked S84 radius E, the local integral lies in
`[(b−a)(μ−E),(b−a)(μ+E)]`.

Fubini's theorem factors each term integral. Multiply local intervals by
taking the least and greatest of all four endpoint products at each step,
including when a factor straddles zero. Add the term intervals endpoint
by endpoint to obtain the exact rational vector `[lower,upper]`. A wide
interval may reflect error amplification across dimensions.

For example, d = 2, headers `[0,2,0,0,−2,1,0,0]` and coefficients
`[2,0,3,0,−1,0,1,0]` give local integrals 4 and −3. Both endpoints
are −12. The algorithm uses O(R d (m+1)) rational operations and a
constant number of temporary scalars. It never constructs a tensor grid.
For W input bits, planning allows O(R d (m+1)(W + log(m+2))) bits per
scalar, including the product of even moment denominators and accumulated
denominators across factors and terms.

## S97 · Contraction root certificates

Use [S97](../specialists/S97.md) when you have a candidate box X and a
square preconditioner M for a polynomial system F. Mesh verifies a local
claim using exact rational arithmetic. It does not search for a box.

### Encoding

Supply two `vector.number@1` inputs over Q with labels 0, 1, … in order.

- The system contains one or more rows [i, a, e₀, …, eₙ₋₁]. Each row
  contributes a times the product of xⱼ raised to eⱼ to output i.
  Outputs start at zero. Rows can repeat. A missing component is zero.
  Use nonnegative integer exponents and indices representable as signed
  64-bit integers. The positive U64 attribute `degree` bounds each total
  degree and must also fit the platform index type and signed 64 bits.
- The second vector contains n interleaved closed endpoint pairs followed
  by n² entries of M in row-major order. Use n ≥ 1. Mesh infers n from the
  length n(n+2). An endpoint pair can have zero width.

For x² − 2, use rows [0, 1, 2] and [0, −2, 0], box vector [1, 2, 1/3]
and degree 2. The midpoint is 3/2, its image under x − F(x)/3 is 17/12,
and the contraction factor is at most 1/3. The result of
`contraction.enclose` is [5/4, 19/12]. This interval contains the unique
root of F in [1, 2]. The other real root is outside the certified box.

### Checks and output

Write c for the midpoint, r for the componentwise radius and J for the
Jacobian. Each derivative monomial g changes on X by at most
|g(|c|+r)| − |g(c)|. This follows by expanding about c, dropping the
constant term and taking absolute values. Sum these bounds per entry to
obtain V. All polynomials are continuously differentiable on a neighborhood
of X, including boxes with a singleton coordinate.

The nonnegative matrix B = |I − M J(c)| + |M| V bounds the absolute
Jacobian of T(x) = x − M F(x) on X. Mesh requires every row sum of B to
be strictly below one. In particular, M J(c) has trivial kernel, since
M J(c) v = 0 would imply v = (I − M J(c)) v. The matrices are square,
so M is nonsingular. Mesh also checks |M F(c)| + B r ≤ r componentwise.
The mean value bound therefore places T(X) inside X. The contraction
theorem gives one fixed point, and nonsingularity makes it a root.

- `contraction.enclose` returns interleaved endpoints T(c) ± B r. This is
  a certified image enclosure. A wide result may need a smaller trial box.
- `contraction.point` additionally requires F(c) = 0 and returns c alone.
  It provides an exact state for [S87](../specialists/S87.md) when the
  system is the parameter-specialized equation. S87 checks its own residual
  and Jacobian. Passing an arbitrary approximate midpoint is unsafe.

A malformed representation gives `MESH_INVALID`. A failed proof gives
`MESH_GUARANTEE`, which is inconclusive even if there is a unique root.
For p monomials of degree at most d the implementation uses
O(p n² log(d+1) + n³) rational operations and O(n²) extra cells.
Increasing the declared degree increases the planned rational width.

## S98 · Validated Taylor ODE steps

[S98](../specialists/S98.md) encloses the endpoint of an autonomous
polynomial ODE x′ = F(x). Use `taylor.advance` with a positive U64
`steps` and two `vector.number@1` inputs over Q with consecutive IDs from
zero. The state vector is [h, r, c₁, …, cₙ, R]. Take n ≥ 1, h nonzero
of either sign, r ≥ 0 and R > 0. Each initial coordinate may differ from
its center by at most r. The second vector concatenates one or more terms
[target, coefficient, factors…, 0]. Target and factor indices are **one
based**. A term contributes its coefficient times the product of the
named coordinates to the target equation. Omit factors for a constant,
repeat an index for a power, and use a zero coefficient for the zero
field. Unmentioned equations have zero derivative.

S87 and S97 encode exponents in fixed rows. To express a state monomial
here, number its target from one, write its coefficient, repeat index i
as many times as its exponent, and terminate with zero. This charges
each factor explicitly. Parameters must first be absorbed into the
coefficient. The term stream and fixed rows are separate encodings.

For example, [1, 1, 0, 2, 1, 1, 1, 0] specifies x′ = 1, y′ = x².
State [1/16, 0, 0, 0, 2] and two steps give the exact endpoint box
[1/8, 1/8, 1/1536, 1/1536]. In general the result interleaves lower
and upper endpoints for each coordinate at time steps × h. Exact
rational arithmetic certifies the endpoints even when the solution
inside the box is irrational.

### Whole-step verification

Let G replace every term coefficient by its absolute value. On the
cube [−R, R]ⁿ, evaluate the constant and linear coefficients of
G((R+t)1). Their maxima B and L respectively bound the infinity norm
of F and the maximum absolute Jacobian row sum by the triangle
inequality. Polynomials are smooth everywhere. For d = |h| require
dL < 1 and, on every step, ‖c‖∞ + r + dB ≤ R. Integration from any
admitted start then maps continuous cube-valued paths into that closed
space and contracts their uniform distance by at most dL. Its fixed
point gives existence and uniqueness for the whole step, also for
negative h. Failure returns `MESH_GUARANTEE` with no partial endpoint.
Even a stable stiff linear equation can fail this sufficient test.

### Local and propagated error

Starting with a₀ = c, compute aₖ = [tᵏ⁻¹]F(∑ aⱼtʲ)/k through k = 3.
Each product uses the univariate case of S79 jet convolution. After
verifying existence, repeat through k = 4 using G and initial vector R1.
At every point of the true trajectory, the absolute local coefficients
are bounded componentwise by these nonnegative coefficients. This
follows inductively from the convolution formula and interval bounds
on every factor. Thus the maximum fourth coefficient A bounds the
fourth derivative norm divided by 4! throughout the step. Reuse A
while the box and field stay fixed and each inclusion succeeds.

Evaluate the signed cubic at h for the next center. Two solutions
with initial separation at most r have uniform separation D satisfying
D ≤ r + dLD by their integral equations. Hence the next radius is
r/(1−dL) + Ad⁴, including both prior uncertainty and Taylor remainder.
For x′ = x, h = 1/4, R = 4 and initial radius 1/8 the radius after two
steps is 1031/4608. Dropping the first step's error would lose this
guarantee.

### Resources

With m field entries and s steps, reserve O((s+1)(m+n)) rational
operations up front, including verification even on rejection.
The solver uses five jet cells per coordinate plus constant temporary
storage and 2n output cells. For maximum input width W, each stored
working rational is checked against P = 128 + 8W bits before reuse.
A convolution sums at most four products, bounded by 8P+2 bits after
clearing denominators. A three-entry field is constant and needs only
2P+2 bits for binary arithmetic. These widths govern storage.
The work reservation includes output storage and two additional parts. Structural visits cost
V = (n + 3 + m)(s + 1)K, where K is 32 for a three-entry field and
128 otherwise. By default the arithmetic allowance is V times the
rational operation bound for max(32, W) bits. The optional positive
U64 attribute `arithmetic_work` replaces that allowance in work units.
It does not replace V, the context budget, or the coefficient width limit.

The kernel reserves the full cost before execution. Each exact arithmetic
charge reduces the remaining allowance. Unused work is not refunded.
Exhaustion, rapid coefficient growth or a context limit can return
`MESH_BUDGET` without publishing a partial result. Increase the allowance
for expensive arithmetic or try a shorter horizon when growth limits
the calculation. No floating-point fallback is implicit.
