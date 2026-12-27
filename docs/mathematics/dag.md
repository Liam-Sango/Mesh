# Weighted directed acyclic graphs

## S35 · Numeric edges and path semantics

The [single-source integer route](process.md) counts every stored edge for
reachability. The numeric route uses the additive zero of its semiring.
For example, a single natural edge weighted zero carries no path mass and
gives no reachability in this route. A min-plus edge of cost zero is usable.

`graph.dag@1/numeric-input` stores topologically numbered vertices, forward
edges in nondecreasing source order, and sorted, nonempty source and sink sets.
Parallel edges are distinct. We initialize each source with the semiring unit
and propagate `value[to] += value[from] * weight` over edges. Summing the sink
values counts every source-to-sink path, including an empty path where a vertex
belongs to both sets. Natural weights sum path multiplicities. Rational weights
must be nonnegative. Boolean uses OR/AND. Min-plus uses minimum/addition with
positive infinity as zero and finite zero as one.

`graph.reachability` treats nonzero semiring edges as present.
`graph.shortest_path` requires min-plus and returns distance and a vertex
vector. It retains the first predecessor on equal distances and chooses the
lowest numbered sink on ties. An unreachable shortest path returns
`MESH_INVALID`. Zero-weight min-plus edges are present. Positive infinity is
absent.

## Why one pass suffices

After processing the outgoing edges of a vertex, its accumulated value is
the sum of the weights of paths ending there. Strictly increasing edge
endpoints make this a topological induction. The descriptor and scalar
operation counts are O(V+E).

For natural weights, initialize the remaining mass to the number of sources.
For each vertex, replace its mass in the unprocessed set with the mass
distributed to its successors. This step increases the total remaining mass
by a factor of at most the larger of one and the total outgoing weight.
A row with one unit-weight edge adds zero growth bits. Parallel unit edges
add the ceiling of the base-two logarithm of their count. Summing the
vertex values at the sinks adds at most the ceiling of the base-two
logarithm of the sink count. Import records the resulting width bound for
admission of path totals. Rational admission also accounts conservatively
for denominator products.

## Min-plus coefficient bounds

Min-plus path sums lift to a common denominator of the finite edge costs.
A path visits each vertex at most once, so its length is at most the
smaller of the edge count and one less than the vertex count. Import bounds
the numerator by the maximum numerator width, the logarithm of the path
length and the logarithm of that common denominator. The same bound serves
a retained cost and each proposed finite cost before taking a minimum.
The probe reserves wider temporaries for the cross-products used in exact
comparison and rational addition. The common denominator covers the whole
graph, so disjoint branches can contribute to the same admission bound.
The planner also checks work, temporary memory, and witness emission.
