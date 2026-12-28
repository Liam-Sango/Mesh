# Symmetry, sampling and affine moments

These representations keep different information. An invariant histogram
table gives a value on every orbit of labelled words. A quotient Markov
chain keeps probabilities of blocks. A moment vector keeps selected
polynomial expectations. Choose the representation by the observations
you need after the reduction.

## S61 · Count labelled assignments by histogram

For a word of length n on d symbols, let hᵢ count occurrences of symbol i.
The counts sum to n. The `histogram@1` input contains one rational value
per histogram, so a permutation of positions cannot change the value.
The caller supplies the table directly. Import does not examine a labelled
function for symmetry or build the table from such a function.

There are H = binomial(n + d − 1, d − 1) histograms. List them in
ascending lexicographic order. For n = d = 2, the rows are (0,2), (1,1),
(2,0). The middle row represents both 01 and 10. With values 1, 4, 9,
the labelled sum is 1 + 2 × 4 + 9 = 18.

In general, `histogram.sum` adds each entry multiplied by
n! / ∏ᵢ hᵢ!. The first row has multiplicity one. To advance, find the
rightmost nonempty bin j, move one occurrence to j − 1 and put the
remaining suffix in the last bin. The multiplicity changes by the ratio
of the old count in j to the new count in j − 1. This avoids building
a table of factorials. The traversal uses up to O(dH) bin visits.
H grows polynomially in the numerical n for fixed d. Coefficients may
still require up to the width of dⁿ before accounting for table values
and their denominators.

Minima and maxima compare unweighted values. On ties the witness uses
the first histogram, expanded to n zero-based symbols in sorted order.
Budget separately for that output. See [S61](../specialists/S61.md).

## S62 · Verify a Markov partition

Let P be the explicit row-stochastic matrix and b(i) the block of state i.
For every source state i and destination block B form

```text
T(i,B) = Σ P(i,j) over j with b(j) = B.
```

A partition is strongly lumpable precisely when T(i,B) is the same for
all i in each source block, for every B. [S62](../specialists/S62.md)
checks exact fractions, including rows of initially unreachable states.
Use all block IDs from zero to the block count minus one. The dense
input requires reading n² transition entries. Stochastic validation
uses [S37](../specialists/S37.md) and its work reservation. Very wide
intermediate denominators can cause a budget refusal during import.

The quotient has initial mass π′(A) = Σᵢ∈A π(i) and transition
P′(A,B) = T(i,B) for any i in A. Summing one full update over B gives
Σₐ π′(A) P′(A,B). Induction therefore gives the same block probabilities
at every horizon. Pass the result of `distribution.quotient` directly to
`distribution.evolve` or another compatible S37 operation.

An expected reward is preserved for every initial law if the reward
is constant on each block. `distribution.lump_rewards` checks that
condition and returns a rational vector in block order. S37 expectation
accepts numerator, denominator and optional sign **attributes**. Supply
one representative fraction per block after the check. The returned
vector is not an operand of that operation.

## S63 · Count orbits under an explicit permutation group

Supply every permutation exactly once. [S63](../specialists/S63.md)
checks each row for bijectivity and checks closure of all pairs by
binary search in a sorted copy. A nonempty finite set of permutations
closed under composition contains the identity and the inverse of every
element, by taking powers. This establishes the group law for the
supported actions. Generators alone do not establish closure.

For a group of order g, the number of orbits is the sum of the g
fixed-set sizes divided by g. To see why, each point in an orbit of
size m contributes g/m stabilizing elements. The whole orbit contributes
exactly g. Mesh verifies that the final division is integral.

- On points, count positions unchanged by the permutation.
- On colourings, a word is fixed precisely when it is constant on each
  cycle. For c symbols and k cycles there are cᵏ fixed words. The
  [S13](../specialists/S13.md) product-count kernel multiplies the
  independent choice counts without listing the words.

The three rotations of three binary positions fix 8, 2 and 2 words, so
there are four orbits. For degree n, the copied rows use O(gn) indices.
Validation costs O(g²n log(g + 1)) index operations. Cycle scans take
O(gn) visits plus exact arithmetic. The group itself can be large.

## S65 · Draw from a finite population

There are Nᵢ objects in category i, N objects in total, and s objects
drawn uniformly without replacement. Let Xᵢ be the sampled count and
(a)ᵣ the product a(a − 1)…(a − r + 1), with (a)₀ = 1. For nonnegative
orders rᵢ summing to r ≤ N,

```text
E[∏ (Xᵢ)ᵣᵢ] = (s)ᵣ × ∏ (Nᵢ)ᵣᵢ / (N)ᵣ.
```

There are ∏ (Nᵢ)ᵣᵢ ordered selections of distinct objects in the desired
categories. Each selection occurs with probability (s)ᵣ / (N)ᵣ.
An order above its category size or a total order above s gives zero
for this factorial observation. Total order above N is rejected. N must
fit in `size_t`. Selecting a single factorial moment takes O(d + r)
scalar operations for d categories, plus the cost of exact arithmetic.

For ordinary powers, x(x)ⱼ = (x)ⱼ₊₁ + j(x)ⱼ gives the Stirling
recurrence. The implementation combines terms by total falling degree
before applying the sampling factors. One selected ordinary moment
costs O(d + r²) scalar operations. For example X² = (X)₂ + X, so a
one-object sample can have a positive second raw moment even though
its second falling factorial vanishes.

Use [S65](../specialists/S65.md) `population.moments` to construct all
raw moments through order K for S91. For two categories of size two and
a sample of two, four of the six pairs are mixed, giving E[XY] = 2/3.
Since X + Y = 2, the transformed moment E[(X + Y)X] must equal 2.
The [corpus](../development/testing.md) checks this path.

## S91 · Propagate raw moments through affine updates

For d coordinates and degree K the raw vector has D = binomial(d + K, K)
entries. Order exponent tuples by increasing total degree and then
descending lexicographic order. For two coordinates through degree two
the entries are the expectations of 1, X, Y, X², XY and Y². There are
no factorial divisors. A selected falling-factorial moment or a Taylor
coefficient cannot be substituted directly for a raw moment.

Supply the complete vector, or assert independence at initialization
and give each coordinate's moments from degree zero through K. In the
second form, products of the local moments give mixed moments. The
zeroth moments must be one. The caller is responsible for the existence
of a probability law with the supplied moments.

For Y = AX + b, expand each Yᵅ into monomials Xᵝ. Its degree cannot
exceed |α|. These polynomial coefficients form row α of a D by D
transfer. A nonconstant row can be built by multiplying a lower-degree
row by one affine coordinate. Taking expectations makes the update a
matrix-vector product, even when the output coordinates are correlated.

Import `moments.transfer@1` once for a fixed transformation. Apply it
to matching `moments.raw@1` vectors with `moments.apply`. Chain updates
in a graph or pass each output to the next call. Use `moments.get` for
a final observation. The dense transfer stores D² rational coefficients
and application costs O(D²) scalar operations. The planner propagates
coefficient and denominator bounds between steps. A small D alone does
not guarantee admission. A finite moment vector generally cannot recover
the full distribution or arbitrary event probabilities.
See [S91](../specialists/S91.md) and the [budget guide](../guides/resource-budgets.md).

