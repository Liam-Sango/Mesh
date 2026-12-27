# Discrete formats and bounds

## S09 · Unary tables and the affine conversion

An affine map stores a packed GF(2) matrix by output row. The input and output
axis IDs define the order of columns and rows. Equal dimensions alone do not
imply compatible axes. Padding bits in the final word are zero. For a unary
map with truth table `(u,v)`, the equivalent affine coordinate is
`u XOR ((u XOR v) AND x)`. Thus its affine bridge is a diagonal matrix with
bias `u`, requiring `n * ceil(n/64)` matrix words and linear work to set the
nonzero diagonal entries after zero-initialization. Allocation and clearing
are charged in proportion to the full dense matrix.

The image of a unary product has `2^r` values, where `r` is the number of
nonconstant local tables. A target outside any constant coordinate's image
has zero preimages. Otherwise it has `2^(n-r)` preimages. These formulas do
not enumerate the `2^n` domain. Composition is local table lookup and uses
linear work and storage. The counts require exact symbolic or arbitrary-width
integer representation, not a machine integer or floating-point conversion.

## S10 and S11 · Rank, witnesses and projection

GF(2) image, preimage and solution counts reduce packed rows forward.
Scratch holds `m` rows of `ceil(n/64)+1` words, including one RHS word per
row. The work estimate bounds bitwise pivot scans, packed row copies and
swaps, and up to `m * min(m,n)` row XORs. Rank `r` gives image size `2^r`,
and a consistent right-hand side has `2^(n-r)` solutions. An inconsistent
zero row has right-hand side 1. Witness and projection routes also use
packed augmented rows. A witness reduces each pivot column above and below
the pivot, sets free variables to zero and reads the pivot values. Its work
bound covers the packed elimination and scanning each pivot row for its
first set bit.

For projection, hidden columns are pivoted first. Rows below those pivots
are exactly the equations involving only retained variables. Any assignment
satisfying them extends to hidden variables by solving the pivot equations.
The implementation retains zero equations to keep the preplanned shape fixed.
The projector XORs complete rows during hidden-column elimination, since
retained bits can occur before the current pivot word. Its admission bound
uses at most `min(m,n-k)` pivots for `k` retained coordinates and counts
the label scans and the copy of remaining coefficients.
Intersection stacks packed rows. Composition XORs the inner matrix rows
selected by each outer row, with `A_outer b_inner XOR b_outer` as bias.
Axis IDs must match in order. The composition bound scales with outer rows,
intermediate columns and packed output words, including bytes written.
Point evaluation visits each row and column once, including reading the
point and returning the result vector. The planner reserves temporary
matrix and output bytes before execution.

## S12 · Shared control XOR

Write `L` for the control matrix. An input `x` selects row `s = Lx`
and maps to `x XOR H(s)`. A shared-control descriptor stores a full-row-rank `k × n` control matrix
and `2^k` packed masks. For outer mask G and inner mask H, composition uses
`H(s) XOR G(s XOR L H(s))`. Comparison examines matching context rows;
full row rank makes every context contain exactly `2^(n-k)` inputs. The first
unequal row supplies a witness by solving `Lx=s`. Constraint counting stacks
`Lx=s`, input equations, and output equations with the output mask moved to
the right-hand side. These context classes are disjoint. F04 compares the
computed composition row to the reference directly, without retaining the
intermediate mask table. B02 constructs the four parity-group control rows
and copies the sixteen legacy masks, guarded by an explicit width and budget.

## S13 · Cartesian products

A product set stores sorted local values and offsets. Intersection merges each
pair of sorted lists. Count multiplies local cardinalities using exact NAT
arithmetic. For each axis, the ceiling of the base-two logarithm of its
cardinality bounds its contribution to the count width. Empty and singleton
factors add zero growth bits, and the bound covers partial products before
an empty factor. Coordinatewise image mapping sorts and deduplicates each local
image. Its current insertion implementation has quadratic work in stored local
entries. B04 makes one Boolean product term of local indicator arrays. It
charges and admits every local-domain entry before constructing them. Sets
can retain large u64 arities even when the sum of the local domains exceeds
the machine's addressable size. B04 returns a range error in that case.

## S14 · Semiring matrix chains

A relation value stores a rectangular matrix over BOOL, NAT, nonnegative Q,
or min-plus, with ordered state labels on both axes. Matrix multiplication
uses semiring addition and multiplication. Repeated squaring gives power, with
zero power returning the semiring identity. NAT entries count paths with
multiplicity. For a dot product with inner dimension `w` and input widths
`a` and `b`, each NAT product is below `2^(a+b)`. Adding the `w`
products adds at most `ceil(log2(w))` bits for `w > 0`. An empty inner
dimension contributes zero. In min-plus, each finite candidate adds two
rationals. Cross multiplication gives numerator width at most `a+b+1`
and denominator width at most `a+b`. Taking the minimum selects a candidate,
so increasing the inner dimension does not add coefficient bits. The probe
tracks the widths of both the base and the accumulator through the actual
binary multiplication schedule.

## Rational coefficient bounds

For nonnegative Q, each imported matrix records an upper bound on the
entry magnitude and on the logarithm of a common denominator. Import
uses the least common multiple of the reduced denominators while it fits
in 64 bits. A product of denominators bounds the remaining growth after
that point. For a product of matrices with shared denominators `D1` and
`D2`, all dot products and their nonnegative partial sums have reduced
denominators dividing `D1 * D2`. If the entries of the operands are below
`2^a` and `2^b`, each sum is below `2^(a + b + ceil(log2(w)))` for nonzero
inner dimension `w`. The probe propagates both bounds through the power
schedule. The arithmetic reserve also covers the temporary cross products
of denominators during addition, before reduction. Each product can use
the independent coefficient-width bound when that bound is tighter.
