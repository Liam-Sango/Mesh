# G3 mathematical specification

[Product](product.md) · [Operations](operations.md) · [Proof index](proofs.md) · [Routes](specialists.md) · [Tests](verification.md)

The analyst supplies the probabilistic model. Mesh must compute
**the same entire law** and the same answers after every supported
action. Equality on a sample of marginal probabilities cannot establish
the law. We use exact finite sums, products and comparisons throughout.

## IN-M01 · Model and entry

| Symbol | Meaning |
| --- | --- |
| $n,i,d_i$ | Number of axes, zero-based position and positive finite arity. Each state has a label and index in $D_i=\{0,\ldots,d_i-1\}$. |
| $\Omega,x,x_S$ | Assignment space $\prod_i D_i$, one assignment and its projection onto an ordered scope. |
| $S_a,\phi_a$ | Distinct positions in factor $a$ and its complete table of nonnegative rational weights. The empty scope is a scalar. |
| $P(S)$ | Table length $\prod_{i\in S}d_i$, with empty product one. |
| $w,Z$ | Unnormalized weight of a world and its total mass. Probabilities are dimensionless. |
| $e,Z_e$ | Current collection of observation factors and resulting mass. |
| $B_t,S_{tu},C$ | Bag at node $t$, intersection of adjacent bags and a cutset. |
| $h,\theta$ | Signed integer local score in declared count or cost units and a candidate model parameter. |

Scopes are ordered. The last coordinate varies fastest. For the first
axis $i$ and remaining list $R$, the zero-based offset is
$x_iP(R)+\mathrm{offset}(R)$, with empty offset zero. Check arities,
uniqueness, labels and lengths. Permuting a scope requires permuting
every row by coordinate, including score components. The [engineering
limits](architecture.md) apply before any allocation.

The direct oracle visits each world exactly once, multiplies its local
entries, adds the result to each matching query row and tracks the
highest weight in declared order. Define

$$
w(x)=\prod_a\phi_a(x_{S_a}),\qquad
Z=\sum_{x\in\Omega} w(x),\qquad p(x)=w(x)/Z.
$$

Require $Z>0$ for the base model. A Bayesian network supplies one
conditional table per axis and an acyclic parent graph. Every conditional
row sums to one including rows of unreachable parents. In topological
order, extending each prefix of mass $p$ by a row $(q_i)$ contributes
$\sum_i p q_i=p$. Starting at mass one gives $Z=1$. Check arbitrary
undirected potentials by computing $Z$. Nonnegative weights, domain
bounds and the DAG certificate are runtime obligations.

A supplied factor graph **defines** the full distribution. An explicit
joint table may enter as one factor, at its full cost. Any further
decomposition needs a pointwise product identity on every admissible
assignment. A prior can be multiplied into exactly one incident factor.
Neither dropping the prior nor applying it to every edge is valid.
For instance the uniform law on two bits and equal mass on only 00
and 11 have the same singleton marginals and different joint laws.

## IN-M02 · Evidence and observation

For each variable use a replaceable slot with likelihood vector
$e_i:D_i\to\mathbb Q_{\ge0}$. An empty slot is all ones. A hard
observation is one at the observed state and zero elsewhere. An
observation command replaces its slot. Multiple simultaneous independent
observation channels require distinct declared factors. Soft likelihoods
are weights and need not sum to one.

$$
w_e(x)=w(x)\prod_i e_i(x_i),\quad Z_e=\sum_x w_e(x),\quad
p_e(x)=w_e(x)/Z_e.
$$

Report $Z_e$, $Z_e/Z$ and the type of evidence. For hard evidence
$Z_e/Z$ is its probability. For arbitrary likelihoods it is the
expected likelihood. For $Z_e=0$ keep the accepted observations,
return `impossible` and no posterior, explanation or conditional
ranking. This is distinct from malformed input and a budget refusal.
Retraction restores a neutral slot even if its old weight was zero.

Compute the base mass once for each validated model without observation
or event factors. Keep this positive rational across evidence edits.
Compute the active mass separately, before any temporary query mask.
By distributing the constant denominator,

$$
Z_e/Z=\sum_x (w(x)/Z)\prod_i e_i(x_i).
$$

If the two exact masses are exported as $a/d$ and $b/d$ in base and
active order, use $b/a$ with $a,d>0$. This ratio is defined at $b=0$
and may exceed one. Divide the event numerator by the **active** mass
only when positive. [T24](verification.md) checks all three quantities
with a nonunit base and nonunit active mass.

For query axes $Q$ in user order compute for every tuple $q$

$$
u_Q(q)=\sum_{x:x_Q=q}w_e(x),\qquad p_e(Q=q)=u_Q(q)/Z_e.
$$

The empty marginal contains one mass. A full query requests all
$P(Q)$ rows, in order, including zeros. Repeated requests remain
repeated. An event is a conjunction of allowed state sets on named
axes or its complement. Multiply by its indicators and reduce for the
numerator. For a complement subtract that mass from $Z_e$. Represent
a more general predicate by a supplied deterministic factor and output
axis. A temporary query leaves the persistent evidence untouched.

## IN-M03 · Elimination and separator contract

For axis $i$, form the product of the current factors mentioning $i$,
sum over all $d_i$ states and replace that bucket by the resulting
table on the remaining union of scopes. An isolated variable contributes
$d_i$ in sum mode. Factors outside the bucket are independent of $i$,
so distributivity preserves every assignment of the other variables.
Eliminating any permutation of the same distinct axes gives the same
field by finite sum interchange. Retaining $Q$ gives M02.

A decomposition has a rooted tree of bags. Each factor belongs to
exactly one bag containing its whole residual scope. Cover even isolated
axes. An axis occurs in a connected subtree. On cutting an edge, any
variable used by factors on both sides must occur at both endpoints,
hence in $S_{tu}=B_t\cap B_u$. Check the stronger operational invariant
at every binary join too. No axis eliminated in either input can occur
in an opposite input factor. An elimination schedule owns each original
factor once and hides exactly the complement of $Q$, once each.
This rule includes evidence, prior, event and isolated-variable slots.

Build a legal schedule by rooting at an output bag, multiplying its
owned rows with incoming messages, and eliminating the axes private to
each sending side. Add neutral unary factors for isolated axes where
needed. A retained query spanning several bags can use a new decomposition
with that query as a clique, a suitable variable order, or successive
indicator queries for all requested tuples. Price the chosen operation
and output. Never multiply separate normalized marginals to infer a
joint answer. For the indicator route use one independent temporary unary
mask per retained axis. On $Q$ the product is one at the selected tuple
and zero on every other block. The residual sum equals $u_Q(q)$, even if
a persistent observation excludes that tuple. The same one-hot rule in
maximum mode gives the best completion of a pinned prefix. See
[O05–09](operations.md) for the proof, conditional solves and costs.

## IN-M04 · Messages and conditioning

For a fixed separator tuple $s$, write $L_t$ for the product of factors
owned by $t$. The directed message is

$$
m_{t\to u}(s)=\sum_{x_{B_t\setminus S_{tu}}}
L_t(x_{B_t})\prod_{v\in N(t)\setminus\{u\}}m_{v\to t}(x_{S_{vt}}).
$$

At a leaf this sums exactly its private assignments. At an internal
node, M03 makes child-private assignments independent **conditional on
the separator data**. The product of the child sums is precisely the
sum over compatible combinations. Induct to the root. Reroot for the
opposite directions. The product of local factors and all incident
incoming messages gives the unnormalized bag marginal. Reduce it again
for any contained query. Exclude a recipient directly, using prefix
and suffix products where useful. Dividing by an incoming message
would fail for zero mass.

A cutset $C$ partitions assignments into $P(C)$ disjoint cases. Slice
affected factors for each case, solve the residual problem and sum
unnormalized results before dividing by the combined mass. Apply any
evidence before reduction. Merely enumerating a cutset does not insert
an observation. Empty residual scopes retain their scalar weights.

[The Lean schedule](../formal/Inference/Messages.lean) uses inputs,
binary products and hiding blocks of variables. Each subtree is equal
to direct enumeration over exactly its hidden coordinates at **every**
outside assignment. This supplies an invariant for either message
direction, full totals and unreduced joint points. Tree construction
need not find a minimum-width order.

## IN-M05 · Updates, edits and persistence

A stored state is related to the conventional state when domains, IDs,
factor definitions, graph, observation slots, ordered requests, cursor
and model revision agree, the decoded weight of every world agrees
and each valid cached table equals the reduction of its contributing
slots for the recorded layout, mode and domains. Use M01 for entry.

For unchanged domains and an unchanged schedule, mark at least every
modified factor ID dirty. A cached node whose contributing slots avoid
this set still reads identical values at every coordinate. Otherwise
refresh from its children, recursively reusing clean regions. Induction
on the schedule proves equality to a fresh calculation. This criterion
is sufficient, not a test for every possible algebraic coincidence.
An inward message on an edited branch may change all required outward
messages. Report which directions are needed. There is no general
promise of local cost for all observations.

Replacement changes the original factor, including all normalizing
entries. Retraction assigns ones. Reordering variables, changing arity,
scopes, topology, mode or score layout requires recertification and
fresh affected caches. Model edits start a new validated job. A rejected
edit leaves the last committed state intact. A batch is one transition.
Construct the complete new slot map first, including cleared slots,
and invalidate the union of all changed dependencies.

For each live soft observation match the external axis ID first. Let
$L$ be the old list of unique state names and $D$ the proposed list.
Require equal lengths. For each destination index $j$ find the index
$i$ with $L_i=D_j$, reject an absent or already used index, and stage
$e'_j=e_i$. Every old index is consumed once, so the staged vector
preserves the likelihood at each named state. Regenerate event masks
by name as well. Holding the other coordinates fixed, each sum of
a weight times this likelihood permutes exactly if the mechanism is
unchanged by label. This includes a masked sum. A changed mechanism
requires a new base and active mass even when the retained likelihoods
are identical. Validate the new base and prepare fresh messages before
publishing. On any failure retain the prior revision, factors, evidence
and messages. Apply the same check independently to each live slot,
committing only when all succeed.

Checkpoint both
canonical models, active evidence, revisions and cursor. The replay
bundle also holds the actions and their imported inputs. A restored
cache is empty and recomputed. Applying the per-action identity to each prefix
proves equality of all future results, including ordered duplicates and
undefined cases. Do not serialize transient library handles.

## IN-M06 · Explanation

For $Z_e>0$ a most probable complete assignment maximizes $w_e(x)$.
Use the same schedule with maximum replacing addition. Multiplication
by any nonnegative outside contribution preserves maxima, including a
zero contribution. The empty maximum has score zero. The maximum over
all disjoint blocks is their largest maximum. Thus the hidden-axis
induction also proves the score. Read the positive root score $b$.
In declared variable order select the first state whose prefix-constrained
completion can still achieve $b$. Continue until the tuple is complete.
The first possible block and its first possible completion give the
lexicographically first optimum. Recompute its original weight and
return $b$ and $b/Z_e$. No assignment is returned when all weights vanish.
This differs from independently maximizing each variable or finding
the mode of a partially marginalized subset.

## IN-M07 · Reliability, loss and modifications

For the chosen failure event $F$, risk is $p_e(F)$ and reliability is
$1-p_e(F)$. An unavailable component may simply lack power. In the
radial fixture a local branch outage is the joint event of an operational
supply and an unavailable feeder. Keep those events distinct.

With local additive scores $h_a$ store $(w,w h_a)$ at a factor row.
Add pairs componentwise. Multiplication is

$$
(a,A)(b,B)=(ab,aB+bA).
$$

This equals the combined mass and mass times the sum of the two scores.
Distributivity over disjoint choices therefore gives
$(Z_e,\sum_x w_e(x)\sum_a h_a(x_{S_a}))$. Divide only at positive
mass. Use one component per score, and attach a variable score to exactly
one owner. Signed scores are allowed. Score arithmetic never changes
the probability weight.

For any valid schedule, induct on its subtrees. At a join each score
depends only on its owner scope, so each cross term factors across
private coordinates. At a hide node sum both components over the same
states. Linearity permits negative scores. The owner permutation counts
each contribution once. Thus the second component is the weighted sum
over the original assignments for every fixed outside tuple. The
[score proof](../formal/Inference/Scores.lean) also covers ordered reads
and an undefined mean at zero mass. A changed model, observation or
score requires a new complete scored preparation. A regional mass
alone cannot recover the score channel.

For each candidate $i$, replace specified full mechanisms, restore the
same intended evidence and event by ID and validate the new model.
Compare risks $u/Z_e$ and $u_i/Z_{e,i}$ using cross multiplication.
Report $\Delta_i=u/Z_e-u_i/Z_{e,i}$ and, for positive cost $c_i$,
$\Delta_i/c_i$. Rank each metric descending with case-sensitive ascending ASCII candidate
ID as final tie break. For a bounded reference ordering assign each ID
its ordinal in that ASCII sort. Process valid records from last to first,
inserting each before the first row that it outranks. Use both positive
costs as extra denominator factors for the per-cost comparison. A negative
change remains eligible. A missing event or nonpositive cost is invalid.
Zero evidence at either endpoint gives no benefit or rank.
Report undefined candidates separately. A normalized finite change per
nonzero parameter increment is a secant, with both endpoints supplied.
This is a model comparison. Observing a working component does not
change its failure mechanism. Interpret interventions only to the extent
that the supplied directed mechanisms justify them.

## IN-M08 · Worked models

### Radial distribution

Availability states are 0 up and 1 down. Axis 0 is the supply with
failure probability $1/64$. Axes 1–8 are feeders. Loads begin at 9,
six per feeder. For the longer fixtures assign load $j$ to
$1+(\lfloor(j-9)/6\rfloor\bmod8)$. For an operational parent, feeder
failure probability is $1/32$ and load failure probability is $1/16$.
A down parent forces a down child. All local failures are conditionally
independent given their parents. The input is a synthetic Bayesian tree.

The row-major supply/first-feeder pair after absorbing the prior is
$(1953,63,0,32)/2048$. Other incoming feeder tables are
$(31,1,0,32)/32$ and load tables are $(15,1,0,16)/16$.
The first feeder has outage probability $95/2048$. Other unobserved
subtrees each sum to one. If its first two loads are down, the mass is

$$
Z_e=95/2048+(1953/2048)(1/16)^2=26273/524288.
$$

The feeder posterior is $24320/26273$. Of the same denominator,
$8192$ counts upstream outage and $16128$ local feeder outage. A live
load on another feeder rules out supply failure. Given a working supply
its likelihood on that branch is $(31/32)(15/16)$. This leaves the
first feeder posterior $256/287$. All 48 loads working has probability
$(63/64)(31/32)^8(15/16)^{48}$. Its complement is a system outage
defined as losing at least one load. A down supply and an operational
load yield zero mass.

**Complete explanations.** With just the supply, first feeder and two
observed down loads, the best tuple is 0111 with weight $16128/524288$.
The other nonzero possibilities have numerators $8192$ and $1953$.
An unobserved subtree sums to one, but its best completion generally
weighs less. In Radial57 with the same evidence, given a live supply,
a silent feeder's best contribution is $a=(31/32)(15/16)^6>1/32$.
On the observed branch $(31/32)(1/16)^2(15/16)^4<1/32$, so a down
feeder wins there. This gives one candidate with the first branch down
and all others up. Its weight $(63/64)(1/32)a^7$ is less than $1/64$.
A failed supply forces all 57 states down and gives exactly $1/64$.
That complete tuple therefore wins with posterior $8192/26273$.
Using the sum reduction for silent branches in M06 would give the
wrong winner.

### Redundant paths

Let a common source fail with probability $1/4$. Given power, paths
$A,B$ fail independently with rates $a,1/2$. Without power both fail.
The three-state output $Y=A+B$ counts lost paths. Outage $Y=2$ has
probability $1/4+(3/4)a/2$. Changing $a$ from $1/2$ to $1/4$ changes
risk from $7/16$ to $11/32$, a reduction of $3/32$. This graph has
two routes and a shared cause. With B removed, encode the same outage
test by $Y=2A$. The middle label becomes unreachable. Failure then has
probability $1/4+(3/4)a$, hence $5/8$ at the base rate. Reintroduce B
by restoring both its mechanism and the old Y table. Retain the evidence
on Y by label and reject removal while B itself is observed. The dependencies cannot be replaced
by independent path marginals.

## IN-M09 · Storage, arithmetic and limits

An explicit table contains $\prod_i d_i$ entries. A set of local factors
contains $\sum_a P(S_a)$. For a binary tree with $n\ge2$, absorb the
prior as above. There are $n-1$ edges and $4(n-1)$ entries. A single
isolated vertex needs its own prior. The 57-axis example gives

$$
2^{57}=144115188075855872,\quad 4(57-1)=224,\quad
2^{57}/224\approx 6.43371375338642\cdot10^{14}.
$$

At eight bytes per slot these are $2^{60}$ bytes (1 EiB) and 1,792
bytes. This is an equal-width coefficient illustration. Exact rational
weights generally require variable width. Even the all-up probability
uses a 239-bit denominator. The count includes zero-weight worlds.
A streaming enumerator need never store the complete table.

Before folding, the Bayesian model has 226 entries, including two for
the prior. Count both representations while both are live. For a
prepared tree the logical bag and two-direction separator tables contain

$$
(1+s)\left(\sum_t P(B_t)+2\sum_{tu}P(S_{tu})\right)
$$

numeric cells for $s$ additive statistics. The 56 pair bags and 55
one-axis separators give 444 cells before statistics. R05 also reserves
two directional slots for the root's empty separator. The actual numeric
cache has $(444+2)(1+s)$ cells, hence 446 without scores and 892 with
one. Count bytes by the actual numeric and limb allocations.
The 224 figure excludes observation factors, all caches,
scores, labels, graph storage, descriptors, scratch and outputs.
For binary width $w$ the largest bag contains $2^{w+1}$ cells.
Width here refers to the supplied decomposition. Count the actual
arity product for heterogeneous states.

A dense enumeration visits $\prod_i d_i$ assignments. Per bag count
$P(B_t)$ times its local factor lookups, adjacent message reads and
index work. With prefix products, scalar cell work for a two-way pass
is of order $(1+s)\sum_t P(B_t)(1+f_t+\deg t)$ for $f_t$ owned
factors, plus scope indexing and construction. A cutset multiplies
residual passes by $P(C)$. Count each M06 prefix solve unless a valid
traceback avoids it. For $k$ repeated solves count one build, $k$
queries, every triggered refresh, output and teardown. Bound and
record all simultaneous representations including replacement values
and both verification and production caches where present.

Build a ledger by phase. For each visit to bag $t$, let $V_t$ bound
the per-tuple work. Include axis decoding, each factor and separator
index and lookup, arithmetic by channel, and result writes. Use a row
per pass or direction, including repeated passes without prefix reuse.
Then $\sum_t P(B_t)V_t \le P_{\max}\sum_t V_t$. Count setup, export
and bit costs separately. For direct enumeration account for the state
cursor, weights, factor reads and requested accumulator. For bucket
elimination count every input, product and output table actually live
during each elimination, including overlapping buckets. Charge a
streaming product for its live scratch and every recomputation. Count
both directions for the conventional tree pass.

At each allocation or release boundary total the distinct live byte
extents. Peak is the maximum of these sums. Include input bytes,
canonical rows, import descriptors, build scratch, retained handles,
regional and scored caches, old and new values during edits, temporary
limbs, verification and output buffers. Include partial construction
and cleanup on refusal. Record file bytes and process peaks separately.
The [bounds](../formal/Inference/Allocation.lean) apply to a supplied
ledger. Completeness of the ledger needs execution checks.

For each rational factor let $L_a$ be the LCM of row denominators and
$U_a$ the largest absolute numerator at denominator $L_a$. For a
partial product with $N$ summed assignments, the denominator divides
$\prod L_a$ and numerator magnitude is bounded by $N\prod U_a$ on
that common denominator. Include evidence factors. Multiply by the
sum of maximum absolute scores for the weighted component. Include
temporaries for unreduced sums, cross products, division and comparison.
For $b$ bits allow linear addition and quadratic schoolbook multiply
and long division. Charge GCD steps, copies and conversions separately.
Use arbitrary-precision exact arithmetic within limits. Refuse before
overflow, never truncate. Measured charged units are a separate metric.

The [operation ledger](operations.md) specifies the per-route pass
formulas, fixture substitutions and comparative results for M09.

A full joint output, a dense dependency, a wide separator, an expensive
cutset or growing coefficients can erase the advantage. Refuse or
change exact schedule when a bound fails. A lost dependency, stale
likelihood, wrong tie or positive posterior for impossible evidence
refutes preservation regardless of speed.
