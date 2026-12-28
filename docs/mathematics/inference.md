# Exact inference on a supplied tree

Consider three binary variables x, y and z. A model has two factors
`A(x,y) = [[1,2],[3,4]] / 2` and `B(y,z) = [[2,1],[4,3]]`. The joint
weight is `A(x,y) B(y,z)`. For a longer chain the number of assignments
doubles with each additional binary variable, while each adjacent pair
still has only four assignments. The algorithms below exploit that
difference when the caller can supply suitable bags.

[Supply the model and read the outputs](../guides/combining-specialists.md#reuse-a-checked-factor-model).
The worked numbers also appear in the independent enumeration in
`tests/fixtures/inference.inc`.

## S51 · Check the decomposition

A bag lists the axis positions of a local table. Its parent must come
earlier in the array, except for the root at position zero, whose parent
is zero. Following parent links therefore leads to the root. Assign each
factor to a bag containing all its unconditioned axes. Every unconditioned
axis must occur somewhere, even if no factor mentions it.

The **running intersection condition** says that the bags containing a
particular axis form a connected subtree. Equivalently, for an axis in
`r > 0` bags, exactly `r − 1` parent-child edges must have the axis at both
ends. This follows because any subgraph of a tree is a forest. Removing
one tree edge now divides the factors into two sets. Any unconditioned
variable used by both sets must occur at both ends of that edge. Their
intersection, the **separator**, therefore contains everything the two
sides must agree on.

For the example choose root `{x,y}` and child `{y,z}`. Their separator is
`{y}`. The width is one less than the largest bag size. For a bag or
separator T define `P(T) = ∏ arity(i)` over its members, with empty
product one. Width is 1, the largest bag product is 4, and the separator
product is 2. Reading the child with [inference.bag](../reference/operations/inference.bag.md)
returns `[1,4,4,2,1,1]`. The final two words mean one shared axis at
position 1. Width is reported as zero if all bags are empty. Validation
checks the supplied decomposition without establishing minimum width.

The [S33 bridge](../specialists/S33.md) reads scopes from 63-bit masks.
Native [S51](../specialists/S51.md) lists use axis positions directly,
so a chain can have more than 63 axes. The checked sizes of individual
tables, coefficient growth and the context budget still limit admission.

## S52 · Prepare and reuse messages

Fix a separator assignment. A directed message sums the product of all
factors on the sending side over the remaining variables on that side.
To compute it at a bag, multiply the locally owned factors by every incoming
message except the one from the destination, then sum out the bag axes
outside the separator. The separation property proves this recurrence by
induction from the leaves. Prefix and suffix products can exclude a
neighbor without dividing by its message, including when a weight is zero.

An inward pass computes the root total. An outward pass supplies the
opposite messages. At any bag, multiplying local factors by all incoming
messages gives its unnormalized marginal. In the example, the child sends
`[3,7]` after summing over z. The root sends `[2,3]` after summing over x.
The two bag marginals are `[[3/2,7],[9/2,14]]` and `[[4,2],[12,9]]`.
Each sums to 27. The shared marginal on y is `[6,21]` from either side.

Natural weights use ordinary addition and multiplication. Nonnegative
rational weights allow exact fractional results. Boolean arithmetic uses
OR and AND. In min-plus arithmetic, aggregation takes a minimum and
combination adds costs. Thus the same recurrence can answer feasibility
and minimum-cost questions. Only a suitable normalized weight model
supports a probability interpretation.

Use [S52](../specialists/S52.md) with an empty cutset. Preparing messages
retains bag tables and directed separator tables. Their total cell count
scales with `Σ P(bag) + 2 Σ P(separator)`, counting one separator per
edge. Retrieving a full marginal still needs space for its entries.

## S53 · Condition on a cutset

Fix a set C of axes and retain their positions in factor scopes but omit
them from the residual bags. Each assignment to C selects one slice of
every affected factor. These cases partition the full assignment space,
so aggregating their residual totals gives exactly the original answer.
The cost is proportional to `P(C)` residual passes, with reusable scratch
space. A small reduction in bag size may be poor compensation for a large
cutset.

Conditioning on y in the example leaves singleton bags for x and z.
The two cases give `2 × 3 = 6` and `3 × 7 = 21`. The total is again 27.
For Boolean or integral min-plus data, [S53](../specialists/S53.md) can
also recover a witness. Include the cutset coordinates when checking
its feasibility or cost against the original factors.

## S54 · Weight additive observations

For a local weight w and vector of signed observations h, store the pair
`(w, w h)`. Add pairs component by component. Multiply them by the rule

```text
(a, A) × (b, B) = (ab, aB + bA).
```

Indeed, if A and B are the weighted contributions for two groups of
factors, the new weighted contribution is the product weight times the
sum of the two observations. Applying the message recurrence therefore
accumulates total mass Z and weighted sums H, including any correlations
in the model. For `h = (x − y) + z` the example gives `Z = 27` and
`H = 17/2`. The expectation is `17/54`.

[S54](../specialists/S54.md) requires rational weights. Each extra
statistic adds one component per cell. The statistics request returns
`[Z, H₁, …]`. Normalization requires positive mass and returns only the
quotients `[H₁/Z, …]`. A zero mass makes a normalized expectation
undefined, even when every weighted sum is zero.

## S55 · Recover the lowest-cost assignments

For a fixed separator assignment, the cost of a compatible completion
outside a subtree is independent of which internal assignment produced
that boundary. An internal choice ranked below k already has k choices
that extend with that same completion at no higher cost. With consistent
lexicographic tie breaking, retaining the first k distinct choices per
separator assignment suffices. Combining child lists can require up to
`k²` pairs for one join. Full coordinate rows permit deterministic tie
comparisons and traceback.

Use the **integer numerators** of A and the entries of B as additive
costs. The eight assignments in binary order cost `3, 2, 6, 5, 5, 4, 8, 7`.
At k = 4 the assignments are `001, 000, 101, 011`. Both `011` and
`100` cost 5, so the former wins the last slot. [S55](../specialists/S55.md)
uses integral min-plus costs, a positive k and an empty cutset. Costs must
fit the checked signed 64-bit arithmetic. Each output record uses one
cost word plus one coordinate word per axis.

## Estimate work before choosing a tree

For each bag T, count one visit plus its axis count, add one plus the
scope length of every factor it owns, and add one plus the separator
length for each child. Multiply by `P(T)` and sum over bags to get V.
This counts local table and index traversal. Coefficient widths and the
number of statistics affect the cost of each arithmetic operation.

For traceback on n axes, a conservative work bound for ordered insertion
is `O(P(C) V (n + 1) (k + 1)³)`. A join can compare each candidate with
k retained rows of length proportional to n. For S55 the case count is
one. For a conditioned S53 witness use k = 1 and include every cutset
assignment. Account separately for the full retained rows at each
separator state and the exported output. These operation estimates do
not predict elapsed time or replace [context accounting](../guides/resource-budgets.md).
