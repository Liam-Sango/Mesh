# Optimization, curvature and convex support

| Task | Specialist | What you supply |
| --- | --- | --- |
| Apply a scalar Hessian to a vector | [S86](../specialists/S86.md) | Expression, evaluation point and direction |
| Verify a quadratic minimum | [S88](../specialists/S88.md) | Problem, candidate and dual multipliers |
| Find a bounded linear maximum | [S89](../specialists/S89.md) | Box, optional inequalities and objective |
| Minimize a separable proximal objective | [S90](../specialists/S90.md) | Centers, penalties and convex pieces |
| Combine directional bounds | [S99](../specialists/S99.md) | Points or inequalities, directions and maps |

All five use exact rational arithmetic. Set the domain to Q. Import dense
vectors through `vector.number@1` with consecutive zero-based labels (a null
ID pointer supplies them). S86 instead matches the expression's ordered input
labels. Read vector components with `vector.entry`. Costs below count scalar
operations. Planning also accounts for rational widths and storage.

## S86 · Hessian-vector products

`calculus.hvp` takes a scalar `expression.dag@1`, a `vector.number@1` point x and a
`vector.number@1` direction v, in that order. All three operands use Q. Both vectors must
match the expression's input count and ordered IDs. The route takes no attributes. Pin
`S86.expression.hvp.v1` to request it directly. The result is an exact rational vector with
the same ordered IDs, one entry per input slot. Read a component by position using
`vector.entry`. The result includes neither the primal nor the gradient.

Use this for curvature along a known direction, for instance when an iterative method needs
the action of the Hessian. The operation is linear in v. For f(x,y) = x² + xy at (2,3), the
Hessian rows are (2,1) and (1,0). The direction (1,2) therefore yields (4,1).

### Derivation and guards

The first sweep runs S45 on the reachable DAG in dependency order. It retains each primal
x_i and tangent dx_i. A second sweep differentiates the S46 reverse program. Seed the root
adjoint with one and its directional derivative with zero. For every parent i and child j
let s be the local partial derivative and ds its directional derivative. Add adj_i s to
adj_j and add d_adj_i s + adj_i ds to d_adj_j. All parents contribute before the child
propagates. A zero adjoint can have a nonzero tangent. Both occurrences of a repeated child
contribute, and distinct input nodes referring to one slot are summed. Unused coordinates
have zero curvature.

Addition and subtraction have constant slopes. The multiplication slopes (b,a) change by
(db,da). For q=a/b, set r=1/b and s=−q/b. Their changes are −r db/b and −(dq+s db)/b. For
signed integer powers the slope change is e(e−1)x^(e−2) dx. Exponents zero and one give zero
change. Positive powers of degree at least two use a nonnegative exponent so the rule
remains valid at zero. Negative powers reuse the first slope divided by the base, and e−1 is
computed in Q even for `INT64_MIN`.

Division by zero and negative powers at zero on any reachable node fail with `MESH_INVALID`,
including for a zero direction or a branch whose contribution cancels. The import convention
x^0=1 applies at zero. Import validates all nodes and constants. Evaluation skips
unreachable nodes. The supported primitives are twice differentiable throughout their
guarded domains. Interval expressions, nonrational primitives and nonsmooth branches are
outside this contract.

### Cost and verification

For N stored nodes and d slots, four tapes retain 4N scalar cells plus d output cells. No
dense Hessian is allocated. The sweeps perform O(N+d+sum log(1+|e|)) scalar work counting
powers at reachable nodes. Arithmetic work and storage depend on rational limb widths.
During expression import the width analysis propagates directional changes of slopes,
adjoints and their changes, including repeated uses. The probe combines these multipliers
with operand widths and prices numeric temporaries, tapes and output. Conservative widths
may exceed admission limits even when cancellation would yield a small result. An
unrepresentable estimate or exhausted budget fails with `MESH_BUDGET`. Failure leaves the
output slot unchanged.

Tests compare both pinned and routed results to analytic products, including (x+y)²+x² at
x+y=0, x/y+y^−2, and signed powers. The benchmark observes component zero of the product for
(sum x_i)² with x_i=v_i=seed. The answer is 2 n seed for n=2,4,8. One reference sums the
direction, the other materializes the Hessian of twos and applies its first row. Both Mesh
paths import a shared point/direction handle, compute the whole product and decode one
signed 64-bit integer.

## S88 · Convex quadratic optimality certificates

Use `quadratic.optimality` (pin `S88.quadratic.optimality.v1`) to verify a proposed minimizer of
`f(x) = xᵀHx/2 + cᵀx` over `Ax ≤ b`. The sole attribute is `variables`, a positive u64
`n`. Both inputs use `vector.number@1` over Q with IDs in order from zero.

1. Pack the problem as `H` in row-major order (n² entries), then `c` (n entries),
   then one block `[A_i, b_i]` per inequality (n + 1 entries). The total length is
   `(n + 1)(n + m)`.
2. Pack the witness as `[x, λ]`, the n primal coordinates followed by one multiplier
   per inequality in the same order. Its length determines m, which may be zero.
   Encode an equality with two opposing inequalities if needed.

For example, problem `[2, 0, -1, -1]` and witness `[1, 2]` with n = 1 certify that the
minimum of x² for x ≥ 1 is 1. The return value is the exact rational objective.
The checker accepts singular H and redundant constraints. It makes no uniqueness
claim and does not compute or round a candidate.

The verifier checks H for symmetry and certifies positive semidefiniteness by
rational symmetric elimination. A positive pivot splits off a nonnegative square
and leaves a Schur complement. A zero pivot requires a zero remaining column,
since any nonzero coupling would give a negative 2×2 principal minor. Negative
pivots fail. It then checks `Ax ≤ b`, `λ ≥ 0`, `λ_i(A_i x − b_i) = 0`, and
`Hx + c + Aᵀλ = 0`. For any feasible y, the objective difference is
`(y − x)ᵀH(y − x)/2 + λᵀ(b − Ay) ≥ 0`. Dotting stationarity with x gives the
output formula `(cᵀx − bᵀλ)/2` after applying complementary slackness.

Malformed dimensions, IDs or attributes give `MESH_INVALID`. Non-Q domains are
unsupported. Failed symmetry, PSD or KKT checks give `MESH_GUARANTEE` and leave
the output untouched. Dense verification costs O(n³ + mn) rational operations
and O(n²) scratch numbers. Admission bounds elimination by ratios of minors
after clearing denominators and bounds the residuals by sums of products.
Actual bit costs depend on coefficient widths.

The benchmark uses n = 2, 4, 8 and minimizes xᵀx subject to x_i ≥ seed.
All multipliers are 2·seed. The exact minimum is n·seed². The reference paths
evaluate the closed form and the dense objective at the known solution. The
Mesh paths also verify the entire certificate.

## S89 · Bounded linear programs

Maximize cᵀx subject to lower ≤ x ≤ upper and Ax ≤ b. Both arguments are
canonical rational vectors. Supply the constraints first and c second. There are
no attributes. The positive length d of c determines the dimension. Concatenate
the d lower bounds, the d upper bounds and m rows of the form [a₁,…,a_d,b].
Each row means aᵀx ≤ b. Bounds are finite, and equality between endpoints is
allowed. To minimize, negate c and negate the resulting optimal value.

* `lp.maximize` returns a maximizing d-vector.
* `lp.value` returns its exact rational objective value.
* `support.bounded` in S99 runs the same solver and returns an observation that
  can be combined with other support observations.

Each request solves the problem independently. To obtain a point and a value
with one solve, request the point and use `function.contract` with c.

### Why basis enumeration suffices

With no extra inequalities, choose the upper endpoint for a positive coefficient
and the lower endpoint otherwise. This takes O(d) scalar work. With additional
rows, the solver considers d-element subsets of the m + 2d possible active
constraints in lexicographic order. The lower faces precede the upper faces,
followed by the supplied rows. It solves each nonsingular equality system by
exact Gauss–Jordan elimination with row exchanges, checks the box and every
inequality, and keeps the first vertex that attains the best value.

A nonempty feasible set is compact because of the box. A linear maximum is
attained at a vertex. Its active normals span the ambient space, since otherwise
a small step in either direction along a common null vector preserves feasibility,
contradicting extremality. This also covers a singleton or a lower-dimensional
face. Skipping singular systems therefore loses no necessary vertex.

For example, use the table `[0,0, 1,1, 1,1,1]` with c = [2,1]. The extra
constraint is x + y ≤ 1. The unique maximizer is [1,0] with objective 2.
Reversed bounds, invalid dimensions or noncanonical labels give `MESH_INVALID`.
A valid but empty feasible set gives `MESH_GUARANTEE` and no output.

### Costs

For m > 0 each of binomial(m + 2d,d) candidates costs O(d³ + md) scalar
operations. Only one basis, its working matrix and the best answer are needed.
Scratch space is O(d²) cells. Rational growth depends on minors of the augmented
basis. Admission checks the candidate count and a conservative width before
enumeration. Large dimensions can exhaust the work budget even when the optimum
is simple. A size or budget refusal is not a proof of infeasibility.

## S90 · Separable proximal minimization

Use `proximal.solve` (pin `S90.proximal.solve.v1`) to minimize the sum over coordinates of
fᵢ(zᵢ) + ρᵢ(zᵢ − vᵢ)²/2. Supply two `vector.number@1` inputs over Q, both with canonical
labels starting at zero. There are no request attributes.

* The first vector contains one pair (v, ρ) per coordinate, with at least one pair and ρ
  strictly positive.
* The second contains rows (first, left_ray, lo, right_ray, hi, a, b, c). Each row specifies
  f(z) = az²/2 + bz + c on [lo, hi]. The three flags must be 0 or 1. Set first to 1 on the
  first row of each coordinate and 0 elsewhere. A ray flag of 1 removes the corresponding
  bound and requires a zero placeholder. Set both ray flags to 1 for the whole line.
* Within each coordinate, list pieces in increasing order. Adjacent pieces share exactly one
  finite endpoint. A singleton interval is allowed as the entire domain of one coordinate.
  Outside the described domain f is +∞. Require a ≥ 0, equal function values and
  nondecreasing slopes across each join.

The exact output is another rational vector with consecutive pairs (z, g), where g = ρ(v −
z). To check a certificate, verify feasibility, the identity for g, and membership of g in
the subgradient interval. Its ends are the left and right derivatives az + b, using −∞ for a
missing left side and +∞ for a missing right side. This includes the normal cone at a finite
domain boundary. For example, with v = 5 and ρ = 1, take z²/2 below 2 and z² + 2z − 6 above
2. Both pieces have value 2 there. The returned pair (2, 3) passes because 2 ≤ 3 ≤ 6.

The positive penalty makes every objective strictly convex and coercive on its nonempty
closed domain. After checking all pieces, scan roots (ρv − b)/(ρ + a). Skip a piece if the
root exceeds its finite upper endpoint and another piece follows. Clamp the first remaining
root to its interval. Monotonicity of the derivative ensures this picks the unique zero, a
join straddling zero, or the constrained endpoint. Each coordinate minimizes independently,
so the concatenated vector is the unique global solution.

For s total pieces and n coordinates, allow O(s) rational operations, constant temporary
scalar storage and 2n output entries. Integer costs depend on coefficient widths. Invalid
flags, domain gaps, overlaps, reversed bounds, missing coordinates, extra attributes and
nonpositive penalties return `MESH_INVALID`. Negative curvature, a discontinuous join or a
slope decrease returns `MESH_GUARANTEE`. Coupled constraints and cross-coordinate penalties
are outside this representation.

Benchmark n = 2, 4, 8 copies of |z| with v = seed + n and ρ = 1. Read entry 2n − 2. The
expected value is seed + n − 1. Compare the closed form with direct candidate evaluation on
both rays.

## S99 · Convex support observations

For a nonempty compact convex set P, the support in direction u is the maximum
of uᵀx over x in P. A `convex.support@1` value owns that rational maximum
and a copy of u. It answers one direction. Keep the original representation to
query a new direction. No operation in this family takes attributes.

| Operation | Inputs in order | Result |
| --- | --- | --- |
| `support.vertices` | Row-major point list, u | Observation of the convex hull of those points |
| `support.bounded` | S89 constraint table, u | Observation of the feasible polytope |
| `support.sum` | Two observations at u | Observation of the Minkowski sum |
| `support.hull` | Two observations at u | Observation of the convex hull of the union |
| `support.pullback` | Row-major map [A,b], u | Direction vector Aᵀu |
| `support.affine` | Child observation, [A,b], u | Observation of AP + b at u |
| `support.value` | One observation | Exact rational maximum |

Use a nonempty direction. Each point occupies exactly as many entries as the
direction. A linear functional on a convex combination is a weighted average
of its values on the points, so the maximum is the largest pointwise dot
product. It may be negative. For a Minkowski sum the two maximizers are
independent and the maxima add. For a hull of a union take the larger maximum.
Both rules require identical directions, including scale.

### An affine query

The identity h(AP + b,u) = h(P,Aᵀu) + bᵀu follows by expanding the dot product.
Pack one row of A followed by its offset for each output coordinate.
The length of u gives the number of rows. A must have at least one column.

1. For the map (x,y) ↦ x + 2y − 5 use `[1,2,-5]` and u = [−2].
2. Call `support.pullback` to obtain [−2,−4].
3. Pass `[0,1, 2,0]` and this direction to `support.vertices`. The maximum
   on the segment is −4.
4. Call `support.affine` with that observation, the original map and u.
   It checks the pullback and adds 10. Read the result 6 with `support.value`.

The same construction accepts a sum, hull or bounded observation as the child.
A shape mismatch gives `MESH_INVALID`. A different direction with matching
shape gives `MESH_GUARANTEE`. A zero direction is valid and still requires a
nonempty set. The bounded route inherits the S89 admission and feasibility checks.

For k points of dimension d, scanning costs O(kd) rational operations. A map
with r rows and d columns costs O(rd) for each of the pullback and lift.
Checking and combining two observations costs O(d). Each stored observation
requires its direction and one scalar. No transformed point cloud or list of
pairwise sums is constructed.
