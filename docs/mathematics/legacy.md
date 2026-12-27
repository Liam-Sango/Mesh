# The original seven families

The typed imports in `include/mesh/formats/legacy.h` connect the request
interface to the family kernels in `src/specialists/legacy/`. S01, S04 and
S06 return exact counts in symbolic form. S02, S03, S05 and S07 enclose real
results for binary64 inputs. These four require round-to-nearest with gradual
underflow and finite bounds.

## S01 · Modular affine agreement

Two maps agree precisely when `(a−c)x = d−b mod 2^n`. Let `k` be the
number of trailing zero bits of `a−c`, capped at `n`, using `k = n`
for equal slopes. If `2^k` divides `d−b`, the equation has `2^k` solutions.
Otherwise it has none. Dividing out this common power leaves an odd slope
when `k < n`, so there is exactly one residue modulo `2^(n−k)` and its
top `k` bits are free. Unequal offsets modulo the width give a counterexample
at zero. If only the slopes differ modulo the width, one is a counterexample.

`legacy.integer_affine@1` takes `bits` on comparison. A
`map.modular_affine@1` pipeline stores its width and applies stages in array
order, starting from the identity. Composition checks signed 64-bit
coefficients even when modular reduction would give a small answer.

## S02 · Weighted Bernoulli moments

A group of `m` independent trials with probability `p` and weight `w`
adds `mwp` to the mean and `mw²p(1−p)` to the variance. Independence
across groups makes cross-covariances vanish. Add the bias once to the
mean. For unweighted counts with a probability cutoff, see
[the generating function route](process.md).

## S03 · Product Rayleigh quotient

For local vector `v` and symmetric 2×2 matrix `A`, a group of `m` axes
contributes `m(vᵀAv)/(vᵀv)`. All other norm factors cancel in each
summand. Every active vector must be nonzero. Scaling both entries by the
same nonzero factor leaves the quotient unchanged. The kernel uses this
freedom to limit intermediate magnitudes.

## S04 · Four parity controls

Control bit `j` is the parity of input bits at positions congruent to
`j mod 4`. Given the remaining `n−4` bits, each of the 16 controls fixes
the first four bits uniquely. Each matching mask row therefore contributes
`2^(n−4)` agreements. An inner mask `H(s)` changes control `s` to
`s XOR H(s)` before the outer lookup. The [general control map](discrete.md)
allows a full-row-rank binary matrix and wider masks.

## S05 · Odd parity

Two independent blocks with odd probabilities `p` and `q` combine to
`p(1−q) + q(1−p)`. Applying that rule by repeated squaring handles a
group in at most 64 repeat-count bits. For a trial above one half, counting
failures instead flips the parity precisely when its repetition count is
odd. This lets the kernel combine smaller probabilities with outward bounds.

## S06 · First event after a transition

Three parity pivots give eight contexts, each containing `2^free_bits`
states. Starting from each context, the summary records the first event
in steps 1 through 8. Any later step repeats a post-step context, so the
summary also answers longer horizons. Multiply the number of qualifying
contexts by `2^free_bits`. A zero horizon selects none, even if the initial
context is an event.

## S07 · Normalized product derivative

For `F(t) = ∏ (b_i + t s_i)^m_i`, differentiate the logarithm at zero.
Each active group contributes `m_i s_i / b_i` to `F′(0)/F(0)`. Positive
finite bases ensure this ratio exists. The calculation avoids forming
`F(0)`, which may exceed binary64 range. The empty product is one and its
normalized derivative is zero.
