# Public execution routes

The [operation ledger](operations.md) connects the following stages.
All routes ran on installed Mesh 1.0.0 with all built-ins. Direct calls
use `mesh_call_specialist` with the exact ID shown, default policy, no
attributes except those named, and no fallback. C checks successful
status and exact guarantees, then compares every requested result.
See [support](../reference/support.c), [flagship](../reference/flagship.c),
[scenarios](../reference/scenarios.c) and [routes](../reference/routes.c).
E1–E5 are the [retained results](record.md). Names in parentheses are
operation strings. Input order is left to right. All indices start at zero.

| Route | Operand construction and result | Implementation and observation |
| --- | --- | --- |
| R0 | Host builds slots, groups, masks, expression dependencies, offsets, ordered joins, delta summaries, sparse coefficients, scenarios, readouts and comparisons. Conventional loops use ordinary rows and direct formulas. | No registration. File, identity, eligibility, nulls, checked rational comparison, sort, distinct, inverse and log management stay explicit. E1–E5. |
| R1 | `linear.csr@1` then `vector.number@1`, matching Z or Q in canonical column order. `MeshCsrInput` with row starts ending at nnz, increasing columns within each row. `MeshNumericVectorInput` with implicit consecutive labels. Result is a vector, one entry per row. | `S21.csr.apply.v1` (`linear.apply`). E1 uses 3×6 report, 8×11 AVG sums, 1×6 tax, 7×260 activity. E5 uses 500×100000, 160×100000, 500×100, 160×100, 500×2, 2×3 and 1×1. E3 uses Q diagonal sizes 2 and 4. |
| R2 | Compile R1's 500×2 Z coefficients with sample (1,10000) as a two-input graph with one output. Rebind the second vector to (1,10000−p), fixed matrix, matching metadata and width. | `mesh_plan_compile` and `mesh_plan_explain` require `S21.csr.apply.v1`. `mesh_plan_run` checks 256 vectors for each separately compiled matrix with 1,000 or 151 nonzeros. Repin the last point. An incompatible 1×1 binding returns `MESH_STALE_PLAN` with no value. Recompile 6 times 7. E5. |
| R3 | Left and right `relation.chain@1` in NAT, `MeshRelationInput` of shape 2×K and K×2. Match labels 2 through K+1 in identical order. Ports 0,1 carry count and sum. Matrix entries in row order. | `S14.relation.compose.v1` (`relation.compose`), then `S14.relation.endpoint.v1` (`relation.endpoint`) on result with U64 `row` and `col`. Four scalar reads. K=1000 in E2 and 500 in E5. |
| R4 | Shop, class, channel labels 1,2,3 and radices 2. NAT `function.cp@1` rank one, axis vectors (u,3),(1,2),(1,4). Alternative NAT `factor.graph@1` with scopes 3 and 6, tables (u,2u,3,6),(1,4,1,4), elimination 0,2,1. | `S15.cp.sum.v1` and `S33.factor_graph.sum.v1` (`function.sum`). Compare both scalar results for u=2 and u=0. E4. |
| R5 | Z `function.add@1` diagrams on the same three labels. First uses levels 0,1 for shop and class, second only level 2 for channel. Terminal values as in R4. | `S60.add.multiply.v1` (`function.multiply`), then `S60.add.sum.v1` (`function.sum`) on the resulting diagram. Compare to the direct two-table sum, 75 and 45. E4. |
| R6 | Q `expression.dag@1`, one-input seven-node `MeshExpressionInput` in SC2 order, root 6. Supply Q point and for differentiation Q direction (1), both `vector.number@1`. | `S45.expression.evaluate.v1` (`expression.evaluate`) gives value. `S45.expression.forward.v1` (`calculus.directional_derivative`) gives tuple (value,tangent). E3. |
| R7 | Q `polynomial.univariate@1`, terms (0,−C),(1,Q),(2,Q) omitting zeros. Differentiate once. Evaluate original and derivative separately with second operand `scalar.rational@1`. | `S25.poly.derivative.v1` (`calculus.partial`) returns a polynomial. `S25.poly.evaluate.v1` (`polynomial.evaluate`) gives scalar. Check all 1,000 against R6 and direct expansions. E3. |
| R8 | Q point vector (3,0,7,3). Build a tree. Pass the returned tree then the increasing-power Q coefficient vector (−C,Q,Q). | `S76.tree.build.v1` (`polynomial.tree_build`) → `S76.tree.evaluate.v1` (`polynomial.tree_evaluate`). Q vector, input order. Only this four-point grid uses the tree. E3. |
| R9 | `stats.weighted_summary@1` via `MeshStatsInput`, two coordinates per complete row followed logically by positive weight and repeat arrays. Empty partitions use the host identity. | `S39.stats.summarize.v1` (`stats.summarize`), `S39.stats.merge.v1` (`stats.merge`) on disjoint summaries, `S39.stats.moments12.v1` (`distribution.moments12`) on the result. Tuple of two Q vectors of lengths 2,4. SC5b takes moments directly on a second imported summary then R1 before exporting. E3. |
| R10 | Q `vector.number@1` length four. Index equals requirement mask 0,1,2,3. Input masses (2,2,0,4). | `S94.subset.zeta.v1` (`subset.zeta`) returns (2,4,2,8), index equals available mask. E3. |

## Boundaries and ownership

R1→R0 for O24 uses an 8-row integer incidence map for 11 stored
payloads. Each column carries one amount and the matrix holds its
multiplicity when present. Missing rows contribute neither weight
nor amount. Pair each projected total with the host count at the same
group index. Preserve the count even on a numeric zero. The host
implements M14 equality, order and SQL logic.

For the sparse T8 case R1→R2 consumes the annual gross and net vectors
in bin order. The host omits zero coefficients independently, retaining
501 offsets including repeats. At readout R2→R0 carries the matching
count and second moment from R1. Use the count to omit SQL groups or
tag dense measures. Plan compatibility does not establish that a new
cohort has the same coefficients.

R1→R3 in Retail320 extracts exact counts and net by bin, checks the
nonnegative construction and represents each as a NAT input. Matching
indices denote the same region and category. A signed correction is
applied to the host summary first. Negative final measures are ineligible
for this NAT path. Preserve signed pair semantics via R0 or reject the
requested specialization. No conversion, fusion or implicit dense step
is credited. R2's initial predicate and schema define the map. Changing
the selection changes the coefficients even when dimensions match.
Rebuild the affected representation before requesting any reuse.

Use `mesh_value_import` with signed magnitudes, little-endian 32-bit
limbs and canonical zero. Retain descriptors and arrays through import.
Numbers in SC1–6 fit a single input limb. The shared reference supports
two. For Z vector readout use `mesh.vector.entry.v1` (`vector.entry`)
with U64 `index`, then `mesh_value_get_i64`. E5's 1,017 direct R1 pins
exclude plan runs. E3 uses `mesh_tuple_get` and `mesh_value_export`
with `array/row-major-i64` only where entries are integers after any
scaling. Check sizes. Release tuple elements, blobs, temporaries, graphs,
plans and values before destroying the serial context. Check live bytes
return to baseline. No internal APIs or experimental accounting calls.

`mesh_config_default` with the v1 work model is common. E1, E2, E4
and E5 set 256 MiB live, 128 MiB output and $10^{15}$ work units.
E3 sets 12 billion work units, other limits default. E4 also tests
a separate one-byte output cap on `scalar.bigint@1`. A refused read
leaves the destination and emitted bytes unchanged. The reference
aborts on unexpected failure. The future library follows [F23](product.md).
Revalidate formats, plan signature, guarantee and costs on any upgrade.
No alternate registration is approved for a credited route.
