# Grammars, trees, subset tables, matroids and sampling

[Mathematics](index.md) · [Specialist index](../specialists/index.md)

## S92 · Weighted context-free parsing

Consider the grammar S → S S with weight b and S → a with weight t. The word aaa has two derivations, one for each way of grouping three leaves. Their total weight is 2b²t³. At b = 2 and t = 3, `parse.count` returns 2, `parse.inside` returns 216, and `parse.gradient` returns [216,216] in rule order. If the weights represent additive costs, `parse.minimum` returns 13 and `parse.traceback` returns [0,1,0,1,1].

### Encoding and observations

Supply two nonempty `vector.number@1` values over Q with labels 0,1,… in order. The first flattens p production rows. The second gives n terminal IDs in word order. Set the required positive U64 attribute `nonterminals` to m. Nonterminals run from 0 through m−1 and the start symbol is 0. Terminal IDs belong to a separate namespace. IDs must be nonnegative integers representable in both signed 64 bits and the platform index type.

* [A,1,t,0,w] emits terminal t from A.
* [A,2,B,C,w] expands A into the ordered nonterminals B and C.

The example uses m = 1, rows [0,2,0,0,2] and [0,1,0,0,3], and word [0,0,0]. Repeated rows denote separate productions. Empty productions and unit expansions to a single nonterminal are outside this binary normal form. Even recursive rules such as S → S S consume strictly shorter child spans, excluding cycles of empty derivations. Invalid rows, including unreachable ones, fail with MESH_INVALID.

| Operation | Exact result |
| --- | --- |
| `parse.count` | Number of ordered derivations of this word, ignoring weights |
| `parse.feasible` | One if a derivation exists and zero otherwise, ignoring weights |
| `parse.inside` | Sum over derivations of the product of all rule occurrences |
| `parse.gradient` | Vector of partial derivatives of that sum with respect to each row weight |
| `parse.minimum` | Least sum of weights over all rule occurrences in a derivation |
| `parse.traceback` | Vector of 2n−1 zero-based rule indices in preorder for a minimizing derivation |

The four scalar results use `scalar.rational@1`. Both vector results use canonical Q vectors. For a tie, prefer the earlier row, then the shorter left span. Each rule reveals its child count, so preorder uniquely determines the tree. If the word has no derivation, minimum and traceback fail with MESH_GUARANTEE. The other results are zero in every entry.

### Inside and outside

For a half-open span [i,j), let I(A,i,j) sum the weights of all subtrees rooted at A. A matching terminal contributes its row weight at length one. For each binary row A → B C and each i < k < j, add wLR to I(A,i,j), with L = I(B,i,k) and R = I(C,k,j). The row and split identify disjoint sets of derivations. Increasing span length therefore gives the exact total at (0,0,n). Counting substitutes one for every weight. Feasibility tracks reachability independently of numeric cancellation. Minimization adds costs and records the winning row and children at each reachable cell.

For the gradient, initialize the outside value at (0,0,n) to one and all others to zero. Visit spans in decreasing length. Given parent outside value D, add DLR to the row derivative, DwR to the left outside value and DwL to the right one. A matching terminal adds D to its row derivative. Each use of a row contributes separately. These polynomial derivatives require no division and remain valid at a zero weight or a zero total.

### Resources and checks

The chart holds m n² cells. Each sweep considers at most n lexical positions and (n³−n)/6 binary splits per row, giving O(p n³ + m n²) scalar work including initialization. Additional storage covers decoded rules, an iterative traceback stack of at most n pending subtrees, and explicit output. Outside propagation revisits splits without storing the forest.

For q = 2n−1, a tree has q production occurrences. A preorder sequence encodes its shape and choices, and a marked occurrence specifies a derivative term. To bound widths, clear each weight with the product of all p denominators. For input width W, each resulting numerator uses at most pW bits. The planner allows q such factors, row choices, a marked position and room for partial trees with a hole. It charges rational arithmetic and live limbs at the resulting conservative width. Budget refusal can occur even if cancellation would make the final answer small.

Tests enumerate preorder strings for lengths one through four and differentiate each accepted product by omitting one factor at a time. Separate cases cover signed cancellation, a zero-weight production with a nonzero derivative, and a reversed word with no parse. The benchmark uses S → S S | a | b | b. With r copies of b, there are 2^r times the (n−1)th Catalan number of derivations. The two references use the Catalan recurrence and explicit enumeration of tree shapes.

## S93 · Weighted tree automata

Use [S93](../specialists/S93.md) to sum weights over all runs of an explicit ordered tree
or to find a run of maximum weight. All three operations take two `vector.number@1`
operands over Q and a positive U64 attribute `states` giving the state count s. Use
consecutive zero-based coordinate labels on both vectors.

1. Start the automaton vector with s final weights. Append one record per symbol in
   zero-based symbol order. Each record contains the rank r followed by exactly
   s^(r+1) transition weights. Index the tensor in row-major order by the r child
   states from left to right and then the parent state. A leaf has rank zero and s
   weights.
2. List the tree's symbols in postorder in the second vector. Visit each child subtree
   from left to right before its parent. Each occurrence is a separate node.

Ranks and symbol IDs must be nonnegative integers representable in `int64_t`.
Validation checks even unused records. Each symbol consumes r completed subtrees
and pushes a single new subtree. An unknown symbol, a truncated record, too few
children or a final stack of size other than one gives `MESH_INVALID`.

| Operation | Exact pin | Result |
| --- | --- | --- |
| `tree.weight` | `S93.tree.weight.v1` | Sum of all run weights in Q |
| `tree.best` | `S93.tree.best.v1` | Largest run weight in Q |
| `tree.witness` | `S93.tree.witness.v1` | One maximizing state per node, as a Q vector in input order |

A run assigns a zero-based state to each node. Multiply the resulting transition
weights and the final weight of the root state. Every assignment counts, including
those of weight zero. For example, take s = 2, automaton
`[1,1, 0,1,2, 2,1,1,1,1,1,1,1,1]` and tree `[0,0,1]`. Each leaf contributes
either 1 or 2. Both root states give the same product. The sum is 2 × (1 + 2)² = 18,
the maximum is 4 and a witness is `[1,1,0]`.

### Contraction and costs

For a fixed parent state, sum over child state tuples. Each term multiplies the
transition entry by the child messages at the selected states. Child subtrees
are disjoint, so expansion counts every run once. A final dot product with the
root message gives the requested sum.

For the maximum, keep both attained endpoints of each subtree's range. Multiplying
two independent finite sets gives its minimum and maximum among the four endpoint
products, since multiplication is linear in either argument with the other fixed.
Apply this rule successively to all children and also to the final weight. A
negative factor can select a minimizing child. Retain the first attaining tuple
in table order on ties. For a witness, follow the saved tuples and endpoint choices
from the root down and read the resulting states with `vector.entry`.

For n nodes, m automaton entries and maximum used rank a, validation takes O(m+n)
work. The contraction visits s^(r+1) entries at a rank-r node and uses O(r+1)
scalar operations per entry. Ranks sum to n−1, giving O(n s^(a+1)) scalar work,
O(ns) message cells and O(m+n) indexing storage. A witness adds n output cells.
Admission uses the largest possible tensor fitting the explicit automaton and
the tree size. For the sum, a common denominator can include every transition
denominator once per node occurrence and each final denominator once. Allow
another n ceil(log₂ s) bits for the number of runs. A best product uses only
n+1 factors. These bounds can be conservative for inputs with unused symbols or
shared denominators. A grammar that generates a tree must first supply its explicit
traversal.

## S94 · Subset lattice transforms

For [S94](../specialists/S94.md), import a `vector.number@1` over Q with
consecutive zero-based IDs. A length N = 2ⁿ table uses bit i to indicate
membership of element i. No width attribute or external ground set is needed.
The singleton table represents n = 0. Empty and non-power-of-two tables are
invalid. Both operations require Q, so subtraction always stays in the domain.

For each mask S, `subset.zeta` returns the sum of f(T) over T ⊆ S.
Start with f and visit one bit at a time. Each cell with that bit set adds
the corresponding cell with it cleared. After the first k sweeps, the cell
contains exactly the contributions obtained by clearing any of those k bits.
The contributions are disjoint. Subtracting instead of adding reverses each
sweep, and sweeps for different bits commute. Use `subset.mobius` for this
inverse. Both operations return a new vector and leave the input alone.

For example, [1, 2, 4, 8] becomes [1, 3, 5, 15]. Reading index 2 gives
1 + 4 for the empty subset and the second singleton. Applying the inverse
to all four outputs recovers the original table.

Each transform copies N entries and performs nN/2 exact additions or
subtractions. Storage includes the full input and output, with one temporary
scalar per update. This remains exponential in n. For input width W the
product of all input denominators has at most NW bits. A signed sum can
require another n bits for the term count. Planning allows this worst case
even when the actual denominators are small. A sparse list must be expanded
before import.

## S95 · Certified matroid greedy optimization

Supply two `vector.number@1` values over Q with consecutive labels starting at zero.
The first describes a matroid, the second gives m rational weights in element order.
Pass one U64 attribute `rank` equal to the rank of the entire ground set. Each query
returns an exact Q vector of m indicators. Read slot j with `vector.entry` to learn
whether element j belongs to the solution.

| Representation | Maximum-weight independent set | Maximum-weight basis |
| --- | --- | --- |
| Undirected graph | `matroid.graphic_independent` | `matroid.graphic_basis` |
| Rational columns | `matroid.linear_independent` | `matroid.linear_basis` |

For a graph pack the vertex count V followed by m endpoint pairs. All entries must
be nonnegative signed 64-bit integers, and endpoints must be below V. Loops,
parallel edges, disconnected components and isolated vertices are valid. A basis spans
each component. For a matrix pack m consecutive columns of the same positive length
d, each in row order. The empty ground set uses just V or an empty matrix and rank zero.

For example, take the graph (3, 0,1, 0,1, 1,2) with weights (1,2,−1) and rank 2.
The two parallel edges compete for the same connection. The independent set has
indicators (0,1,0). The basis has indicators (0,1,1) because only the final edge
can connect vertex 2.

### Validation and optimality

Sort by decreasing weight with earlier positions first on ties. In a graph, joining
two distinct components preserves acyclicity. An edge within a component closes a
cycle. For rational columns, eliminate each candidate against earlier pivots using
exact arithmetic. A nonzero residual extends the span and supplies a new pivot.
Both tests implement matroid independence. The interface accepts no arbitrary
independence callback.

After each prefix the retained elements form a maximal independent subset of that
prefix. By exchange, every such subset has the prefix rank. Consequently no competing
independent set has a larger count in any prefix. Multiplying the prefix counts by
successive weight differences and summing proves optimality for nonnegative weights,
taking zero as the final comparison weight. For a basis, the last term is the last
weight times the common rank, so the argument also covers negative weights.

Independent queries include eligible zero-weight elements. They omit negative
elements from the answer but continue extending the internal basis to check rank.
A rank above m or above the row count for linear input is invalid. An otherwise
well-formed rank that disagrees with the computed rank gives `MESH_GUARANTEE`.
No partial selection is published on failure.

### Costs and checks

The stable sort takes O(m log(m+1)) comparisons. Graphic queries compress incident
vertices by sorting endpoints, then use union by size for m tests with O(m) scratch.
Linear queries at declared rank r take O(md(r+1)) scalar operations after sorting
and O(m+d(r+1)) scratch cells. A spare column detects an understated rank. Residual
entries are ratios of minors by elimination, and normalization divides two such
minors with a common denominator. On k rows and columns, clearing all denominators
bounds each minor by k² input widths plus a bound for the k! terms. The planner
also allows a product of two ratios and charges rational comparisons and arithmetic.

The tests enumerate all subsets of small instances, using graph reachability and
Gram determinants as independent oracles. They cover negative bridges, ties, zero
columns, rank mismatches and multi-limb fractions. The benchmark reads the closing
edge indicator on positive weighted cycles, comparing with a minimum-edge scan and
enumeration of every proper subset.

## S100 · Bounded observable Monte Carlo

[S100](../specialists/S100.md) evaluates a fixed observable on independent
uniform indices. Supply two canonical `vector.number@1` values over Q.
The model is [ε, δ, y₀, …, y(N−1)], with ε > 0, 0 < δ < 1 and a nonzero
power-of-two table size N. Each of the N indices has probability 1/N.
Repeated values therefore let you encode nonuniform dyadic masses.

The second vector is a nonempty tape of exact zeros and ones. Each consecutive
block of log₂ N bits, most significant first, selects one table entry. For a
singleton, supply one bit per draw, which is checked and ignored. Partial
blocks are invalid. Set the required U64 attribute `iid` to 1 only when
the model and sample count are fixed independently of the tape and the bits
come from independent fair draws. Mesh checks the encoding and cannot test
independence from one tape. Keep the tape to replay a result. Replays do
not add independent samples.

### Reading an estimate

`monte.estimate` returns [sample mean, total absolute error, confidence lower
bound, draw count]. Read each field with `vector.entry`. The exact precision
tag applies to these rational statistics. The population mean is covered
with the stated probability under the sampling assumptions. A sample with
zero observed events cannot certify absence of a rare event.

For example, [1, 1/2, 0, 2] and a six-bit replay tape [0, 1, 0, 1, 0, 1]
produce [1, 1, 1/2, 6]. The example illustrates decoding. A hand-picked
tape by itself gives no statistical evidence.

### Sample count and confidence

Scan every table entry to certify the range R = max y − min y. If R = 0,
return the common value, error zero and confidence one for any valid positive
draw count. Otherwise let q be the denominator of δ in lowest terms and
L = 1 + bit_length(q). Since ln(2/δ) ≤ log₂(2q) ≤ L, the integer draw
count M passes when

    2 M ε² ≥ R² L.

The exact comparison enforces the ceiling of this conservative requirement.
An insufficient number of complete draws returns `MESH_GUARANTEE` before
sampling. Choose a sufficient count before inspecting any bits. Under the
stated assumptions Hoeffding's two-sided bound gives
Pr(|sample mean − expectation| > ε) ≤ 2 exp(−2Mε²/R²) ≤ δ.
Rational accumulation and division add zero numerical error, leaving the
entire tolerance for sampling. For several prespecified estimates a union
bound gives simultaneous confidence at least max(0, 1 − Σδᵢ), even if the
estimates share a tape, provided each individual sampling assumption holds.

Work includes the table scan, all tape bits, M sample evaluations and rational
accumulation. The running denominator divides a product of denominators of
distinct visited entries. Its width can grow with min(M,N), and the count
adds logarithmic width. The two input vectors occupy explicit storage.
The finite table can also be averaged exactly by scanning it. This sampler
provides a reproducible statistical observation and makes no speedup claim
over that exact calculation.

### Reusing a circuit sampler

The [S59](../specialists/S59.md) callback interface can supply bits if the
selected coordinate is itself uniform on {0,1} and the draws are independent.
The integration check in `tests/specialists/monte_test.c` compiles a binary
axis with two permitted unit-weight values through S57, verifies its total
mass of two through S56 and checks both possible S59 one-bit draws. It
extracts the assignment coordinate after the two accounting fields, packs
24 coordinates into a rational vector and evaluates the table [−1, 1].
The balanced replay gives the exact population mean zero. A weighted or
constrained circuit generally does not have this uniform marginal. Do not
treat its coordinates or the accounting fields as fresh fair bits.
