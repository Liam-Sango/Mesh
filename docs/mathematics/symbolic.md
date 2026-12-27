# Sparse Boolean and Walsh representations

## S23 · Multilinear polynomials

A Boolean support denotes a square-free monomial, since on the Boolean cube
`x_i² = x_i`. Products combine supports by union. Differentiation and box
integration instead use the unique canonical continuous multilinear extension.
Independent Bernoulli expectation replaces each factor `x_i` by its probability.
Coefficient growth depends on the maximum support degree. Work also includes
reading the axis probabilities and checking membership in each support. The
identity requires the stated independence contract.

## S24 · Walsh characters

A Walsh support denotes `χ_S(x) = (−1)^(S·x)`. Products combine supports by
symmetric difference, and orthogonality gives mean(fg) = Σ_S f_S g_S.
The inner-mean work bound accounts for a linear scan of both sorted
support lists with packed-word comparisons and arithmetic at matching
supports. Its coefficient bound includes carry bits from the matching
products. Point evaluation accounts for support tests at word-operation
cost and copies and sums the selected coefficients at their numeric widths.
The hypercube Laplacian multiplies a coefficient
by `2|S|`. Inversion requires exact zero DC and divides every other coefficient
by its nonzero eigenvalue. For an affine map `Ax+b`, a support `S` pulls back to `AᵀS` with
sign `(−1)^(S·b)`.

`spectral.noise` multiplies each coefficient by `ρ^|S|`. Supply `ρ` in
`[−1,1]` as signed `numerator` and positive unsigned `denominator`.
Integer coefficients require denominator one. At zero only the constant
term survives, equal to the uniform mean.

## Changing basis

Both bridges accept only Z or Q coefficients. Conversion to Walsh gives Q.
Conversion to Boolean monomials preserves the input domain. An interval
Walsh spectrum cannot take this bridge.

For polynomial-to-Walsh conversion use `x_i = (1−χ_i)/2`. Conversely use
`χ_i = 1−2x_i`. Each support of size k produces 2^k candidates before merging.
A materialized value records the sum of those candidate counts across its
supports. The bridge checks that sum, arithmetic growth, output bytes and
temporary work before expansion. It collects the positions of each source
support once and uses them to enumerate its subsets. The bridge stably
sorts the expanded supports through two index arrays. It then permutes
the entries and merges equal supports in one pass, preserving the sum
order within each support. For C expansion candidates this uses
O(C log C) packed-mask comparisons and O(C) index storage. A support of
degree k contributes `3^k` further candidates across its `2^k` subsets.
The planner therefore bounds a second expansion using the first candidate
count times `(3/2)^k`, rounded up safely at each step, where k bounds the
original degrees. The term cap still covers every initial candidate.

A rational import records a bound on the least common denominator of
its reduced coefficients. Walsh conversion adds at most k dyadic bits
to that denominator bound. The reverse conversion only shifts numerators.
At a fixed output support, each input term contributes at most once. This
bounds accumulation using the common denominator and carry bits from the
input term count. The probe also reserves the unreduced width for the
next rational addition. A compiled bridge verifies the denominator and
candidate bounds when substituting an input.

## Products and sorted supports

Multiplication produces at most `s × t` candidates and uses the same stable
sort and merge. Scalar arithmetic comprises one product and at most one
addition per candidate. The product of the operands' common denominators
serves each rational coefficient because a pair chooses one input
denominator from each side. The resulting certificate also bounds the
denominator of each partial sum during point evaluation. The probe reserves
additional scratch and work for cross-products before rational reduction.
Explicit arrays of axes and
support masks are charged independently of the Boolean cube size. The
algebraic bounds apply to the supplied sparse representation.

## Probability and integration attributes

The `distribution.expectation` request supplies `numerators` and
`denominators` as equally sized U64 lists in axis order, with 0 ≤ numerator
≤ denominator and nonzero denominators. `calculus.box_integral` takes
`lower_numerators`, `lower_denominators`, `upper_numerators`, and
`upper_denominators`, all U64 lists in axis order. Signed endpoint numerators
use zigzag encoding. Values 0, 1, 2, 3 represent 0, -1, 1, -2. Denominators are
positive. A reversed box is invalid.
