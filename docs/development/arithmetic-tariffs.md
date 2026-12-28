# S08 arithmetic work bounds

S08 is the only specialist implemented under `src/specialists/arithmetic`.
The count operations dispatch on legacy and sparse counts. Binary operations
register all four input combinations, and unary operations register both
input kinds. Interval conversion has bigint, i64, rational and natural
signatures and an enclosed result. Rational conversion has bigint, i64 and
natural signatures and an exact result.
Route table (`src/specialists/arithmetic/s08_arithmetic.c#L295`)

## Sparse counts

Let T be the sum of the operand term counts for a binary operation, or the
input term count for a unary operation. Let W be the maximum coefficient
width, plus one for binary operations. A merge iteration consumes at
least one term and either copies one coefficient or adds two coefficients
with matching exponents. There are at most T iterations. A binary sum or
difference uses at most W bits for each coefficient, since at most two
coefficients at any exponent can combine. The merge drops cancellations.
The output reserves at most T slots and finalization visits at most the
number of slots produced.
Merge (`src/specialists/arithmetic/s08_arithmetic.c#L431`)

- `count.add` and `count.subtract` take the same merge path. Subtraction
  negates the right coefficient's sign in the borrowed local header.
  Each iteration has linear limb costs at width W. The exponent
  magnitude does not enter the limb width of an unexpanded coefficient.
- `count.scale_pow2` takes an unsigned `exponent` attribute. It shifts
  each exponent by that amount and copies the coefficient. For nonempty
  input, admission checks that adding the shift to the maximum exponent
  fits in a 64-bit word. An empty expression needs no exponent check
  beyond the attribute's type.
- `count.compare` first forms the difference. Empty and single-term
  results have immediate signs. For a longer difference, the leading
  term of exponent H has magnitude at least 2^H. If each lower term of
  exponent e and width w satisfies `w + ceil(log2(t-1)) <= H-e`, where
  t is the difference's term count, the sum of lower magnitudes is
  strictly smaller than 2^H. The certificate scans at most T coefficient
  headers. If it fails, expansion factors out the smallest exponent
  and admits only a relative expansion of at most 4096 bits. A larger
  or unrepresentable fallback returns `MESH_BUDGET`. The probe prices
  both merge and fallback with the larger of W and 4096.
- `count.materialize` expands at offset zero. For nonempty input with
  largest exponent H, each shifted term has width at most H+W. At most
  T such terms give H+W+ceil(log2(T)) bits for the full sum and every
  prefix. Each iteration shifts one coefficient and adds it into the
  accumulator, so the limb count is linear in this expanded width per
  term. Admission checks bytes against the remaining output budget using
  this width. Successful emission charges the byte length of the
  actual integer. The empty input has expanded width zero.

The checked work envelope is `64*T*(floor(B/32)+4)` plus the expression
retained-byte allowance and 1024 setup units, where B is W for sparse
results, max(W,4096) for comparison, and expanded width for materialization.
The scratch bound includes eight limb arrays at the padded width, the
output, and a temporary expression allowance for numeric outputs. The
arithmetic uses copy, addition and bit shift, each scanning a bounded
number of arrays of the priced width.
Admission and width (`src/specialists/arithmetic/s08_arithmetic.c#L346`),
expand and compare (`src/specialists/arithmetic/s08_arithmetic.c#L487`),
execution (`src/specialists/arithmetic/s08_arithmetic.c#L562`)

## Scalar conversions

`convert.rational` borrows the source number and publishes a rational with
implicit unit denominator for integer inputs. The coefficient payload copy
is linear in the input limbs. `convert.interval` extracts bounded-precision
mantissas and computes outward rounded binary64 endpoints. The exceptional
upper saturation case may compare the numerator and scaled denominator over
their full limb widths, so the worst-case traversal is linear in source
limbs even when the common path only inspects a few limbs. The probe prices
both routes at source stored bytes plus 1024 setup units.
Conversion dispatch (`src/specialists/arithmetic/s08_arithmetic.c#L582`),
binary64 enclosure (`src/core/numeric.c#L1178`)

## Coverage gaps

The prepared calls for S08 debit shared helpers. No debit in the
unrestricted prepared-call trace originates directly in
`s08_arithmetic.c`. These bounds describe
route admission and loop ceilings. They do not independently verify
every scalar helper charge, the conversion setup constant, or measured
coverage of the enclosure saturation branch.

Sparse count import and decimal export are format callbacks with separate
tariffs. Import charges the term count before validating nonzero
coefficients and strictly increasing exponents, then imports each
coefficient through the numeric helper. It checks max_terms and the
coefficient limb limit. Decimal export allocates a checked text capacity
based on term count and coefficient width. For each nonzero integer with
L limbs and formatting capacity D, repeated division by 10 takes at most
D passes over at most L limbs, matching the L*D gate. Copies, output
assembly and emission are additional operations. No independent recount
coverage for these callback gates is established here.
Import (`src/specialists/arithmetic/s08_arithmetic.c#L162`),
decimal export (`src/specialists/arithmetic/s08_arithmetic.c#L629`)
