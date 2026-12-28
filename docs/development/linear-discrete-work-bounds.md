# Width bounds for banded systems, linear programs and reductions

These arguments bound operands of the v2 scalar helpers. They depend on
canonical reduction after each operation and on the shared numeric work
and scratch envelopes. A width argument alone does not establish the
number of structural events.

## S22 banded composition and tridiagonal solve

For rational matrices with band widths `w1,w2`, one entry of the product sums at most
`min(w1,w2)` terms. Each term uses one entry from each matrix.
Multiplying all contributing denominators clears any prefix of the sum.
With input widths A and B, each lifted numerator needs at most A+B bits
per contributing term, plus the logarithm of the term count for addition.
The implementation uses `(A+B+2)(min(w1,w2)+1)`. The work count still
uses the full traversal bound `n w1 w2`. The tighter output certificate
also applies when the product becomes the input to another operation.

For the solve, let A be the matrix width and B the right-hand side width.
Clearing every augmented row by its denominator product gives entries of
width at most `R=(l+u+1)A+B`. Each row has at most four nonzero entries,
so every minor fits `H=n(R+2)` bits by expansion into at most 4^n products.
The two forward arrays hold last coordinates of prefix solves, using
either the next column or the original right-hand side. Cramer's rule
bounds their reduced coordinates by H. For a pivot or adjusted right-hand
side the denominator uses the previous leading minor times the current
row scale. The scale comes from a row outside that minor. The numerator
is a bordered minor, so the same H suffices. A zero pivot still fails.

During back substitution each completed suffix is part of the full
solution. Its entries also fit H. A product of two such ratios fits 2H
before the following subtraction. Use 2H for scalar pricing and temporary
storage and H for the output. At most six forward and two backward
scalar operations occur per row. The array of temporary number headers
is separate from their limb storage. The ID scan consumes three units
per position before admission. Initialization and cleanup prepay a byte
pass and a visit per header.

## S89 bounded linear programs

For dimension d, m general constraints and maximum input width B, clearing
a box row costs at most B bits and clearing a general augmented row at
most (d+1)B bits. A basis minor uses at most min(m,d) general rows and
has at most d! determinant terms. Its width is bounded by
`H=(d+d min(m,d))B+d ceil(log2 d)`.

After pivoting, the pivot rows are Cramer ratios for the selected columns.
An unpivoted entry is a bordered minor divided by the last pivot minor
times the original row scale. Swaps permute the selected rows. An
elimination product uses at most two minors and one scale, hence at most
`2H+(d+1)B+1` bits. Vertex coordinates share a determinant before
reduction. A partial feasibility or objective dot product adds at most
d more coefficient denominators, giving `H+dB+ceil(log2 d)` bits.
Use the larger width for pricing. The pure box path is separate.

Each basis needs at most d(d+1) scalar loads, (2d-1)d(d+1)/2 pivot and
elimination operations, 2d+m feasibility comparisons, 2dm feasibility
dot operations and 2d+1 objective operations, plus initial box checks.
The basis counter allows 2w Euclidean iterations per update for a w-bit
word because the smaller argument halves within two iterations. The
probe allows three units per iteration and twelve more per update.

## S23 Boolean polynomial integration

Let b bound the four endpoint words per axis. For endpoint denominators
l and u both possible axis integrals can be lifted to denominator
`2 l² u²`. The lifted numerators are differences of products of at most
four b-bit words with a possible factor two. They fit 4b+2 bits.
For t terms of width C on n axes, take a common coefficient denominator
of width D, using zero for integral inputs or at most tC for rational
inputs. A prefix sum fits `L=n(4b+2)+D+C+ceil(log2 t)+2` bits.
The work envelope uses 2L+1 for unreduced cross products. Output and
scratch retain conservative bounds. The planner allows two scans of
four lists with n visits at up to 3+3b units per element. Execution
checks denominator validity during that same traversal.

## S33 factor graph expectation

For each elimination, bound products by the sum of the input factor
table widths, then add the logarithm of the maximum number of assignments
summed out. A partial elimination sums a subset of those products.
The mass and observable join use separate passes. No scalar operation
inside either pass consumes an operand from the other. Use the larger
pass width for repeated elimination work. Only the final quotient needs
the sum of both widths. The final scalar allowance and the scratch and
output envelopes retain the combined width.
