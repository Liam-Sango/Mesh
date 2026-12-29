# Compiled discrete representations

The predicate `x OR y` accepts three binary assignments, `01`, `10` and
`11`. Once x is 1, a Boolean test can skip y. A counter must still
include both values of y. A sampler must choose between them. A family
of sets needs an explicit decision to make y optional.

The examples below follow `tests/fixtures/compiled.inc`, where x and y have
axis IDs 7 and 13. Each representation uses a directed acyclic graph so
several paths can share the same remaining computation.

## S56 · Count complete assignments

In [S56](../specialists/S56.md), the **scope** of a node is the set of
axes tested at or below it. Give value j of axis i a nonnegative rational
weight `w(i,j)`. The weight of an assignment is the product of its
literal weights. With unit weights the sum over satisfying assignments
is their count.

False and true have empty scope and masses 0 and 1. An AND node
multiplies its children's masses. This works because the importer checks
that their scopes are pairwise disjoint, so every combination of their
assignments gives a unique joint assignment.

A decision on i has one child per value j. The guard `i = j` makes the
alternatives disjoint even when two children are identical. The importer
checks that i is absent from every child scope. This is the supported
proof of determinism. An unrestricted OR of overlapping predicates could
count an assignment twice.

Let S be the decision's scope, T the scope of child j and
`W(a) = Σₖ w(a,k)`. The branch contributes

```text
w(i,j) × mass(child j) × ∏ W(a)  over a in S outside T and {i}.
```

Sum these contributions, then multiply the root mass by `W(a)` for each
axis absent from the root. These factors implement **smoothing**. For
`x OR y`, the x = 0 branch requires y = 1 and contributes 1 under unit
weights. The x = 1 branch goes directly to true and contributes 2.
With weights `[1,2]` for x and `[3,5]` for y the total becomes
`1 × 5 + 2 × (3 + 5) = 21`.

Direct import checks and computes scopes using a temporary table with
one byte per node and axis. For n axes, V nodes and E edges, the scope
and smoothing scans take `O(n(V + E))` visits. Account separately for
checking axis IDs, reading weights and exact arithmetic. The circuit
stores the masses, so `circuit.total` copies the result. For a positive
total, `circuit.witness` follows the first positive branch at each active
decision, visits every active AND child and fills skipped axes with their
first positive value. Zero total gives `MESH_INVALID` for this request.
A satisfying assignment could still exist with weight zero.

## S57 · Compile a frontier schedule

[S57](../specialists/S57.md) assigns axes in the supplied order. At step
i the **frontier** consists of earlier axes j with `forget_after[j] ≥ i`.
A state records their values. Test each local table when its last axis
arrives. The schedule must retain every axis in that table through this
step. The check rejects early forgetting even if a particular table
happens to be constant.

For `x OR y` the table in binary order is `[0,1,1,1]`. The schedule
`[1,1]` retains x through step 1. There is one state before assigning x
and two before assigning y. Reject the transition from x = 0 on y = 0.
The other three transitions accept. In general, two surviving prefixes
with the same frontier agree on every earlier value needed by a future
test. They can share a continuation.

Let `dᵢ` be the arity of axis i and let `Pᵢ` be the product of arities on
its frontier, with empty product 1. The layered circuit has
`2 + Σ Pᵢ` nodes including both terminals and `Σ dᵢ Pᵢ` edges. The
constructor covers every frontier assignment, including unreachable
ones. Charge the axis scans and table checks for transitions as well as
the storage for nodes, branches and weights. Under arity bound d and
frontier width w, each layer has at most `dʷ` states and `dʷ⁺¹` edges.

Even if an axis is forgotten immediately, each value gets an edge.
With 65 free binary axes this gives a single state per layer and
`2⁶⁵` paths. `frontier.compile` checks that every surviving edge advances
one layer or accepts at the last layer. Rejecting edges have zero mass.
This gives [S56](../specialists/S56.md) complete paths without a general
scope table. For binary axes with implicit unit weights, `frontier.bdd`
can also merge duplicate decisions, bypass equal children and pass the
result through the [S32](../specialists/S32.md) importer. Budget for
both reduction and the importer's quadratic validation scan.

## S58 · Represent families of sets

In a zero-suppressed decision diagram, terminal 0 means the empty family
and terminal 1 means the family containing just the empty set. The low
child lists sets excluding the current axis. The high child lists the
remainders after removing that axis from sets containing it. The two
classes are disjoint, so `set.count` adds their counts. Skipped axes are
absent and contribute no multiplicity.

For the nonempty subsets of `{7,13}`, the low branch at 7 requires 13.
The high branch at 7 permits either value of 13. Its decision at 13
has both children equal to terminal 1, giving two sets, `{7}` and
`{7,13}`. Removing that decision would lose the second set. The
reduction rule instead bypasses a decision whose high child is 0.
[S58](../specialists/S58.md) requires reduced inputs and rejects such a
node or a duplicate decision on import.

Union and intersection align the earliest remaining level of both
operands in a common axis order. At a skipped level the low branch keeps
the operand and the high branch is empty. The same rule explains why
`set.contains` returns false when the input includes a skipped axis.
A low-first traversal
gives the lexicographically first membership vector for `set.witness`.
The empty family has no witness. `set.enumerate` budgets for
`1 + n × limit` words and returns the number emitted followed by that
many rows of n bits.

## S59 · Sample a positive-mass assignment

For positive total Z, [S59](../specialists/S59.md) targets probability
`weight(x) / Z` for each satisfying assignment x. `circuit.prepare`
retains the circuit and computes conditional choices for each decision
and each axis. For ordered branch masses `b₀, …, bₖ`, skip zero masses
and choose j, conditional on reaching it, with probability
`bⱼ / (bⱼ + … + bₖ)`. Multiplying by the probabilities of passing all
earlier choices cancels the successive denominators and gives
`bⱼ / Σ bᵢ`. AND children use independent choices on disjoint scopes.
For each axis left unassigned, choose value j with probability
`w(i,j) / W(i)`. This distributes the smoothing factor across the
corresponding complete assignments.

For a reduced probability p/q strictly between zero and one, read
`k = ⌈log₂ q⌉` independent fair bits, most significant first. Reject
integers at least q and repeat. Of the q equally likely accepted
integers, exactly p are below p. Each attempt succeeds with probability
`q / 2ᵏ > 1/2`, so the expected cost is less than `2k` bits. A certain
choice takes no bits. The reported upper bound sums `2k` over all
prepared choices, including those a path may skip. Rejection can take
arbitrarily many attempts.

Use `circuit.sample` with the `bits` list of zero or one words for a
reproducible draw. With unit weights for `x OR y`, choose x = 0 with
probability 1/3. The tape `11 01 0` rejects 3, accepts 1 and therefore
selects x = 1. The final bit selects y = 0. The result `[5,8,1,0]`
reports five bits consumed, an upper bound of eight on the expected
cost for an unlimited stream, then the two coordinates.

For a live stream, `mesh_sampler_draw` accepts a `MeshRandomBit` callback
and a bit limit. Before reading, v1 prepays the work bound for that
limit and both v2 policies reserve it. The
callback must supply one independent fair bit per successful read and
must avoid reentering the context. Mesh propagates callback failures.
Exhaustion returns `MESH_BUFFER_SMALL` and leaves the output untouched.
The callback's reads have already happened.

**Record and replay the entire prefix on exhaustion.** Retry the same
draw from bit zero with the recorded bits followed by additional
independent fair bits and a larger limit. Restarting from fresh bits
can bias the result toward shorter paths. In the example, a two-bit
limit allows only `01` to finish. Both assignments with x = 1 need a
third bit to choose y. Discarding exhausted attempts would therefore
return `01` every time.

## S60 · Sum numeric functions over binary axes

An algebraic decision diagram represents a function with integer or
rational leaves. [S60](../specialists/S60.md) compares canonical exact
values, so `1/2` and `2/4` share a leaf. It merges identical decisions
and bypasses nodes with equal children. A skipped axis is free. Pointwise
addition and multiplication align two diagrams in the same domain and
axis order, reusing the unchanged operand on both branches when it
skips the current level.

Give terminals level n. Let F be the sum from a node's level downward.
At a terminal F is the leaf value. For each edge from level i to level j
add `2^(j − i − 1) × F(child)` to the parent's sum. Each intervening
binary axis doubles the number of completions. Multiply the root sum by
`2^level(root)` to include axes before the root. The indicator of
`x OR y` gives `1 + 2 × 1 = 3`. A constant leaf c gives `2ⁿ × c`.
`function.weighted_sum` builds the pointwise product with a second
diagram and sums it. Budget for that intermediate diagram even when
the answer is a scalar.

## Budget for pairs and collisions

For binary operations in S58 and S60, count every diagram cell including
terminals. With U and V input cells, the dense memo table has `P = U × V`
slots. The traversal visits at most P distinct pairs. The result reserves
capacity for P cells even if reduction merges most of them. Hash buckets
accelerate lookup, but equality still requires comparing the complete
key. The work bound allows all keys to collide.

For a charged coefficient width B in bits, the collision scan alone costs
`P² × (16 + floor(B / 8))` work units. Two 50-cell diagrams give
`P = 2,500`, so even the factor 16 costs 100,000,000 units. Adding the
table and traversal charges exceeds the default work budget. Wider
rational arithmetic can increase the estimate further. Check the
[context budget](../guides/resource-budgets.md) against the input sizes
and intermediate bounds before relying on a small reduced output.
