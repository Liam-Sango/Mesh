# Finite graphs, decision diagrams and factor graphs

## S36 · Explicit finite graph reachability

`graph.csr@1` imports the directed adjacency representation declared in
`mesh/formats/structured_discrete.h`. Import validates all offsets and
endpoints and permits cycles and repeated edges. `graph.reachability` uses BFS and
returns a packed bitset, including the source. `graph.witness_path` returns a
shortest path chosen by BFS adjacency order, or `MESH_INVALID` if unreachable.
`graph.scc` uses iterative two-pass traversal and returns one component label
per vertex. Labels are deterministic but carry no ordering guarantee. Each
operation uses O(V+E) work and temporary space. Explicit output is charged.

CSR import reserves validation of each row boundary and edge, plus the
retained payload's initialization and copy. BFS enqueues each visited
vertex at most once and scans each outgoing edge of those vertices once.
The bound includes initializing parent slots, materializing the output
and, for a witness, following and reversing at most V parent links. SCC
also constructs the reverse rows and scans each edge at most once in
each DFS pass. Before admitting the call Mesh reserves the workspace
clear, reverse-row copies where applicable, and retained result bytes.
The export checks its separate output and work limits.

## S32 · Reduced ordered binary decision diagrams

`bool.robdd@1` takes a fixed axis order and topologically numbered nodes.
Terminals are 0 and 1. Admission verifies strict level ordering and rejects
redundant or duplicate nodes. Boolean apply memoizes the pairs reachable from
the input roots. Complement and conditioning compact their results to the
reachable nodes. The output reports the stored node count and the original
ordered axis labels. The Boolean diagram needs one coefficient bit. An exact count of
assignments needs at most `n + 1` bits for `n` axes, including skipped levels.
For example, `x₀ OR x₂` on four axes accepts 12 assignments. The high
branch of `x₀` leaves three free bits, giving eight assignments. The low
branch requires `x₂ = 1` and leaves two free bits, giving four.

The witness chooses zero whenever possible, including skipped levels. The
implementation admits a conservative O((U+2)(V+2)) pair table and uses
linear unique-table scans, so work can be quadratic in that bound.

## S33 · Bounded-width factor graphs

`factor.graph@1` supplies finite axis arities, scoped row-major tables, and
an explicit elimination order. Unlisted axes are retained, in axis order.
Import symbolically simulates bucket fill and rejects a bucket exceeding
`max_terms`. The planner charges that validation and a marginal request
checks the explicit retained-table size. Imports and marginals expose the
axis labels and arities of the resulting graph. Interval tables report
binary64 coefficient width.
Compact point evaluation looks up one entry per factor.
An identity unary factor gives isolated axes their proper contribution. Each
elimination combines only factors in its bucket, sums the eliminated axis in
the selected semiring, and retains the resulting scoped table. Marginals are
returned as a one-factor graph. `function.evaluate` inspects a point. Boolean
and min-plus witnesses store charged choices and trace them back in reverse
elimination order. Work and storage bounds include intermediate tables and
conservative coefficient widths. Each expanded term uses at most one entry
per original factor. Rational sums can use a common denominator over the
original factor entries, with additional numerator growth bounded by the
number of eliminated assignments. A min-plus reduction selects one candidate
sum, so its width depends on the number of factors in that sum.
Work counts at most one visit per assignment in each eliminated bucket and a
final visit per retained cell. Each visit scans the factor slots and charges
its scalar operations at the admitted width.

### Normalization and observables

`distribution.normalize` divides nonnegative Q or interval weights by the
positive total by appending a scalar factor. Q totals must be positive, and
interval totals must have a strictly positive lower endpoint.
The scalar factor contributes one extra width term to the rational bound.
`distribution.expectation` takes the weights and a
second graph containing one observable factor, then divides their contracted
total by the weight total. Axis IDs and arities must match exactly. The
observable scope must be contained in one weight factor's scope, which keeps
the verified elimination widths valid. Import signed Q or interval observables
with `factor.graph@1/observable-input` and the same input structure. The
format requires exactly one factor. Its persistent observable tag prevents its use as
probability weights, including after marginalization. The ordinary
`factor.graph@1` import continues to require nonnegative probability factors.
The unit-mass operation uses the exact certificate on a Q distribution or the
interval certificate issued by normalization. For an interval distribution,
its contraction encloses the expectations of the normalized source family.
Shared plans can reuse the appended normalizing factor.

The fixed bitmask representation admits at most 63 axes. Each explicit bucket
and marginal output is charged against `max_terms`, and arithmetic, traceback,
coefficient limbs and retained bytes are charged to their resource budgets.
