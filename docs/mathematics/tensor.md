# Tensor trains, Kronecker operators and matrix product operators

## S18 · Tensor trains

`function.tt@1` stores each core in previous-rank, local-coordinate,
next-rank order. Boundary ranks are one. Axis IDs are unique and arities and
ranks are positive. A zero-axis TT stores one scalar coefficient with a single
boundary rank of one. A zero tensor can be represented with zero coefficients
in any valid core.

Evaluation propagates a row vector through the selected core slices. Summation
propagates through the sum of each core's slices. Distributivity shows that this
equals the sum over the Cartesian domain. Work is linear in the number of core
coefficients, with two vectors of at most the largest bond rank as scratch.
Coefficient widths and arithmetic work are additionally bounded. A rational
sum has a common denominator dividing the product of all stored coefficient
denominators. Its numerator is bounded by that product, the coefficient
magnitudes, and the number of bond paths. These provide a conservative width
bound. Valid large requests can still be refused. Interval calculations use
the shared enclosed arithmetic.

Imported rational trains also record a tighter certificate for the S18
contractions. A path chooses one coefficient per core, so the product of
the cores' common denominators serves every path and every intermediate
transfer. The bound adds the per-core logarithms of the maximum absolute
coefficient magnitudes and core sizes to account for the numerator and
number of possible paths. Import computes each common-denominator bound
from reduced fractions using a checked least common multiple, with a
product bound when it outgrows a machine word. A product train can combine
the two certified bounds. Evaluation and contraction use the smaller safe
estimate and fall back to the stored-cell bound when the certificate is
unavailable. Reusing a plan checks the effective bound of a replacement
alongside its existing axis and metadata constraints.

## Contraction and multiplication

Inner product contracts pairs of bond indices through local transfer tensors.
Each cell combines with cells on the same core and coordinate of the other
train. The work bound multiplies either input's cell count by the other
input's maximum local bond pair count and uses the smaller valid bound. A
train with at most two cores has a rank-one boundary on every core, so its
local bond pair count is bounded by the maximum rank. Scratch uses two
vectors sized by the product of the largest bond ranks.

F01 can use this inner product for a multiplication followed by a sum of
exact inputs or two enclosed interval inputs in the same representation.
Every interval transfer encloses the corresponding real contraction, with
the requested width checked on the final result. A requested intermediate
product keeps the separate multiplication and sum.

Addition uses a block direct sum on the internal bonds, with shared boundary
cores. Multiplication uses the Kronecker product of matching local slices.
A zero- or one-axis result has no internal bonds and each boundary rank is
one. Boolean TT operations use a one-bit coefficient bound. Materialized TT transforms and
conditioning store the actual core sizes and publish their computed widths.

For a product, the same local pair count used by contraction bounds the
number of output cells. For a block sum with at least two axes, coefficients
are copied or set to zero. Interior cores store both off-diagonal blocks
even when their entries vanish. With opposing rank profiles these blocks
can exceed the combined size of the diagonal blocks. For example, unit
arities with ranks `[1,5,1,1]` and `[1,1,5,1]` give two 11-cell inputs
and a 48-cell sum.

The CP-to-TT bridge uses a first row, diagonal middle cores and a last column;
the bond index forces each original term to remain aligned across the chain.
Rank zero CP maps to a rank-one zero TT. Zero-axis CP maps its scalar sum to
the zero-axis TT coefficient.

## S17 · Kronecker operators

The Kronecker operator stores a finite sum of tensor products of local matrices. Apply
forms one CP term per operator/vector term pair. Compose forms one operator
term per pair and multiplies corresponding matrices. Trace multiplies local
traces, then sums over terms. The CP/Kronecker observation contracts all three
factors locally, without constructing the intermediate vector.
Each local matrix product can use the denominators of its input row and
column. A composed Kronecker term stores the sum of its local output matrix
sizes. For the trace, only diagonal cells contribute. A fused CP/Kronecker
contraction uses one coefficient from each operand per axis and counts the
coordinate choices using the local matrix sizes.

## S19 · Matrix product operators

MPO cores are ordered by previous bond, output, input, next bond. Apply and
compose contract local shared coordinates and multiply bond ranks. Transpose
swaps local coordinates. Trace contracts diagonal local slices. Rational
apply and composition bound each local dot product by the two shared-axis
slices. The materialized result stores the actual core sizes and publishes
its computed coefficient widths. B06 embeds a
sum of Kronecker products as diagonal MPO cores and uses rank at most the number of terms
(or rank one for the zero operator). A one-axis bridge adds the terms into
one matrix and uses a rank-one bond. With multiple axes the bridge copies
coefficients, and the end cores each carry only one expanded bond. The trace
uses the same common-denominator bound as a TT transfer. Each contributing
path selects at most one coefficient from each core.

Each pair of MPO composition coefficients must use the same core and
shared coordinate. Fixing a left cell leaves only a right matrix column
and a local pair of right bonds to choose. Fixing a right cell gives
the symmetric bound using the left rows and bonds. The planner takes the
smallest of these bounds and the product of the stored cell counts. For
MPO action on TT, the train has one implicit column. The kernel reserves
the checked local product and sum costs separately from output rank and
coefficient storage.

## Conditioning and observation

Conditioning absorbs each selected slice into an adjacent core. An empty
selection retains the input. Conditioning every axis yields a zero-axis TT
containing the selected scalar. A conditioned sum instead propagates through
the selected slice on each fixed axis and sums the slices on every free
axis. The transfer keeps two bond vectors and a checked axis-to-coordinate
map. Distributivity gives the same sum as conditioning first. The planner
retains the conditioning operation when its result is requested. The TT/MPO
observation uses a triple-bond transfer with scratch proportional to the
product of the three maximum bond ranks. Each rational transfer path selects one cell per core
from each operand. The product of their stored denominators bounds the common
denominator, and the product of their core sizes bounds the number of paths.
Each MPO cell fixes the two physical coordinates shared with the trains,
so the work bound only needs to allow the remaining local bond pairs from
each train.

For conditioning, let `C` be the input cell count and `R` the largest
bond rank. After removing `k` axes, at most `C − k` original cells belong
to surviving cores. A retained core can acquire a larger left bond. Its
right bond stays unchanged or becomes one. This gives an upper bound of
`(C − k) R` cells for multiple survivors, `C − k` for one and one cell
for the scalar. The probe budgets the previous and next intermediate
together at each step, plus arithmetic scratch. The original train is
already resident. Rational bounds include the denominators of participating
cells and temporary cross-products.

F02 can contract an enclosed MPO action directly with an enclosed TT
observer when the MPO and input train also have the enclosed guarantee.
The local interval transfer encloses the same real contraction as applying
the operator first. The two evaluation orders have distinct interval
widths. The plan checks the requested tolerance on the final scalar and
preserves any observed action as a separately materialized train.

## Nonnegative TT weights

`distribution.normalize` accepts a TT of integer, natural, rational or finite
interval weights. `distribution.expectation` takes the weights followed by a TT
observable with the same axes and dimensions. Each stored weight core must be
nonnegative (for intervals, each lower endpoint must be nonnegative). This is a
sufficient certificate and can reject a nonnegative tensor with signed cores.
A direct transfer chain computes the total mass. Exact mass must be positive,
and interval mass must have a strictly positive lower endpoint. Normalization
divides the first core by that mass. Expectation contracts the weights and
observable directly and divides by the same total, without expanding the
Cartesian domain. Integer and natural inputs promote to exact rational values;
an interval observable is required when the weight input is interval-valued.
When several expectations share a normalized tensor train, the plan can
contract each observable with the certified unit-mass Q value or the
certified interval enclosure returned by normalization. The contraction
encloses expectations of the normalized source realizations. Ordinary
expectation on an interval tensor computes a denominator for its own core
enclosures.
The two transfer vectors have at most the product of the maximum bond ranks;
work is bounded by the product of stored core sizes and scalar bit costs.
