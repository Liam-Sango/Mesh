# Polynomial and contraction work bounds

These refinements apply to the second-generation work model. All operation
implementations and their precision contracts are shared with v1. The v1
admission formulas still apply to v1 contexts.

## S26 continuous CP products and evaluation

Let two sparse factors have at most `s` and `t` terms and coefficient
widths `a` and `b`. The terms of each factor have distinct exponents.
For a particular output exponent, fixing one term determines the exponent
of its partner. Consequently, at most `min(s,t)` products contribute to
any accumulator. Each product has numerator and denominator bounded by
`2^(a+b)`. Multiplying the contributing denominators gives a common
denominator. Each scaled numerator uses at most that same number of
coefficient bits, with an additional `ceil(log2(s*t))` allowance
for the sum. Cancellation can only reduce the resulting width.

There are at most `s*t` primary products and `s*t` merging additions.
For each candidate the insertion routine scans at most `s*t` entries,
moves at most `s*t` entries, and changes at most a constant number of
entry fields. The probe accounts for this structural envelope independently
of scalar arithmetic. The outer CP bound multiplies the local product cost
by the number of factors in the result. The result's retained envelope also
covers copied axis bounds.

Polynomial publication records whether every coefficient is integral.
Continuous CP publication derives the same fact across all factors, leaving
axis endpoint comparisons at the full rational comparison width. This
proof is preserved by adding, multiplying, or taking a partial derivative
of models whose factors are integral. With an integral evaluation vector,
each factor's partial sums then need only the coefficient magnitude, the
largest coordinate power, and the logarithm of its term count. Combining
factors uses at most one rank product's width plus the logarithm of the
rank. The numeric tariff is still the tariff for rational operations.

## S42 piecewise integrals

Import records whether all coefficients and breakpoints are integers.
Differentiation preserves this property. Let `k` be one plus the maximum
cell degree, `h` the maximum bit width of the breakpoints and the clipping
endpoints, and `u` the coefficient width. On this integral-input branch,
only the two clipping endpoints can contribute nontrivial base
denominators. Every exponent divisor lies in `1..k`. Accordingly,
every accumulated denominator divides `(q_lo*q_hi)^k * k!`.
This remains true for partial cell sums and prefixes of the cell scan, even
if neither endpoint participates in the current prefix.

Each endpoint power has absolute magnitude at most `2^(k*h)`. Taking
differences, multiplying by coefficients, and summing at most the cell
count times the maximum terms per cell adds `u`, the logarithm of the
term-count bound, and constant headroom. Including the common denominator
gives `3*k*h + k*ceil(log2(k)) + u + ceil(log2(term count)) + 4`
bits. The probe uses the smaller representable width from the independent
per-cell formula and this formula. The per-cell formula handles large
exponents at unit endpoints without computing a factorial width.

## S97 contraction certification

Let `n` be the dimension, `r` the number of sparse monomials,
`d` the declared total degree, `a` the term vector width and `b` the
box and matrix vector width. After endpoint validation, the center, radius,
and outer magnitude of axis `j` share a denominator dividing
`2*q_lo[j]*q_hi[j]`. The value of every reduced
intermediate in one certification row can be represented with a common
denominator given by:

- The product of all `r` monomial coefficient denominators
- The product of the `n` preconditioner denominators for that row
- The product over all axes of `(2*q_lo[j]*q_hi[j])^d`

Thus the number of denominator bits is bounded by `r*a + n*b + n*d*(2*b+1)`.
A derivative reduces the total degree of each monomial by one, so radius
weighting in the invariance test restores at most the original degree.
At most `n^2*r` monomial contributions are needed to bound magnitudes in a
row by triangle inequalities. Each includes at most one derivative
multiplier and one preconditioner entry, with coordinate factors up to
degree `d`. The magnitude envelope also allows for the identity term,
the norm and shift, and the additions or subtractions that form the image
endpoints. The probe adds the denominator and magnitude widths to bound
the reduced numerators and uses the existing scalar-operation count.

## Verification scope

The i386 public polynomial and certificate grids cover the corrected
admissions and their oracle calls on both v2 policies. The specialist
tests also exercise rational product cancellation, reversed integration
with rational clipping endpoints, and a contraction certificate with
coprime coefficient and endpoint denominators. These width proofs retain
aggregate reservations and rely on the existing scalar tariffs and
structural envelopes. They do not certify that every structural operation
in these families has an individual debit.
