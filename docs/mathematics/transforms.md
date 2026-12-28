# Polynomial, jet and Haar transforms

All five specialists accept [numeric vectors](../reference/types/index.md)
through `vector.number@1`. Set the domain to Q except for integer convolution,
which uses Z. A null axis list assigns consecutive labels starting at zero.
Use those labels for every input except a sparse Haar field. Read output
vectors with `vector.entry`.

## S76 · Multipoint evaluation and interpolation

For a fixed vector of n points, call `polynomial.tree_build` once. The
returned `polynomial.tree@1` stores the monic factors z − aᵢ at the leaves
and the products of child polynomials at internal nodes. The balanced
tree splits contiguous ranges of points, preserving their original order.
Keep the handle while the points stay fixed.

- `polynomial.tree_evaluate` takes the tree and 1 through n rational
  coefficients in ascending powers. Reducing modulo each child factor
  preserves the value at its roots. A leaf remainder is f(aᵢ). The n
  results include every occurrence of a repeated point.
- `polynomial.tree_interpolate` takes the tree and n samples. For the
  root polynomial P, compute weights yᵢ / P′(aᵢ). Combine child results
  by multiplying each by the other child's factor and adding. This gives
  Σᵢ yᵢ P(z) / ((z − aᵢ) P′(aᵢ)), represented by n coefficients.
  A repeated point makes a derivative vanish and returns `MESH_GUARANTEE`.

For points (0,2), evaluating (1,2) gives (1,5). Interpolating that pair
recovers 1 + 2z. For an individual value from existing interpolation
data, also consider [S40](../specialists/S40.md). A sparse high degree
input must first fit the explicit coefficient representation.

These routines use schoolbook products and monic division. Budget O(n²)
scalar operations for building, evaluation or interpolation, O(n log n)
retained coefficients for the tree and O(n) query workspace. Reuse avoids
rebuilding the factors. It does not eliminate the cost of returning n values.

## S77 · Formal series

The length m of a nonempty rational vector fixes the quotient Q[z]/(zᵐ).
The first vector entry is the constant. All results have length m.

| Operation | Condition | Calculation |
| --- | --- | --- |
| `series.add` | Equal lengths | Add corresponding coefficients |
| `series.multiply` | Equal lengths | Keep convolution degrees below m |
| `series.reciprocal` | f₀ ≠ 0 | Start with 1/f₀ and lift g to g(2 − fg), doubling the valid prefix |
| `series.log` | f₀ = 1 | Integrate f′/f with constant zero |
| `series.exp` | f₀ = 0 | Start at g₀ = 1 and use k gₖ = Σⱼ₌₁ᵏ j fⱼ gₖ₋ⱼ |

In a Newton step, 1 − fg becomes (1 − fg)². A valid prefix of length d therefore
grows to min(2d, m).
The implementation uses linear addition, quadratic products, lifting and
differential recurrences, and at most linear extra coefficient storage.

For both S76 and S77, optional positive U64 `bits` defaults to 64.
It limits the widths of rational coefficients during the calculation.
A wider allowance increases the reservation. If arithmetic exceeds the
limit, the operation returns `MESH_BUDGET` without publishing a result.

### Using a series as a polynomial

Apply `series.reciprocal` to (1,2) and pass the returned vector (1,−2)
to the S76 tree for (0,2). The result is (1,−3). This evaluates the
**truncated polynomial**. The analytic reciprocal at 2 is 1/5. A formal
series result alone provides no convergence or truncation error guarantee.

## S78 · Signed integer convolution

Use `signal.convolve_integer` for two nonempty Z vectors of lengths n
and m. Output index k is Σᵢ aᵢ bₖ₋ᵢ over valid indices. Pad both inputs
with zeros to the smallest power of two L ≥ n + m − 1. This prevents
circular wraparound. The common limit is L ≤ 2²⁶.

| Residue operation | Prime | Generator |
| --- | ---: | ---: |
| `signal.convolve_p2013265921` | 2013265921 | 31 |
| `signal.convolve_p1811939329` | 1811939329 | 13 |

Each field operation returns nonnegative residues in a Z vector. The
generator raised to (p − 1)/2 must yield −1 modulo p, and 2²⁶ must divide
p − 1. Thus the projected root has order 2²⁶ modulo each prime divisor
of p. Every such divisor exceeds the square root of p, proving primality.
The fixed [S41](../specialists/S41.md) route retains its original modulus
998244353 and length limit.

Let C = min(n,m) maxᵢ |aᵢ| maxⱼ |bⱼ|. Every output coefficient is bounded
in magnitude by C. With the two primes p and q, require 2C < pq.
For residues u and v, form r = u + p ((v − u) p⁻¹ mod q). Subtract pq
when r exceeds half the product. This gives the unique signed result.
For example, (1,−2) convolved with itself gives (1,−4,4). Insufficient
coverage returns `MESH_GUARANTEE` even when particular terms might cancel.

Each field uses two forward transforms and one inverse. Budget O(L log L)
field work per prime, input limb scans, O(L) scratch words, linear
reconstruction and n + m − 1 explicit outputs.

## S79 · Multivariate Taylor jets

Call `jet.build` with U64 `dimensions` d ≥ 1 and `order` p ≥ 0. Supply
J = binomial(d + p, p) rational Taylor coefficients in increasing total
degree and descending lexicographic order within each degree. For d = 2
and p = 2 the order is 1, x, y, x², xy, y². The stored coefficients
already include division by the multi-index factorial.

- `jet.add` and `jet.multiply` require matched shapes. Products retain
  terms of total degree at most p, summing a[β] b[γ] over β + γ = α.
- `jet.reciprocal` requires a nonzero constant. Solve fg = 1 in degree
  order. For |α| > 0, g[α] = −Σ₀<β≤α f[β] g[α−β] / f[0], where β ≤ α
  is componentwise and β is nonzero.
- `jet.compose` replaces the zero-based U64 `axis` of the first jet by
  the second, matching jet. Its constant must be zero so omitted higher
  powers cannot contribute to a retained degree.
- `jet.derivative` takes a zero-based U64 `index` into the graded order
  and returns the coefficient times the product of the coordinate
  factorials. For (1 + x + 2y)², index 4 returns 4 and index 5 returns 8.

Store J coefficients. A product or reciprocal scans up to J² pairs,
with additional multi-index arithmetic depending on d and p. Substitution
uses repeated truncated multiplication. Even before rational growth, J
can be prohibitive. For a single first-order direction consider
[S45](../specialists/S45.md).

## S80 · Dyadic Haar fields

Use `haar.analyze` for a one-dimensional rational vector of power-of-two
length N. Coefficient zero is the sum of all samples. Each heap index
j from 1 to N − 1 stores the left half sum minus the right half sum on
a block of length Bⱼ = N / 2^floor(log₂ j). The root block is 1 and
the two children of j are 2j and 2j + 1. Given a block sum s and
detail t, its child sums are (s + t)/2 and (s − t)/2.

For an already sparse transform use `haar.sparse` with U64 `size` N and
strictly increasing labels below N. Missing coefficients, including a
missing root sum, are zero. The supplied field is the reference for
subsequent loss accounting. Loss before import is unknown.

`haar.point` takes a zero-based U64 `index`. It looks up only the root
sum and details along one ancestor path. With K stored coefficients
this costs O((1 + log N) log(K + 2)) comparisons. `haar.reconstruct`
returns all N samples. Full analysis and synthesis require O(N) scalar
work. Sparse construction and thresholding scan K entries. Include the
separate O(K²) uniqueness check when importing explicit vector labels.

`haar.threshold` preserves the sum and discards details with magnitude
at most U64 `limit`. Orthogonality gives the exact squared Euclidean
error Σⱼ tⱼ²/Bⱼ over discarded details. `haar.error` returns this
**squared** loss, including earlier threshold steps on the same field.
Compare it with the square of an L² tolerance. For (1,3,5,7) the
coefficients are (16,−8,−2,−2). A cutoff of 2 yields (2,2,6,6) and
squared loss 4. Applying the same cutoff again adds no loss.
