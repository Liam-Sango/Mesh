# Exact arithmetic and sparse cardinalities

## Integer and rational operations

Integers use a sign and little-endian base `2^32` limbs. Addition operates
on the magnitude with a carry or borrow. Multiplication accumulates one pair
of limbs at a time in a 64-bit word. The largest possible product plus an
output limb and carry is `2^64−1`. Division aligns the divisor with the
most significant bit of the dividend and checks one subtraction per quotient
bit. Rational arithmetic uses cross products and reduces the result with
Euclid. The denominator remains positive and zero has an empty numerator.

An integer with `w` limbs uses `O(w)` work for addition and `O(w²)`
for schoolbook multiplication. For division with `d` possible quotient
bits, the binary division loop uses `O(dw)` work. Across division steps
in Euclid the bit-length differences telescope, and at most two remainder
steps are needed to halve the larger magnitude. A conservative envelope
allows room for both the coefficient products and the reductions.
Operations track allocated limbs and inspect actual coefficient widths.

## S08 · Sparse counts

`count.dyadic_sparse@1` stores sorted pairs `(c_j,e_j)` denoting
`Σ c_j 2^e_j`. Addition merges sorted exponents and adds coefficients
at matching exponents. Subtraction changes the sign of the second expression
before merging. Scaling by `2^k` adds `k` to each exponent. These operators
use the number of terms and coefficient widths to determine their work.
The representation admits different expressions for the same integer. For example, `2 × 2^3` and `1 × 2^4` both denote 16. A comparison must account for this even when no exponents match.

## Comparison without a full expansion

Comparison forms the sparse difference. If its highest term starts at
`2^E`, lower term `j` is strictly smaller in magnitude than
`2^(e_j+b_j)`, where `b_j` is its coefficient's bit length. The highest
term determines the sign when
`max_j(e_j + b_j) + ceil(log2(t)) <= E` for `t` lower terms.
Otherwise Mesh may expand the difference after factoring out the smallest
exponent, within the admitted bit bound. The explicit materializer
checks coefficient and cumulative output ceilings before shifting any
large term. A safe bound on the magnitude is
`max_j(e_j + b_j) + ceil(log2(t))` bits.

## Outward rounding

Exact-to-interval conversion brackets each positive normalized magnitude
using its leading 53 bits and a charged scan of discarded bits. Outward
division brackets their ratio, and scaling by a power of two restores the
exponent. Subnormal scaling allows outward endpoint adjustment. When the
outward upper endpoint overflows, an exact integer comparison against the
denominator times the maximum finite binary64 value distinguishes a finite
endpoint from an out-of-range input. The calculation requires a compatible
binary64 rounding environment.

## Nearest-even export

Binary64 export with `rounding="nearest-even"` uses exact division. For the
positive magnitude of a rational, the numerator and denominator bit lengths
locate its leading bit within one position. Mesh scales the ratio to the finer
of the two candidate spacings, with a minimum spacing of `2^-1074`. The
unsigned quotient has at most 54 bits. At the selected spacing, comparing
twice the remainder with the divisor distinguishes below, above and exactly
halfway. If the quotient carries the extra bit, its low bit and the original
remainder make the same distinction at the coarser spacing. Ties select an
even significand before the sign is restored. Integer shifts use at most
1,074 bits of padding, so conversion work and scratch are linear in the limb
count plus this fixed padding.
