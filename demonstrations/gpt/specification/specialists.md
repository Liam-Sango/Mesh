# G5 execution and ownership map

Use public Mesh 1.0.0, built-ins enabled, Release static, v1 policy,
64-bit host. [The record](record.md) pins the library. No private headers or changes
to the installed registry. E2–9 use only existing public registrations.
E10 and both practice targets additionally register [MESH-6](schedules.md) in their own contexts.
The following mappings cover the built-in paths. The [R1–R7 route file](routes.md)
specifies the supplemental built-in registrations, graph ports, costs, budgets
and bindings for the alternative representations and derivatives.

For [E13](roundtrip.md) use the same prepared MESH-6 operation
for nine causal rows and two projection maps per token. Stream the
11 learned handles in at binding and keep them until a parameter
revision changes. Keep the prefix-length plans across bindings.
Account for the extra host probability storage, comparison traces,
refinements and observed calls separately. The two weight formats
and CPU-only processes have no public Mesh operation of their own.

## Public path

[public.c](../reference/public.c) binds a serial context, starts from
`mesh_config_default()`, sets work to $10^{16}$, live limit to 128 MiB,
output to 256 MiB and preserves the remaining defaults including zero
borrowed resident charge. Use a fresh process and context per target.
The host buffers are additional. Require finite, exactly represented
binary64 input endpoints, domain `MESH_DOMAIN_INTERVAL`, policy from
`mesh_policy_default()` with `MESH_PRECISION_ENCLOSED`. Keep compact
results. Send the complete implementation string to
`mesh_call_specialist`. No search, graph, conversion or fusion in these
pinned calls. Check status and `mesh_value_describe` against the required
format, domain and guarantee before consuming. The implementation pin
identifies the executing registration, independent of the registry's
default scalar type. There is no general native neural floating kernel.

| ID and law | Ordered input construction | Request and actual output | Consumer |
| --- | --- | --- | --- |
| MESH-1 M05–06 | Host imports `MeshKroneckerInput` as `linear.kronecker_sum@1`. Input and output axis IDs 1 through d in order. Arity arrays separate, one row-major matrix per term and axis. Intervals contain the checkpoint coefficients | `mesh_value_import`, no attributes, verify the same format. Expanded has one term, 4 n² entries. Stress has 5 n². Structured has 416R | MESH-3 slot zero, share over compatible key uses |
| MESH-2 M05–06 | Host imports `MeshCpInput` into `function.cp@1`. Tuple labels as above. Term, axis, coordinate order. One term of dn entries for projected q or k. Structured input a terms of a+b entries, basis vector then row of X | `mesh_value_import`, same format, copied cells freed after return | MESH-3 slot one, MESH-4 slot zero |
| MESH-3 M05–06 | W then CP input. Equal ordered input and CP axis signatures | `linear.apply` without attributes, `S17.kronecker.apply.v1` → `function.cp@1` with output axes. Rank bound is product of input term counts. No dense conversion | Key result retained at s and passed without rebuilding to MESH-4. Structured result to MESH-5 |
| MESH-4 M05 | CP query then actual CP key result, same output axes and arities | `function.contract` without attributes, `S15.cp.contract.v1` → `scalar.interval@1`. Read with `mesh_value_get_interval` | Host applies power-of-two scale, verifies cell and feeds the resulting value into softmax. Stress uses the unscaled enclosure |
| MESH-5 M06 / inspection | Applied CP value and attribute `indices`, `MESH_ATTR_U64_LIST` of one zero-based coordinate per axis | `function.evaluate`, `S15.cp.evaluate.v1` → `scalar.interval@1`, same accessor | Evaluate all cells of the structured output in row order. Resolve the numeric store before activation or residual. Operator-only fixture checks selected coordinates |

MESH-1 and MESH-2 constructors are in public.c. [head.c](../reference/head.c)
imports A at session start. [model.c](../reference/model.c) projects
the actual token rows, [head.c](../reference/head.c) transforms each
new key via MESH-3 and the model supplies the current query once. The
score cache is indexed by s. The extra host array z supports the
shared analytic adjoint. No host-computed score substitutes for an
unavailable Mesh result. [feed.c](../reference/feed.c) prepares both
descriptors **per call**, including the operator. It keeps the full
intermediate sum until all entries have been consumed. Charge repeated
imports. Release each temporary value once, drop every cached value
before a new model, release the weight and verify context live bytes
return to baseline before destruction.

[checks.c](../reference/checks.c) exercises all ranks, S17 and both S15
paths. Its grid-only exact refinement and E10's wider learned-cell
refinement are named host calculations, reported separately. A failed check terminates a reference process.
The application must instead unwind and return a typed status.
Never present a diagnostic, a reference-side direct answer or the
standalone host mode sweep as execution by Mesh.

## Host boundary

| Stage | Conventional implementation | Mesh implementation and join |
| --- | --- | --- |
| H1 M01–04 | Read byte windows, initialize parameters, project and normalize, compute ordinary attention and dense feed-forward maps | Shared C loops. The first specialized block exports projected q,k or a reshaped X to MESH-2 |
| H2 M05 | `DENSE` builds W at n≤8, expands the lifted key and applies W. At 16 it lifts z and reads all N features. `FEATURES` lifts each token's q and z once and retains every key | MESH-1 through MESH-4. Host tanh, scaling and cell test. Same causal softmax and value projection consume the result |
| H3 M06 | `DENSE` forms each scalar weight independently in extended precision and multiplies by X | MESH-1,2,3,5. Join at binary32 map output. |
| H4 M07–09 | Analytic pullback in canonical coordinates, clip and update. Exhaustive small monomial derivative, independent explicit FFN derivative and smooth directional probes | Same reverse formulas applied to the actual Mesh-driven activation tape. Matrix and vector gradients are host work. R5 separately exercises Mesh derivatives |
| H5 M10–11 | Token sorting, CDF, resume, context rebuild and validation | Same boundary. Check byte decisions as well as logits and probabilities |
| H6 M12–13 | Count, sample explicit rows and columns, reverse, time and verify | [operators.c](../reference/operators.c) checks arbitrary input sweeps on host. It separately applies the product vectors through MESH-1–5. Measure charged work, emitted bytes, tracked peak and stored operator bytes |

H7 in [M14](schedules.md) imports each operator once per run, batches
a complete row or projection, exports the tape and checks the store.
H4 consumes the retained nominal values. H2 adds an explicit wider
feature calculation for the 256-position comparison. Rebuild on reload.

For H1 [oracle.c](../reference/oracle.c) supplies an independent scalar
check of the conventional blocks. H6 [inspect.c](../reference/inspect.c)
uses MESH-1,2,3,5 for trained row and column probes and
[summary.c](../reference/summary.c) verifies the analysis on host.
The paired H2/H3 paths write every rewritten scalar at the common store
boundary. Count capture inside each timing and compare outside it. Apply
[M13](mathematics.md) when no paired trace is available.

`SMOOTH` uses no precision store for derivative checks. `HOST` uses
the same compact score identity with a precision store for overhead
diagnosis. Neither diagnostic is a Mesh timing. The optional R routes
use exact values, separate contexts and their own public policies.

## Graphs, changes and refusal

See R6 for executed F02 selection, changed coefficient replay, stale
rebind, rebuild and suppression by a second output. The application may
reuse a plan only with matching registration generation, graph, signature,
domain, precision, axes, arities, term counts, observation set, settings
and budgets, and successful public revalidation. On `MESH_STALE_PLAN`
discard, recompile and verify against fresh execution. Charge that cost.
Reusing a plan never means retaining a previous result for new values.
Keep graph certification alongside the timed run when graph mode is
requested. A fused scalar is ineligible when the cache itself is observed.
Record status, actual ID, result metadata, declared and observed work
and peak, before and after each workload. Preserve every refusal,
including R7's rank limit. There is no implied route from arbitrary
dense data to rank-one CP.

**H6 · Structured map inspection.** In [inspect.c](../reference/inspect.c)
`image` uses ordered binary64 products and sums on both snapshots.
Each 416-value term stores A then B at offset 128. `render_map` instead
scatters full outer products into dense rows, one term at a time.
`line` sends a rank-one selector through MESH-1–3 with the current
factors or their two transposes. Read the resulting CP at each position
through MESH-5. This interval checks the trained coefficient on these
inputs. The rounded display law is checked against the separate dense
image. An activation store has a different precision contract.

**H1 · Loss and windows.** Both tape paths in [model.c](../reference/model.c)
use the same target-aware softmax. Attention requests probabilities
and a shifted log partition only. [run.c](../reference/run.c) checks
the split before any allocation or graph evaluation in `try_train`.

## H8 · Prepared Mesh execution for E11 and E12

Use MESH-6 with the same domain, policy and native format as the
[schedule reference](schedules.md). [tile_planned](../reference/tiles.c)
imports one input value for the current row, compiles a public
two-input graph for `gpt.contract` on first use, checks the single
output and verifies `implementation=gpt.schedule.contract.v1` in
`mesh_plan_explain`. Each dispatch uses `mesh_plan_run`, with a new
input and the correct bound weight. Export, validate, copy required
cells and release the input, result and blob. No host substitution
after a failed registration, plan, execution or export.

One [engine](../reference/ensemble.c) fixes the context, registry,
policy, operand roles, family and coefficient shapes. Under those
conditions key its causal plans by row length 1–256, with distinct
up and down slots at R=2. Different heads can reuse the plan, never
one another's weights or projected keys. On commit or training reload
retire the old values, invalidate the prefix and import one causal
weight per expanded head and one value per structured map. Reuse a
plan only while its entire signature is unchanged. Keep the owning
revision live for training, with fresh immutable buffers for inference.
Release plans and values before destroying the context. Return to the
registered live baseline. A changing registry needs a fresh context.

## H9 · Practice host work

The host owns the [aligned controls](../reference/interventions.c),
[epochs and replay](../reference/trajectory.c), input validation,
serialization, optimizer, scalar [refinement](refinement.md), ordinary
network and pullbacks. The conventional check streams explicit features
and expands both structured maps. Report those costs separately.
The `compact` rows measure one engine. The `gpt.schedule.contract.v1`
rows sum all calls and final certificate paths in a context, including
any second engine used for comparison. The built-in S17 and S15 counters
and their `certified` field are zero on this extension path. The same
line's live peak, work and emitted bytes cover the entire context.
Release a phase before starting the next. Sum work and emission within
each process for the [reference limits](verification.md).
