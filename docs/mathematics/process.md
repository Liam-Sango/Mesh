# Recurrences, paths, automata and distributions

## Linear recurrence (S30)

Import `sequence.linear_recurrence@1` with `MeshRecurrenceI64Input` in
`mesh/formats/process.h`. The recurrence is `a[n+d] = sum_j c[j] a[n+j]`
with `d > 0`. Coefficients and initial values are signed integers. The
`sequence.term`, `sequence.prefix_sum`, and `sequence.advance` requests take
one unsigned 64-bit attribute `n`. They return respectively `a[n]`, the sum
of the first `n` terms, and the vector `(a[n],...,a[n+d-1])` with IDs `0..d-1`.

A companion matrix augmented with one sum coordinate is raised to the nth
power by repeated squaring. Storage is O(d²), and O(d³ log(n+1)) arithmetic
is used. The i64 input uses checked arithmetic and a conservative signed 62-bit
bound. `MeshRecurrenceInput` also supports Z, Q, GF2 and interval coefficients
through the shared numeric kernel. Interval results are enclosures.
GF(2) and interval recurrences admit unsigned 64-bit indices through
`UINT64_MAX` when the logarithmic work and precision guards pass. Their
coefficient widths are fixed at one and 64 bits, respectively.
`MeshModularRecurrenceInput` uses the selector
`sequence.linear_recurrence@1/modular-input` and accepts canonical residues
with modulus at least two. Scalar results are natural residues and advance
returns a u64 vector. Conservative work, storage and coefficient-width bounds
can reject a query before execution.

## Directed acyclic paths (S35)

`graph.dag@1` accepts `MeshDagInput`. Vertices are topologically ordered
integer indices. Edges must be sorted by source, each with `from < to`.
Duplicate edges represent distinct paths. One source and one sink are selected
at import. `graph.path_total` sums products of nonnegative integer edge weights, rejecting
more than 60 edges. `graph.reachability` follows all stored edges regardless
of their weights, including zero and negative weights. The result is Boolean.
Signed weights are also allowed for shortest paths. The operation
`graph.shortest_path` returns a tuple containing signed distance and a u64
vertex-index vector. Ties use the first encountered predecessor. An unreachable
sink returns `MESH_INVALID` for shortest path. Runtime and retained storage are
O(V+E). Checked integer overflow returns `MESH_RANGE`. The separate
[`graph.dag@1/numeric-input` route](dag.md) supports Bool, N, nonnegative Q,
and min-plus weights and multiple source/sink sets.

## Weighted automata (S31)

`automata.weighted@1` currently imports `MeshDeterministicAutomatonInput`,
a complete deterministic machine with indexed alphabet and states, one start
state, and zero/one accepting flags. `automata.evaluate_word` accepts the
`word` u64-list attribute. `automata.repeat_word` also takes unsigned `repeat`.
`automata.total_length` takes unsigned `length`. Results are natural counts.
The first two compute 0/1 acceptance. Total length counts accepted words, equal
to accepting runs because the machine is deterministic. For `N` states, a
word of length `L` and repetition count `R`, word evaluation takes one
linear pass. Repetition builds a map by following the word from every
state and then uses binary powering with two state arrays. The work is
`O(N (L + log(R + 1)))` with `O(N)` scratch. The empty word and zero
repetitions use no map scratch. The word is validated even when the
repetition count is zero. Only total length powers a dense matrix, which
uses `O(N²)` scratch and `O(AN + N³ log(R + 1))` work for alphabet size
`A` and requested length `R`. The integer matrix path rejects cases whose conservative count
bound exceeds 62 bits. `automata.weighted@1/numeric-input` also imports explicit start/end weights
and symbol matrices in Bool, N, nonnegative Q, or min-plus. Natural weights
sum accepting run weights. A nondeterministic word can contribute several runs.

For a word with symbol matrices `A₁,…,Aₗ`, put `P = A₁⋯Aₗ`. Repetition
computes `start P^repeat end`. Summing over all words of length `k` instead
uses `start (Σ_symbol A_symbol)^k end`. Distributivity expands this power
into exactly the ordered symbol sequences, including the empty word at zero.

For Q arithmetic, let `N` be the number of states, `A` the alphabet size,
and `B` the maximum bit width of any input numerator or denominator. For
an effective length `L`, each path expression can use one common denominator,
the product of all transition denominators in each layer plus the start and
end denominators. In the lifted numerator, each selected entry supplies its
numerator in place of its denominator. The two endpoint layers and the
transition layers use at most `B(2N + L A N²)` bits before summing path
weights. The path count adds at most `(L + 1)ceil(log₂ N)` bits for a fixed
word, and summed-symbol transitions add at most `L ceil(log₂ A)` further
bits. These bounds cover partial products during powering. The work estimate
also accounts for constructing the base matrix when a repetition or total
has length zero. For natural weights the bound uses `(L + 2)B` bits for
one path product plus the same state and symbol count terms. For min-plus
weights the result selects a path cost. The sum along a finite path has
at most `L + 2` rational entries, so the common denominator and numerator
fit in `(L + 2)B + ceil(log₂(L + 2))` bits. Boolean weights use one bit even
if the total number of repeated symbols exceeds a machine word. The number
of matrix powers is bounded by the bit length of the repetition count.

## Sufficient statistics (S39)

`stats.weighted_summary@1` accepts grouped integer rows, nonnegative integer
weights and repeat counts in `MeshStatsInput`. A group with zero weight or
zero repeats contributes nothing. Import directly
computes W, sum(w*x), and sum(w*x*x^T), charging one operation per stored
group and feature pair. Summary accumulation uses checked signed 64-bit
integers. `stats.summarize` retains this summary, with constant work and no
arithmetic scratch. `stats.merge` adds matching
feature-index summaries. `distribution.moments12` returns a tuple of two
rational number vectors giving the mean and row-major population covariance. Empty
summaries cannot be decoded. `stats.weighted_summary@1/numeric-input` accepts Q and interval rows and
weights via `MeshNumericStatsInput`, and uses shared arithmetic for accumulation,
merge, mean and covariance. Weights must be nonnegative and interval mean
decoding requires W lower bound > 0. Integer fast-path accumulators remain
64-bit. Explicit feature labels are not yet implemented.

Write `w_i = weight_i × repeats_i`, `W = Σ w_i`, `s = Σ w_i x_i` and
`T = Σ w_i x_i x_iᵀ`. The mean is `μ = s/W` and population covariance is
`T/W − μμᵀ`. Adding these three summaries before division preserves the
relative weight of groups from different batches.

Each numeric summary entry in a merge is a sum of two inputs. For Q, each
cross-product has numerator width at most the sum of the two entry widths,
and their addition allows a carry bit. Admission reserves the arithmetic
temporaries for that operation. After the merge the retained metadata
records the reduced entry widths and actual coefficient storage. Covariance
decoding reserves the wider products and quotients it needs from that
measured input metadata.

## Finite Markov chains (S37)

`distribution.markov@1` takes `MeshMarkovRationalInput`, with unsigned 64-bit
numerators and nonzero denominators. It checks nonnegativity, initial sum and
all row sums exactly. `distribution.evolve` takes `steps` and returns the
row-vector distribution after that many transitions. `distribution.expectation`
also takes same-length `numerators` and `denominators` lists for rational reward magnitudes. An optional `negative` u64-list contains one 0/1 sign flag
per reward. `distribution.condition` takes an `indices` list of unique
selected states and optional `steps` (default 0), normalizes the evolved
distribution on those states, and rejects zero selected mass. The result keeps
the original state order and length, with zeros outside the event. The selector
`distribution.markov@1/enclosed-input` validates the same exact Q
input first, then encloses it. Subsequent operations return interval
enclosures. Arbitrary interval matrices without a stochastic certificate and
bigint input fields are not yet supported.

The exact probe bounds a common denominator `I` for the initial distribution
and `T` for the transition matrix using reduced entry denominators. It uses an
LCM while it fits in u64 and a sum of logarithmic bounds after that. At step
`k`, each probability has common denominator `I T^k`. Stochasticity bounds
the numerator by this denominator, including under selection and
normalization. The reward bound includes the product of reward denominators
and the largest possible reward magnitude. When `T = 1`, the step count adds
no denominator bits, including at the u64 boundary.

The kernel advances the initial distribution row. Binary powering squares
the transition matrix and updates the row when the corresponding step bit
is set. For `n` states and `k` steps it uses direct row updates when `k` is
at most `n * floor(log2(k)) + popcount(k)` for `k > 0`. This compares the
arithmetic counts of `k` row products and the binary schedule's matrix
squares and row products. At zero steps the kernel copies the starting
distribution. It allocates matrix scratch only when squaring is selected.
The work and live bounds reserve probability arithmetic for evolution and
conditioning. Expectation reserves a separate phase for signed reward
arithmetic, including conversion from Q for interval queries. For example, starting at `[1,0]` with rows `[1/2,1/2]` and `[0,1]`
halves the first probability at every step. After three steps the row is
`[1/8,7/8]`.

## Grouped Bernoulli counts (S38)

The coefficient of `z^j` in `∏ᵢ ((1−pᵢ)+pᵢ z)^mᵢ` is the probability of
exactly `j` successes. Higher-degree terms never contribute to lower powers
under multiplication, so discarding terms above `k` preserves the prefix.

`distribution.bernoulli_pgf@1` imports groups of independent trials with a
u64 repetition count and u64 rational probability. `distribution.prefix_pmf`
and `distribution.cdf_prefix` accept the inclusive u64 degree `k`. They use
truncated convolution and repeated squaring modulo z^(k+1), with O(k) working
coefficients. A group at probability zero contributes the constant one.
A group at probability one shifts the count by its repeat count. The prefix
kernel uses the remaining degree after that shift and returns a zero prefix
when the shift exceeds the requested cutoff. If the cutoff covers the
deterministic successes plus every potentially successful random trial,
the CDF is one and returns without constructing a polynomial. This also
applies to enclosed inputs. The check uses saturated counts and a
representable prefix length. Explicit PMF requests still reserve the
requested coefficient array.

For exact Q probabilities, each outcome weight has a denominator dividing
the product of the individual trial denominators. An event probability is
between zero and one, so the same product bounds the numerator after
reduction. Imports bound its bit width using the repeats and the ceiling
of each reduced denominator's binary logarithm. The prefix probe uses
that bound for the result and reserves the separate, wider arithmetic
temporaries used by convolution.
`distribution.moments12` returns exact Q mean and population variance from
group formulas. `distribution.bernoulli_pgf@1/interval-input`
accepts independent probability intervals contained in [0,1] and returns
interval enclosures. Bigint probability inputs remain unsupported.
