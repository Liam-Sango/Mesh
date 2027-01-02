# G3 proof and correspondence index

[Model](mathematics.md) · [Operations](operations.md) · [Execution routes](specialists.md) · [Audit](../formal/Audit.lean) · [Trust report](evidence/axioms.txt)

Use namespace `Inference` for every declaration below. The
[entry module](../formal/Inference.lean) imports the entire package.
The [test record](record.md) links proof, public route and independent
checks. All statements are over finite lists, natural numbers and
exact rationals. Run the commands in the [README](../README.md).

## How the proof connects to the program

1. Encode an assignment as `Env`, a function of axis position. Ignore
   positions outside the finite domain. `worlds` sets each listed axis
   once and keeps the supplied external values. `Coverage` proves both
   membership directions and uniqueness. `Table` looks up a projected
   tuple. `offset` gives the public flat layout.
2. A `Plan` describes a mathematical contraction. Its input IDs name
   weight tables. `join` multiplies and `hide` eliminates an ordered
   list. The `Valid` predicate checks occurrence counts by permutations
   and tests separation at every join. The same bag may be used as
   output in a different rooting. `subtree` identifies all the
   intermediate functions, not just the final scalar.
3. For each query, use a separate plan over the same certified model.
   A scalar observation holds retained axes fixed, a full table reads
   all tuples in order. `joint_law` uses the point and total plans.
   Event indicators may be appended as temporary inputs. S54's extra
   channels use one pair per statistic. `Terms` proves the pair algebra.
   `signed_result` connects the second component of every valid plan to
   the original `worlds`. `score_mean` and `score_sequence` cover complete
   scored jobs and their ordered reads.
4. An action either preserves the job, edits declared slots, or reloads
   a whole validated model. `sequence_equal` covers every finite list
   of such frames. An observation with zero mass retains that mass and
   uses `normal` for an undefined posterior. Its likelihood ratio
   against the positive base remains defined. Analytical functions of
   equal answers agree. `explanation` separately proves optimality and
   first occurrence, using declared axis order for the explicit list.
5. Mandatory acceptance concerns all admissible inputs. The small
   examples discharge concrete premises and test implementation choices.
   The proof uses a fresh unbounded mathematical cache as the meaning
   of a hit. A missing entry can always be recomputed. A physically
   unaffordable computation must be reported separately.

## Declarations and dependencies

### [Distribution](../formal/Inference/Distribution.lean) · M01–03 · F02, F04–08

Imports `Std`.

R01, R05–07, R13. Nonnegative weights. Finite folds in sum and maximum mode, exchange of independent axes and equivalence to explicit enumeration. A zero denominator returns no result.

`put_swap`, `mix_swap`, `mix_scale`, `collect_positive`, `collect_zero`, `collect_scale`, `collect_mix`, `transpose`, `aggregate_pos`, `concatenate`, `flatten`, `enumerate`, `impossible`, `normalized`.

### [Coverage](../formal/Inference/Coverage.lean) · M01 · F01–04

Imports `Complexity`, `Elimination`.

R01, R15. A duplicate-free axis list and legal states give exactly the Cartesian product with fixed external coordinates. A unit conditional row preserves mass at each parent assignment.

`outside_coordinate`, `coverage`, `distinct_blocks`, `no_duplicates`, `row_map`, `extend_dag`, `mass_map`, `bayes_normalized`.

### [Factorization](../formal/Inference/Factorization.lean) · M01–02 · F01–05

Imports `Distribution`.

R01–03. Table lookup depends only on its scope. Owned factor order and folding the root prior into one edge preserve every weight. Mask multiplication is exact.

`scope_only`, `product_pos`, `product_append`, `ownership`, `absorb_prior`, `cpt_step`, `mask_pos`, `indicator_product`, `mask_and`.

### [Evidence](../formal/Inference/Evidence.lean) · M02 · F05–07

Imports `Elimination`.

R01, R06–08. One replaceable slot per observed axis. Replacement overrides earlier data, neutral retraction restores the original, incompatible indicators have zero product. Includes complement and zero evidence.

`overwrite`, `retract`, `independent_slot`, `nonnegative_evidence`, `consistent_test`, `incompatible`, `observed_event`, `impossible_observation`, `partition_event`.

### [Elimination](../formal/Inference/Elimination.lean) · M03 · F02, F06–08

Imports `Factorization`.

R05, R09–10, R13. Reorder the eliminated axes by any permutation, pull out independent factors and split disjoint private regions. Nonnegative multipliers support maximum mode.

`collect_congr`, `outside`, `series`, `commute_variables`, `any_order`, `independent_after`, `split_regions`.

### [Decomposition](../formal/Inference/Decomposition.lean) · M03 · F02, F11–12

Imports `Elimination`.

R01–04. Assume checked path connectivity for an edge crossing. The operational certificate checks owner and variable permutations and private-scope exclusion at each join. The flat schedule supplies an existence witness independently of affordability.

`local_tables`, `crossing`, `region_local`, `recheck`, `flat_properties`, `has_plan`.

### [Messages](../formal/Inference/Messages.lean) · M03–04 · F06–09

Imports `Decomposition`.

R05–10. Structural induction on every certified schedule, for both modes and every external tuple. Reordering and rerooting do not change answers. A cutset partitions elimination into outer cases and residual passes.

`subtree`, `pipeline`, `condition`, `recover_bag`.

### [Incremental](../formal/Inference/Incremental.lean) · M05 · F05, F11–12

Imports `Evidence`, `Messages`.

R12. For matching domains and a dirty set covering every changed row function, selectively refreshed nodes equal fresh results. A cache is modeled extensionally over possible plans, with physical misses recomputed.

`changed_slot`, `region_eq`, `cache_hit`, `reprepare`, `omit_receiver`.

### [Optimization](../formal/Inference/Optimization.lean) · M06 · F08

Imports `Messages`.

R13. A positive max score is attained. The first maximizing block and first completion implement deterministic ordered traceback. A zero maximum excludes every positive explanation.

`earliest`, `upper`, `attained`, `first_block`, `traceback`, `zero_best`.

### [Reliability](../formal/Inference/Reliability.lean) · M07 · F09–10

Imports `Evidence`.

R08, R14. Conditional on disjoint alternatives and compatible independent joins certified by M03, propagation of signed additive observations equals explicit expansion. Includes complemented risk, finite changes and cross-product comparison with positive denominators.

`combined_score`, `pair_distributes`, `accum_append`, `accum_map`, `join_score`, `weighted_run`, `expectation`, `event_complement`, `sensitivity`, `compare_risk`.

### [Composition](../formal/Inference/Composition.lean) · M01–06 · F03–08, F11–14

Imports `Incremental`, `Optimization`, `Reliability`.

R01–14. Each job supplies locality and positivity. Each request carries a valid schedule. Proves the entire normalized law pointwise, exact ordered scalar answers and equality through any legal action stream. Reload starts fresh, rejected changes use the identity transition.

`ordered`, `all_points`, `joint_law`, `advance`, `sequence_equal`, `restore`, `presentation`.

### [Complexity](../formal/Inference/Complexity.lean) · M01, M09 · F04, F15

Imports `Factorization`.

R01–05, R09. Row offsets are bounded and injective on legal coordinates. Counts all worlds, equal-arity tables, prepared binary-tree cells, coefficient slots, repeated setup and cutset passes.

`uniform_cells`, `constant_blocks`, `logical_count`, `index_bound`, `index_unique`, `copies`, `tree_cost`, `pairwise`, `repeated_cost`, `cut_cost`.

### [Reports](../formal/Inference/Reports.lean) · M01–07 · F06–08, F13–14

Imports `Composition`, `Coverage`.

R07, R11–14. Last-axis-fastest lookup, posterior, complete explanation, checkpoint prefix and suffix equality, and deterministic labels. The normalized-point countercriterion catches unequal laws.

`ordered_lookup`, `compact_conditional`, `distinguishes`, `explanation`, `resume_log`, `checkpoint`, `labels`, `positive_best`, `explain_possible`.

### [Flagship](../formal/Inference/Flagship.lean) · M08–09 · F05, F08–10, F15

Imports `Composition`, `Complexity`.

R01–15. Exact 57-axis count and payload bounds, silent descendant reductions for sums, full maximum comparison, diagnoses, redundancy changes and a concrete certified plan for the reduced feeder problem. The example checks both sum and maximum against the declared weights.

`flagship_count`, `payload`, `silent`, `silent_forest`, `paired_fault`, `remote_live`, `redundant_paths`, `full_explanation`, `example_ownership`, `example_local`, `example_positive`, `actual_message`, `actual_dense`.

### [Scores](../formal/Inference/Scores.lean) · M03, M07 · F05–07, F09–11

Imports `Composition`.

R05, R08. Every valid contraction of local signed scores yields the weighted sum over the original assignments. Means and ordered reads agree, including zero mass. Each read uses its own complete job.

`amount_append`, `amount_perm`, `score_local`, `weighted_local`, `signed_scale`, `signed_outside`, `signed_split`, `linear`, `signed_enumerate`, `channel_tree`, `signed_result`, `score_mean`, `score_sequence`.

### [Allocation](../formal/Inference/Allocation.lean) · M09 · F15

Imports `Complexity`.

R05, R15. Separate logical and native prepared counts. Bound products, signed and weighted sums on a common denominator, visits and peak bytes given a complete phase ledger.

`root_slots`, `radial_allocation`, `bounded_product`, `signed_bound`, `weighted_bound`, `visits_bound`, `peak_bound`.

### [Validation](../formal/Inference/Validation.lean) · M01, M05 · F01–05, F12

Imports `Reports`. R01, R02, R12, R14. Number each parent before each
child. `acyclic` excludes a returning dependency path. For `dag_mass`,
assign one factor ID per child, list children in reverse topological order
and require the checked row-mass and scope conditions at each step. This
proves unit mass for the product on the actual worlds by removing a sink.
`repack` uses a scope permutation and in-range destination coordinates
to prove independence of the source offset from the chosen representative.
`transaction`, `reconnect` and `batch_covers` model a failed precheck, a
full reload and union of dirty slots. Physical label validation supplies
the decision and the new certified job.

### [Probes](../formal/Inference/Probes.lean) · M02–06 · F04–08, F11

Imports `Reports`. R01, R05–07, R09, R12–13. `collect_ext` and `pick_one`
select a single nonzero block. `pin_step` factors a tuple mask into unary
observations. `pin_query` keeps one matching block in total or maximum
mode. `spanning_query` relates every ordered output row of a retained
plan to fully masked enumeration. Require a distinct query and residual
partition of the original axes. Apply `pipeline` to each temporary job.
`boundary_join` reads an unchanged side with a fresh context and sums
over an arbitrary shared list. T23 uses [A,B] and retains Y and R. For
a left bag query hide Y in the right plan and retain the shared axes.
Reverse the join to obtain the other direction.

### [Recovery](../formal/Inference/Recovery.lean) · M06 · F08

Imports `Probes`. R13. `first_completion` proves that `descend`'s
ordered search succeeds and returns the earliest complete maximizer.
`recover_positive` composes that search with a positive sum and matching
max plans. The mathematical plan family is total on lists. Only suffixes
are used, so a flat plan from `has_plan` may extend it elsewhere on
nonempty models. For C prefix passes, `pin_query` identifies the masked
whole score with this suffix score. `recover_zero`, `best_at_zero` and
`no_explanation` prove absence of a tuple at zero mass.

### [Decisions](../formal/Inference/Decisions.lean) · M07–08 · F07, F09–10, F12

Imports `Reports`. R05–06, R14. `risk_equivalence` uses a separate
certified numerator and denominator for each model. Apply `pin_step` or
`indicator_product` to check the masked factor identity. `invalid_benefit`,
`per_unit` and `signed_secant` specify invalid rows, positive costs and
signed finite changes. `place_perm`, `place_sorted`, `rank_correct` and
`alternatives` prove preservation of entries, descending order with ID
ties and equivalence of both reports and rankings to enumeration. Use
`Benefit.delta` or `Benefit.rate` and unique ASCII ordinals.
`backup_removed` and `repair_order` check the M08 analytic alternatives.

### [Work](../formal/Inference/Work.lean) · M09 · F06–12, F15

Imports `Allocation` and `Decisions`. R05–09, R12–15. The
[operation ledger](operations.md) defines the counted loops, common
units and excluded costs. `two_sweeps`, `direct_work`, `query_work`,
`conditioned_work` and `recovery_work` count reductions, output
normalization, cuts and bounded prefix trials. `insertion_bound` and
`ranking_bound` bound calls to the ordering predicate. `regional_work`
splits hits from rebuilds. `radial_work`, `diamond_work`, `scored_diamond`
and `regional_diamond` check substitutions. `output_floor` and
`binary_saving` distinguish a required full output from local input
savings on binary trees with at least five vertices.

### [Migration](../formal/Inference/Migration.lean) · M02, M05, M09 · F03–07, F11–12

Imports `Validation` and `Work`. R01–07, R11, R14–15.
`evidence_ratio` applies `pipeline` to the base plan and the plan
with active slots appended. Both share the same axes and world order.
`product_append` separates the likelihood and `collect_scale` moves
the inverse base mass into the sum. The result is the expectation under
the original normalized law. Only the base must have positive mass.
`common_units` justifies cancelling the common denominator in both T24
ratios. Use `indicator_product` and `risk_equivalence` for the independent
event pass, whose denominator is the positive active mass.

Use distinct ordinals for distinct external state names. With unique
old names, `consumed_labels` and `migration_admitted` equate the
same-axis, length and distinct-match checks in `edit` with permutation
admission. `slot_lookup`, `migrated_pairs` and `migrated_value` prove
the destination order and preservation of each original name and
rational, including zeros. `migrated_mass` proves that summing with any
fixed label-indexed weight, including a subset mask, gives the same
answer in either order. Fix all other axes, apply this equality and
then sum the remaining axes. `migration_rollback` preserves the slot,
job and even an arbitrary prior cache on incompatible labels or ID.
`transaction` handles subsequent rejection of the staged model, or
fresh reload on success. `migration_example` uses ordinals 0,1,2 for
low, ok, high. `migration_work` checks the T24 arithmetic and cache
substitution in [O04 and O08](operations.md).

## Verification boundary

Lean proves the mathematical contract. Runtime validation must connect
external IDs, table lengths, labels, arities, physical row permutations,
factor ownership, graph paths, query complements and dirty sets to the
premises. The M01 topological construction uses `bayes_normalized` on the
successive conditional rows. M04
connects the checked tree to the schedule by hiding its private axes.
M08 separates summation from maximization on silent branches.
M09 requires actual common denominators and complete live sets. File parsing, serialization,
API and allocator behavior, machine arithmetic, error recovery, renderers,
independent builds and measurements require the [executable tests](verification.md).
No theorem about equal outputs establishes elapsed time or process memory.

### O06 · Conditioned readout

[Reports](../formal/Inference/Reports.lean) proves `conditioned_readout`
by applying `condition` to the whole weight and again to its nonnegative
mask. The predicate can observe an axis enumerated by the outer sum.
`normal` returns none on zero evidence. For T23 instantiate the cut
with A,B or the two clique endpoints. R11 uses `units` to bring both
exports to a shared scale. The common factor cancels by `common_units`.
E08 checks the declaration. E09 tests the conversion and ordered results.
