# Lean obligations and correspondence

[Entry module](../formal/Analytics.lean) · [All declarations](../formal/Audit.lean) ·
[Build](evidence/build.txt) · [Axiom report](evidence/axioms.txt)

Use Lean 4.36.0 with bundled Std, Apache-2.0, and the committed Lake
manifest. No external packages, evaluation plugins or local changes to
the kernel are required. In a clean copy run the commands in
[verification](verification.md). The audit names each theorem in full.
Only `propext`, `Classical.choice` and `Quot.sound` are permitted as
foundations. Reject incomplete terms and extra assumptions. The retained
clean build and all 174 declaration audits passed.

## Proof map

Concatenate the prefix (including the final dot) with each local name.
Each link gives the declaration body and its actual hypotheses. M refers
to [mathematics](mathematics.md), O to the [inventory](operations.md).
The [query index](relations.md) and [scenario index](scenarios.md)
detail intermediate lemmas and substitutions.

| Prefix | Module | Subject |
| --- | --- | --- |
| L = `Analytics.Rel.` | [Relations](../formal/Analytics/Relations.lean) | Rows, weighted bags, joins and ordering |
| Q = `Analytics.Fractions.` | [Fractions](../formal/Analytics/Fractions.lean) | Exact quotient keys and checked comparisons |
| R = `Analytics.Retail.` | [Retail](../formal/Analytics/Retail.lean) | ID bijection and packing |
| K = `Analytics.Kernels.` | [Kernels](../formal/Analytics/Kernels.lean) | Linear maps, joins and reduced evaluation |
| S = `Analytics.State.` | [State](../formal/Analytics/State.lean) | Transaction induction |
| P = `Analytics.Scenarios.` | [Scenarios](../formal/Analytics/Scenarios.lean) | Price, inverse, derivatives and statistical summaries |
| C = `Analytics.Costs.` | [Costs](../formal/Analytics/Costs.lean) | Counts, ranges and retail price projection |
| T = `Analytics.Logic.` | [Logic](../formal/Analytics/Logic.lean) | Typed predicates, money, moments and bounds |

| Obligation | Declarations in dependency order | Instantiation and discharge |
| --- | --- | --- |
| M01–02 O01–03 | T `cents`, `sign`. L `pack_ok`, `pack_keys`, `Represents.weight`. S `point`, `roundtrip`, `initial`, `recover` | Exact scale-two integer and original sign. Every present value occurs in the dictionary by permutation. Position-wise decode preserves even tombstones. Check physical directory by counting references in `records`. |
| M03 O03–08 | T `table`, `where_clause`. L `match_iff`, `Represents.select`, `Represents.project`, `Represents.nonnull`, `Represents.distinct`, `Represents.countDistinct` | Unknown never passes. Use offset day, signed amount and optional keys. IS NULL is the option tag test. Product equality compares both components. |
| M03 O05–08 | L `Represents.aggregate`, `no_values`, `avg_denominator`, `Represents.groups`, `Represents.having`, `Represents.bind`, `Represents.inner`, `Represents.leftJoin`, `Represents.existence`, `equi_iff` | Support ignores zero counts. Match multiplication uses induction on left weight. Instantiate the existence flag both ways. |
| M03,14 O08–09 | L `order_sorted`, `Represents.orderBy`, `tie_rule`, `expand_limit`, `Represents.top`, `report`, `Worked.witness` | `signedOrder` with `byKey` for ties and `nullable` for null placement. Full comparator is required. Use counts 2,2 and limit 3, and the actual left report. |
| M03,12,14–15 O24 | L `avg_denominator`. Q `average`, `cross_eq`, `cross_le`, `fits_iff`, `checked_value`, `checked_avg`, `compare_avg` | The original pair has positive present count. Exact Rat equality and order are equivalent to the two unreduced products. The unsigned magnitude guard is necessary and sufficient at signed 64-bit product width, including the negative endpoint. C rejects nonpositive denominators before comparison. |
| M03,14 O24 | Q `rational`, `ranked`, `tie_rule`, `sql`, `consumers`, `witness` | The two order constructors carry proofs of transitivity, totality and antisymmetry. Project AVG after L `Represents.groups`, then DISTINCT, COUNT(DISTINCT), SQL join, ordered DISTINCT prefix or ordering with a complete secondary key. E1 uses ascending group keys and both NULL placements. Instantiate L `Represents.groups` again with the same semantic key for regrouping. |
| M04–05 O10 | R `entry`, `recover`, `member`, `distinct`, `once`, `all_ids`, `flatten`, `exact_bag`, `unique_items`, `packing`, `restore_record` | Ranges of lengths G and N stay symbolic. Every ID has a unique inverse. Transfer the permutation through payload projection. The band remainder is below eight. C checks all groups and all IDs. |
| M06 O11–12 | K `make_row`, `projection`, `prepared`, `report`, `flagship`, `tariff_join`. T `tax_row`, `tax`, `nullable_tax` | Sparse selection omits zeros. The four report measures instantiate the same projection. Use the complete M04 ranges for `flagship`. T applies to the active prefix and a non-null taxable amount. |
| M06,16 O25 | K `sparse_prepared`, `occurrences`, `annual_rows`. C `coefficient_count`, `cyclic_key`, `cyclic_cost` | The zero-eliding row has the same dot product in all four presence cases. For any ordered key list and setting, the entire sparse or dense stream equals the occurrence scan. At G=100 invert each live key, evaluate the actual 80 response rows of weight 32,000, and count 151 stored terms. E5 verifies every slot and multiplicity. |
| M07,13 O13–14 | S `decrement`, `credit_ok`, `replace`, `insert`, `contribution`, `delta`, `step`, `replay`, `observe`, `advance`, `readout` | Arbitrary prefix and suffix isolate the unique edited slot. Coordinate functions include the bin indicator. Reconstruct optional measures after insert, replace, erase, compact, restore or keep. |
| M07 O13 | R `edits`, `sorted_edits`. S `patch`, `skip`, `stop` | Strictly increasing in-range IDs. A discarded prefix is strictly smaller, a discarded suffix strictly larger. Equality stays a candidate. Unique keys allow insert in either order. Check binary search at each new ID and on the final log. |
| M08,11 O15–17 | P `repeat_eq`, `scan_eq`, `compile_eq`, `jet`, `sensitivity`, `settings`, `guarded`, `refused`, `reduction`, `grid`, `target`, `truncation`. C `scenario`, `compile_year`, `compiled` | SC1–4 supply the DAG, power coefficients, two remainder pairs, inverse guard and counterexample. The retail scan is a separate proof for arbitrary bags, units and gross on the year predicate, with the same derivative. |
| M09 O07,18–19 | K `one_side`, `factor`, `composition`, `occurrences`, `tariff_join`, `eliminate`, `rank_one`, `diagrams`, `cohorts` | Partition by each non-null key once. Substitute all ones on neither, one or both sides for the four outputs. Three Boolean coordinates and two filters for the auxiliary representation tests. |
| M10 O20 | R `adaptive`, `adaptive_full`, `split_needed`. K `adaptive`, `tariff_ok`, `reject`, `reject_id` | Projection and recoalescing transport all code-only tariffs. Every legal pair occurs. An ID predicate cannot factor through owner alone. |
| M12 O21–22 | P `expanded`, `partition`, `allNull`, `positive`, `mean`, `centered`, `covariance`, `rollup`. T `numerator`, `two_points` | Complete mode, positive weights, disjoint partitions. Instantiate x and y with either axis including both diagonal terms. Zero mass takes a separate branch. Both mask bits vary. |
| M13–14 O02,09,14 | S `reuse`, `stale`, `valid_cache`, `on_restore`, `observe`, `cached_basis`. L `report`. K `report` | Use the full token (store, incarnation, version, query) for reload and session boundaries. Query identity is constant in the single-query C cache. Cache present count and sum as one value. Recover the direct optional sum on a hit at any reachable prefix. A parameter stays outside an identity only under a proved response law. Restore re-enters the invariant. |
| M15–16 O23 and all | C `checked_add`, `retail_terms`, `widths`, `payload`, `storage`, `footprint`, `visits_eq`, `sweeps`, `dot`, `row_bound`, `cross`, `join_bound`, `billion`. T `envelope`, `width`, `witness`. P `instanceData`, `visits_eq`, `fixtureCosts` | Absolute intermediate bounds, typed 64-bit constants, total products per sparse row, full Cartesian fanout bound and substitutions in the cost ledger. A visit is a specified iteration. No theorem prices a dispatch or allocator. |

## Composition and trust boundary

L proves the laws independently on repeated and weighted inputs.
S `Valid` includes the actual ordered reference vector. `initial` constructs it,
`recover` reads the stored vector, `advance` starts from that decoded
state and `readout` supplies the resulting ordered slots and summary.
Reindexing after the abstract step can rewrite all slots. An in-place
edit must realize the same mapping. The C checks compare against raw
input, unaffected IDs and the recomputed multiplicity vector.
At every reachable prefix, apply S `observe` for ordered slot recovery
and a filtered summary, or feed S `replay` to the L and K results for
any specified report. Source positions can also be retained as payload
labels via the recovered directory and L `units_ok`. R supplies a
second entry law when using the exact generator. The override log
changes only the named slot. P and C establish the compiled functions
rather than assuming an evaluator returns the right value.

Theorems concern integers, exact fractions represented by numerators
and positive denominators, optional fields and finite data. Physical
CSV parsing, lookup implementation, version allocation, comparator
construction, CSR indexing, API guarantees, resource accounting and C
code generation require independent checks. A failed parse or budget
test can select the unchanged state only when the caller withholds
partial results. The C references test these premises and the specified
operators. They are not a compiler or a formal verification of Mesh.
