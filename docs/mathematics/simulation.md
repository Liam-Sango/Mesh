# Response families

## S27 · A rank-one update

`system.rank1_family@1` describes `A(z) = A₀ + t(z) uuᵀ` and a forcing
vector `f`. The update is `t(z) = a₀ + Σᵢ aᵢ zᵢ`. The `configuration`
attribute encodes a sign of −1 as 0 and +1 as 1. The importer takes the
lower triangle of the symmetric base in row order. The solve checks that
each pivot in its LDLᵀ factorization is strictly positive. With intervals,
positive lower pivot bounds certify this for every admitted base.

The rank-one solver computes both base solutions internally. Solving two systems with this factorization gives `x₀ = A₀⁻¹f` and
`w = A₀⁻¹u`. Write `v = uᵀw` and `g = uᵀx₀`. Substitution into
`A(z)x = f` verifies the rank-one identity

`x(t) = x₀ − t g w / (1 + t v)`.

For a nonzero direction, Mesh requires `v > 0` and stores the equivalent
response `p + q/D`, where `q = g w/v`, `p = x₀−q` and
`D = 1 + v a₀ + Σᵢ v aᵢ zᵢ`. The lower bound
`1 + v a₀ − Σᵢ |v aᵢ| > 0` certifies the denominator for every sign
choice. A zero direction gives the constant response `x₀`.

### Observations, energy and sensitivity

Use the original response for either operation. The coefficient vector
has labels starting at zero in sequence. Supply n entries for a linear
observation or n² entries in row-major order for a symmetric energy
matrix. A Q response accepts natural, integer or rational coefficients.
An interval response needs interval coefficients. The derivative response
can be evaluated directly but cannot replace the original in these calls.

A linear observation gives `ℓᵀp + ℓᵀq/D`. Its extrema occur at endpoints
of the reciprocal denominator. Each parameter sign can be chosen
independently to minimize or maximize the denominator. Interval queries
can decline when a sign or a winning endpoint is ambiguous.

A symmetric quadratic form gives `pᵀQp + 2pᵀQq/D + qᵀQq/D²`.
For positive semidefinite Q this is convex in `1/D`, so its maximum
also occurs at an endpoint. A minimum can occur in the interior.
Mesh first tests diagonal dominance with nonnegative diagonal, then
tries an LDLᵀ certificate if necessary. At a zero pivot the rest of the
pivot column must vanish.

`calculus.sensitivity` selects a weight `aᵢ` by axis. Its derivative
is `−zᵢ v q / D²`, since `∂D/∂aᵢ = v zᵢ`.

### Work and coefficient bounds

For dimension n, the packed factorization takes `O(n³)` arithmetic and
`O(n²)` workspace. Evaluation is linear in the stored response and
parameter count. The linear observation and quadratic form require
`O(n)` and `O(n²)` contractions respectively, with a possible additional
`O(n³)` semidefiniteness check. Exact work depends on coefficient widths.
Quadratic coefficients use a common denominator with one occurrence of
each matrix entry's denominator and two response factors per term.
The separate definiteness check bounds Schur entries and LDLᵀ factors
using minors of the integer matrix obtained by clearing denominators.

## S29 · Strictly layered interactions

In `system.nilpotent_family@1`, each edge contributes a coefficient times
a Boolean variable to an entry of `N(z)`. Every edge increases the layer
index, so there are no paths longer than the depth `d`. This gives
`N^(d+1) = 0`. Multiplying the finite sum by `I−N` cancels all intermediate
powers and proves

`(I−N)⁻¹f = f + Nf + … + N^d f`.

Reverse topological propagation extends each target's sparse polynomial
by the edge monomial and merges equal supports. Union of packed masks
implements `zᵢ² = zᵢ`. With n variables, the support count per component
is at most the sum of `binom(n,j)` for `0 ≤ j ≤ min(n,d)`. Mesh takes
the smaller of this and the path bound, then charges for fill, merging
and coefficient growth.

For independent Bernoulli variables the expected value of a monomial
is the product of the probabilities in its support. For example, with
`N₀₁ = z₀`, `N₁₂ = z₁`, `N₀₂ = z₂` and `f = (0,0,1)`, the first
component is `z₂ + z₀z₁`. With fair independent inputs its expectation
is `1/2 + 1/4 = 3/4`. This uses the same [Boolean polynomial](symbolic.md)
weighting rule as S23.
