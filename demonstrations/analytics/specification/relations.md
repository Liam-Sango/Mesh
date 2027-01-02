# Exact queries over repeated rows

Given a typed finite input, which rows, keys, counts and values must a query return? Each input occurrence contributes independently. A bag result may arrive in any permutation. A requested order fixes the entire result sequence, including repetitions. The generic laws in [Analytics.Rel](../formal/Analytics/Relations.lean) use typed semantic keys. [Analytics.Fractions](../formal/Analytics/Fractions.lean) supplies the exact quotient specialization.

## Boundary and notation

| Symbol | Domain and interpretation |
| --- | --- |
| $X,Y$ | Finite lists of complete query inputs of types $A,B$. Positions start at zero. |
| $R,S$ | Finite lists of pairs $(a,m)$ of a typed value and a natural occurrence count. A zero count denotes no records. |
| $D(R)$ | Concatenation, in list order, of $m$ copies of each $a$. Expansion is mathematical except at requested readout. |
| $R\sim X$ | $D(R)$ is a permutation of $X$, including every duplicate. This is Lean's `Represents R X`. |
| $p$ | A deterministic row predicate or two-input predicate returning TRUE, FALSE or UNKNOWN. |
| $k$ | A deterministic key in a type with decidable equality, including optional values or tuples. |
| $f$ | A deterministic nullable signed integer measure, in one fixed unit per expression. |
| $o,L$ | A transitive total Boolean comparison, antisymmetric on complete output values, and a natural row limit. |

Use this relation only after identifying **all** fields observable by later query stages. E.g. two records with identical amounts but different IDs can share the amount for a total. A query reading the IDs needs the records or an equivalent refinement retaining the IDs. Collapsing both to one arbitrary ID of weight two would return the wrong answer. For order by original position, include position in the key before any permutation. An unordered bag alone cannot recover source order, distinct identities or history.

The mathematics uses exact natural counts and integers. A finite implementation must check or establish the ranges of indices, products, intermediate sums, counts and final values, including output allocation. Expressions in these laws are total on the admitted inputs. Partial expressions need a checked plan or an explicit error value with the prescribed error semantics. Evaluating the same expression on a representative presupposes equal results for every member. Volatile expressions and order-dependent side effects do not satisfy this premise. No theorem here derives floating-point results, execution speed or a finite-memory guarantee.

## Conventional and weighted calculations

**G6-REL-01. Entry and regrouping.** Give each row weight one. To coalesce, skip zero weights, find an equal value and add its weight or insert a new pair. The resulting distinct keys are exactly the support, each with its positive occurrence count. Addition of bags uses concatenation. Regrouping can occur again after a projection. Projecting two unequal rows to the same value keeps both contributions.

**G6-REL-02. Predicates and distinct values.** WHERE and HAVING retain exactly TRUE. A comparison of non-null keys yields their equality as a Boolean. A null argument makes this comparison UNKNOWN. Filtering one representative keeps its full multiplicity or removes the run. Projection changes the value and retains the count. DISTINCT on the direct list inserts each value once. On weighted input, start with one copy per positive run and remove duplicates by structural equality. Thus DISTINCT includes one null when present. COUNT(DISTINCT x) first omits nulls, then counts distinct values.

**G6-REL-03. Aggregates.** Form the direct list of non-null measure values, preserving repetition. Compute its length, sum and optional extrema. In the weighted calculation let $I$ index runs with positive multiplicity and non-null $v_i=f(a_i)$. Compute

$$
r=\sum_i m_i,\qquad c=\sum_{i\in I}m_i,\qquad z=\sum_{i\in I}m_i v_i.
$$

COUNT(*) returns $r$, COUNT(x) returns $c$. For $c>0$, SUM returns $z$, AVG returns the exact quotient represented by $(z,c)$, and MIN and MAX are the extrema of $v_i$ on $I$. The quotient may be unreduced. For $c=0$ all four are null, including on the empty input. The internal sum then equals zero. An actual sum of zero with $c>0$ remains a numeric result. An ungrouped aggregate always produces one summary.

**G6-REL-04. Groups.** Enumerate each distinct key present in the input, select all rows with that key and apply the preceding aggregate calculation. A grouped empty input has no keys. Structural key equality puts nulls in one group even though ordinary SQL equality does not match them. The weighted algorithm enumerates keys only on the positive support of projected runs. HAVING filters the resulting unit-weight key and summary pairs. The proof uses a per-key scan. An indexed implementation must preserve this same partition.

**G6-REL-05. Joins.** For each left occurrence, collect the right occurrences on which the predicate is TRUE. INNER returns a pair per match. LEFT returns those same pairs with the right row marked present, or exactly one absent right row when the collection is empty. The outer presence tag distinguishes a matched row containing nulls from a missing row. SEMI keeps the left occurrence once for any match. ANTI keeps it once for no match. For equijoins, a match requires two present keys of equal value.

For one left run of weight $m$, operate on the right runs with their original counts. Matched pairs have weight $mn$ for right weight $n$. The left extension has weight $m$ when the selected right mass vanishes. Testing the physical length of the right list could mistake a zero-weight pair for a match. Existence checks use the mass and preserve the left weight. The distributive law behind the pair construction is proved for arbitrary row-to-bag functions, so later joins may consume earlier results directly.

**G6-REL-06. ORDER BY and LIMIT.** Sort the direct occurrences by $o$. Sort weighted pairs by their values, ignoring counts. Expansion is pairwise sorted because every repeated pair of equal values is ordered, and earlier runs precede later runs. Both schedules are permutations of the same input. Antisymmetry gives equality of the sequences. Resolve equal primary signed keys by a full secondary order, recursively if necessary. Optional values can be ranked nulls first or last. An incomplete comparison that ties visibly different rows does not meet the theorem. To return the first $L$ rows, emit $\min(L,m)$ copies of the next value and reduce the budget by $m$ with natural subtraction, stopping at zero or exhaustion. This is a fixed limit even if it splits a run.

**G6-REL-07. Composition.** Entry yields the premise of every unary bag law. Two related inputs suffice for each join. Each bag conclusion has the same form at the output type. Hence each such conclusion can feed any next compatible stage. After ordering and limiting, equality of the decoded lists also implies bag equivalence. The `report` theorem instantiates WHERE, LEFT, GROUP BY, HAVING, projection, sort and LIMIT in sequence. Every function argument is shared across the two schedules.

## Fraction keys

`Stats.avgPair` returns NULL for zero present count and the original
sum and count otherwise. `Stats.avg` maps that pair to `Option Rat`.
Apply structural equality to these **values** for DISTINCT and grouping.
When exporting, keep the original pair for each row. If several rows
become one, retain a contributing pair and compare the result by value.
Representation is never a numeric tie breaker. The same rule applies
to other positive-denominator outputs such as covariance. M14–15 give
the two checked products implementing the comparison without reduction.

In `records.c`, the eight groups in key order have averages
$2/2,1/1,\mathrm{NULL},\mathrm{NULL},-1/2,1/3,2/4,0/1$.
Ordering NULLs last and breaking ties by ascending key yields
4,7,5,6,0,1,2,3. Moving the two NULLs first preserves their order.
The self-join has eight pairs. DISTINCT has six results including NULL.
COUNT(DISTINCT) is five. A separate raw calculation in twelfths tests
every match. The direct and weighted laws compose at the semantic key
type, including an ordered prefix after deduplication.

## Proof map

Every declaration below has the prefix `Analytics.Rel.` in [Relations.lean](../formal/Analytics/Relations.lean). The left column of declarations gives the step or observation. The right column gives its supporting calculations. Each `Represents` method takes the corresponding input relation, with a second one for a join.

| ID | Declarations | Supporting declarations and specialization |
| --- | --- | --- |
| G6-REL-01 | `units_ok`, `pack_ok`, `pack_keys`, `Represents.coalesce`, `Represents.weight`, `Represents.union` | `expand_nil` and `expand_cons` decode empty and nonempty bags. Use `expand_units`, `expand_addWeight`, `coalesce_ok`, `addWeight_keys`, `coalesce_keys`, `exact_count` and `expand_append`. Merging needs decidable equality. |
| G6-REL-02 | `Represents.select`, `Represents.project`, `Represents.distinct`, `Represents.countDistinct` | `expand_select`, `expand_project`, `mem_support`, `unique_nodup`, `mem_unique`, `Represents.unique`, `Represents.nonnull`, `Represents.mass`. Use optional keys for nullable DISTINCT. |
| G6-REL-03 | `Represents.aggregate`, `no_values`, `avg_denominator` | `Represents.mass`, `Represents.nonnull`, `Represents.total`, `Represents.extrema`. Apply `Stats.sum` and `Stats.avg` to the equal summaries. |
| G6-REL-04 | `Represents.groups`, `Represents.having` | `bucket_iff`, projection, support uniqueness, selection, aggregate and unit expansion. |
| G6-REL-05 | `Represents.inner`, `Represents.leftJoin`, `Represents.existence` | `scale_step`, `Represents.scale`, `Represents.bind`, selection, projection and mass. Instantiate `equi` using `match_iff` and `equi_iff`. Existence flag true gives SEMI and false gives ANTI. |
| G6-REL-06 | `Represents.orderBy`, `Represents.top` | `order_sorted`, `expand_limit`, Std merge sort permutation and sortedness. `signedOrder`, `nullable`, `byKey` construct lawful comparisons. `tie_rule` proves secondary comparison on a primary tie. |
| G6-REL-07 | `report`, `Worked.witness` | The composition above uses G6-REL-02 through G6-REL-06. The concrete check also packs the inputs using G6-REL-01. |

## Worked case

Take the left list of (key, amount) pairs
`[(1,-3),(NULL,5),(1,NULL),(2,6),(1,-3),(NULL,5)]`
and right keys `[1,NULL,1]`. The left input packs into four distinct pairs. Key 1 yields six INNER rows. Three left occurrences have no match, including both null keys. This gives nine LEFT rows and three ANTI rows.

| Left key | LEFT rows | Non-null amounts | SUM |
| --- | ---: | ---: | ---: |
| 1 | 6 | 4 | −12 |
| NULL | 2 | 2 | 10 |
| 2 | 1 | 1 | 6 |

Across the entire join the exact average is $4/7$, with extrema −3 and 6. HAVING COUNT(amount) ≥ 2 followed by ascending totals and LIMIT 2 yields `[-12,10]`. A separate tie case sorts two copies each of 3 and −3 by absolute value then by signed value. LIMIT 3 returns `[-3,-3,3]`. These are kernel-checked examples. The C correspondence, resource model and tests remain separate obligations.
