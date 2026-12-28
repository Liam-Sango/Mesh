# Second-generation resource accounting

**Development specification.** This branch includes an experimental implementation. The requirements below remain acceptance criteria. The [budget guide](../guides/resource-budgets.md) covers selection and limitations. The v1 source baseline is commit `f1046f4`.

## Implementation status

### Work bound review after `7f4e5e5`

The [planner composition argument](planner-work-bounds.md) applies to all
394 registrations subject to the listed local contract obligations.
The [shared scalar derivation](scalar-work-bounds.md) includes a 31-bit
rational addition requiring 205 units under v2. The common helper now
allows 224 units for rational operands of 26 through 31 bits. The change
also affects v1 estimates that use this helper. It leaves the debit
tariffs unchanged.

The following notes derive the narrower bounds used during 32-bit admission.

- [CP and tensor-train distributions and field extraction](tensor-work-bounds.md)
- [Banded systems, bounded linear programs and discrete reductions](linear-discrete-work-bounds.md)
- [Polynomial products, integration and contraction](polynomial-work-bounds.md)

The instrumented replay procedure in the source tree at
`benchmarks/registrations/README.md`
separates independently repriced arithmetic from the remaining accepted
charges. Each registration has its own observed maxima. These are sample
statistics. The proof status stays open for event coverage, phase capacity
and the outstanding assumptions identified in the planner argument.

#### Verification on the development checkout

On GCC x86-64 each policy completed 2,737 unrestricted calls covering all
394 registrations. All 1,555 oracle and 1,182 grid observations fit the
memory-only trial. With the original budgets, the outcomes were as follows.

| Policy | Constrained successes | Work refusals | Within charge limit but refused | Default refusals | High-capacity refusals |
| --- | ---: | ---: | ---: | ---: | ---: |
| Guaranteed | 2,044 | 693 | 690 | 114 | 23 |
| Incremental | 2,252 | 485 | 482 | 78 | 16 |

The public lifecycle ran all 1,182 grid cases under both policies on both
x86-64 and i386. Every grid program finished its aggregate run, including
the result checks and context teardown. The 14 dispatch and five follow-up
refusals reported in the earlier i386 capture no longer occurred. The
inputs and limits stayed fixed. This covers the published scales only.

The unrestricted recount matched 31,578,338 charged units per policy.
Integer arithmetic and limb passes accounted for 15,800,049 independently
repriced units and enrollment accounted for another 135,389. This leaves
15,642,900 units per policy attributed to debit sites without a separate
pricing calculation. The remainder excludes any missing events, which
would be absent from the trace altogether.

The incremental sweep passed 273,472 refusal injections on 1,990 small
cases and 24,465 supplemental injections. Every registration had at least
one fully swept case. The remaining cases retain their adjacent work
limit checks. Selection and limits are described in the
source tree under `benchmarks/registrations/README.md`.

#### Paired v1 performance on this checkout

The v1 comparison used four alternating pairs against `7f4e5e5`. The strict
comparator rejected 73 changed shape hashes. The new integrality flag
participates in hashing univariate, continuous CP and piecewise metadata.
A separate replay of the candidate fixtures calculated both hashes while
varying only this flag in the hash input. All 73 differences were reproduced.
A supplemental comparison joined those pairs by the reproduced hashes.
It required equality of the other fixture fields and oracle receipts.
This is a diagnostic comparison. The original strict comparison remains
unresolved.

Of 2,737 Mesh measurements, 648 stayed within the 15% threshold and 2,089
were inconclusive. Among the 73 remapped cases these counts were six and
67. No Mesh measurement met the repeatable slowdown criterion. The medium
S13 product count reference initially slowed by 82.8%. Four new alternating
pairs gave a 6.9% decrease, within threshold. Load and CPU throttling
varied during the captures. These results cannot establish performance
parity. The fixed v1 profile retained 2,028 successes and 709 refusals.
The common scalar floor changed the unrestricted v1 work and reservation
counts on 54 fixtures per pair, with no status changes.

### Earlier development captures


The versioned context API, nested work ledger, two execution policies, extension contracts and prepared-call replay are available for development. Registration enrollment is explicit. A new implementation ID is ineligible until enrolled. The benchmark inventory resolves each enrolled ID to its operation, source, guard, oracle and three named scales.

Enrollment alone cannot demonstrate tariff coverage. Some native probes still inspect data without an event meter. Multiple kernel families retain aggregate charges and existing capacity estimates. A bound that admits the supplied fixtures can still fail for another valid input. The implementation cannot yet claim a proven work guarantee across the registry. Keep v1 as the supported default and avoid relying on experimental charges as a security or isolation boundary.

Review the generated records with `python3 -m benchmarks.registrations.work_contracts`. Each record keeps its review state separate from successful execution. See the [benchmark guide](../performance/benchmarking.md) and the development commands in `benchmarks/registrations/README.md`.

### Development measurements

The first x86-64 GCC development capture used a modified checkout based on `3dc7fff`. Both policies completed all 2,737 unrestricted prepared calls across 394 registrations. The constrained profile allowed one million work units, 1 MiB above resident live storage and 1 MiB of output. All isolated memory and output trials fit. The following counts describe this capture only.

| Policy | Constrained successes | Work refusals | Refused with unrestricted charge within limit | Default refusals | High-capacity refusals |
| --- | ---: | ---: | ---: | ---: | ---: |
| Guaranteed | 2,029 | 708 | 705 | 139 | 37 |
| Incremental | 2,159 | 578 | 575 | 107 | 33 |

For 455 calls across 137 registrations, the largest reported phase exceeded one million units. This includes kernel reservations. Releasing unused capacity after completion cannot make those phases start at that limit. Smaller safe phases require identifying the work before each possible exit, metering it and testing rollback. The successful replay charge alone cannot establish a smaller bound.

The public context run covered 1,182 grid calls per policy in 807 contexts. The other 1,555 prepared observations used the original oracle setup. Only 101 observations had exports for every operand. In 920 observations the comparison included at least one metadata-only check. These checks leave gaps in payload verification even where the original fixture has an independent mathematical oracle.

The first four alternating v1 pairs against `f1046f4` flagged 18 repeatable slowdowns, including 11 factor-graph cases. All resource record changes concerned timing deadlines. Follow-up measurements after optimizing mode checks still flagged short legacy calls.

### Follow-up on the development branch

The next GCC x86-64 development capture used a modified checkout based on `e2682ac`. Both policies completed the unrestricted prepared inventory. The public context runs covered all three sizes for every registration. The combined and isolated trials used the same limits as the first capture.

| Policy | Constrained successes | Work refusals | Refused with unrestricted charge within limit | Default refusals | High-capacity refusals |
| --- | ---: | ---: | ---: | ---: | ---: |
| Guaranteed | 2,029 | 708 | 705 | 139 | 37 |
| Incremental | 2,225 | 512 | 509 | 105 | 32 |

On the incremental runs, 389 observations across 121 registrations had a phase above one million units. This figure includes indivisible reservations. The corresponding guaranteed runs had 455 across 137 registrations. The difference in observed charges across policies includes differences in metering and cannot quantify a computational speedup.

The follow-up fault experiment exercised 276,850 gates on all 2,016 cases with at most 4,096 charged units and at most 256 gates. A second pass added 23,589 gates on one case for each of the 45 remaining registrations. All 300,439 injected refusals passed. This covers at least one complete observed gate sequence per registration. The 676 other prepared cases had no exhaustive injection run.

An enrollment check uses a balanced binary search over the frozen implementation IDs. For a path with v visited keys and r right edges, the search charges 6v + r units. Every visit pays for the structural iteration, three midpoint operations, a table lookup and a bounded key comparison. Every right edge advances the lower index once. Both subtrees strictly shrink, so a 394-key search visits at most nine keys. The static context test traverses the tree independently and checks every successful lookup at the exact limit and one below. This derivation covers enrollment only.

Native modules can supply a context-aware probe. The planner uses it for both selection and execution. The S49 field adapters also forward the probe to the nested tensor operation. The field bound includes both the execution reprobe and the runtime dispatch scan. S76, S77 and S79 can proceed incrementally when total work overflows and all required storage, indices and individual steps remain representable. Metered native probes reserve `SIZE_MAX` as a marker for unavailable total work under this policy. A representable sum of finite bounds and a fixed extension declaration of `SIZE_MAX` retain their ordinary meaning.

The incremental refusal experiment replays a successful prefix, then supplies one unit too little at a single gate. It checks the refusal, resource diagnostics, cleanup, output atomicity and retained prefix charges. The [benchmark procedure](../performance/benchmarking.md) and `benchmarks/registrations/README.md` describe how to reproduce the measurements. This experiment cannot detect an omitted event. The runtime has both fully split paths and paths with indivisible kernel estimates. Some transfer loops still have different metering coverage between policies. Complete tariff recounts and input-independent proofs of capacity remain outstanding.

The i386 test build uses GCC with `-m32 -msse2 -mfpmath=sse`. A 32-bit work field cannot hold a ceiling above 4,294,967,295 units. The library tests exercise checked overflow and distinguish unrepresentable input attributes from overflow in a derived bound. The i386 Make tests passed. Eight of the 25 public grid programs stopped at a range or budget refusal under each policy. Each run recorded 1,020 successful calls across 378 registrations, with all three sizes completed for 292. A program can stop before attempting later registrations. Treat the missing observations as unverified. Keep those attempts visible in comparisons across word sizes.

Four alternating v1 pairs compared the follow-up checkout with `f1046f4`. All eight captures recorded 2,028 constrained successes and 709 refusals. Only deadline classifications changed in the resource comparison. Of 2,737 pinned timings, 693 stayed within the 15% threshold, 2,041 were inconclusive and three triggered the repeatable slowdown rule. The targeted reruns below used another four alternating pairs on the same binaries. Host contention varied during capture. Preserve both results when assessing readiness.

| Pinned implementation | Case | Full run median change | Targeted median change | Targeted verdict |
| --- | --- | ---: | ---: | --- |
| `S17.kronecker.trace.v1` | `f4e397c93a2547a8` | +92.8% | +9.3% | Within threshold |
| `S18.tt.expectation.v1` | `808717d68deae330` | +44.9% | +0.7% | Within threshold |
| `S49.field.cp.project.v1` | Small grid | +44.3% | +6.5% | Inconclusive |

No targeted rerun reproduced a repeatable slowdown. The registry-wide performance gate remains open.

### Measured policy agreement and remaining proof obligations

The GCC x86-64 follow-up based on `8ed4b00` covered all 394 registrations.
Each policy completed 2,737 unrestricted prepared observations and all 1,182
public grid calls. All prepared operands had typed fingerprints. No prepared
result relied on metadata alone. A sanitizer run of the benchmark probe
covered the incremental inventory after correcting a grouped-product stride
error in the verifier. Fingerprints detect differences in encoded fields.
They do not replace independent mathematical oracles.

The two policies agreed on the prepared charges, ordered debit fingerprints,
comparison counters and public grid call charges. Constrained refusals
remained at 708 guaranteed and 512 incremental. On the incremental path
300,439 injected refusals passed across 2,061 cases, including at least one
case per implementation. The other 676 cases received adjacent limit checks
without exhaustive fault injection.

For a fixed execution let each positive root gate require hᵢ after cᵢ units
have been consumed. At a root gate no reservation is outstanding, so the
available balance is W − cᵢ. Necessity follows from W ≥ cᵢ + hᵢ at each
gate. Conversely, if W meets the maximum of these sums, induction over the
unchanged sequence admits each root gate. Nested draws then depend only on
their enclosing balances. This argument assumes a fixed path, correctly
bounded nested work and no other limiting resource. The probe records the
first maximizing gate and checks successful execution at that allowance
and the adjacent refusal at one less. Both policies passed all 2,737 checks.
This establishes the starting requirement for the observed streams only.

On i386 each policy attempted all 1,182 named cases. Of those, 1,163 passed
through result checking and teardown, 14 refused during dispatch and five
refused during a subsequent oracle operation. Sixteen refusals involved
arithmetic range and three involved the tensor fixture work cap of
1,073,741,823 units. Isolated retries retain the original operands and
limits. They start fresh contexts and cannot stand in for a successful
aggregate lifecycle. The 32-bit v2 continuous polynomial sampling probe now
reports overflow in derived bounds as arithmetic range.

The independent event recount and worst-case capacity review remain open.
The root-gate calculation cannot expose a missing debit, establish that a
composite price matches its implementation or prove a bound for unseen
operands. Keep the proof field pending until those checks are complete.

### Performance disposition for the same checkout

Two v1 comparisons used the same candidate and baseline libraries with
the earlier fixture objects, four alternating pairs per comparison and a
15% threshold. The baseline was `f1046f4`. On the first run, 660 timings
were within threshold, 2,071 were inconclusive and six met the repeatable
slowdown rule. A second run on another core during lower host load recorded
986 within threshold, 1,747 inconclusive and four repeatable slowdowns.
Every resource difference was a deadline classification. Neither run
establishes parity. The table lists all flagged Mesh cases with median
changes from separate four-pair reruns of the affected families.

| Run | Implementation | Fixture | Full | Focused | Focused verdict |
| --- | --- | --- | ---: | ---: | --- |
| 1 | S36.csr.witness_path.v1 | 908f4d0582cd23eb | +50.5% | +9.5% | Within threshold |
| 1 | S39.stats.merge.v1 | 9b7ad28f19c34090 | +21.1% | +2.8% | Within threshold |
| 1 | S61.histogram.min.v1 | 137862774aeee368 | +50.8% | +22.1% | Inconclusive |
| 1 | S61.histogram.min.v1 | a1e42eed5446a06f | +19.9% | +8.9% | Inconclusive |
| 1 | S81.rounding.error.v1 | 9a5e9ef251e34887 | +20.3% | +23.7% | Inconclusive |
| 1 | S95.matroid.graphic_independent.v1 | ca17905bfea863b8 | +18.6% | +10.5% | Within threshold |
| 2 | S33.factor_graph.evaluate.v1 | 95152ee479ec00f7 | +19.2% | +7.1% | Within threshold |
| 2 | S52.inference.marginal.v1 | ce8cd1741bc217cd | +27.0% | +15.0% | Inconclusive |
| 2 | S61.histogram.argmax.v1 | c534b36d40be3772 | +20.7% | −5.5% | Inconclusive |
| 2 | S61.histogram.max.v1 | b7ee42c50b1733a8 | +20.0% | −8.6% | Inconclusive |

The verdict uses all pairs with their uncertainty margins. A median below
15% cannot clear an inconclusive comparison. Preserve all original flags
and inconclusive rows for an isolated-host run before claiming parity.

## Purpose and evidence

Mesh should run a calculation that fits a caller's remaining resources even when a coarse whole-operation work bound is much larger. Callers must also be able to demand a guaranteed work allowance before starting an operation. These are distinct execution policies.

The source baseline comprises 394 registrations across 100 specialists and three shared core implementations. The historical development capture recorded a modified working tree based on `9fa400c` before the source baseline was committed. Treat it as motivation only. Of 2,737 prepared calls (1,555 oracle and 1,182 grid observations), all passed the incremental 1 MiB memory trial. With one million work units and 1 MiB each for additional live memory and output, 709 refused. Of these, 157 charged at most one million on successful replay. All 552 higher-charge calls used reservations. Only five of those had more than one million direct charges plus explicit inner debits. The remaining balance includes unmetered loops. These observations cannot establish a safe discount. The default and high-capacity prepared-call trials refused 139 and 37 respectively.

The design must preserve the mathematical result, precision contract, structural limits, ownership and failure atomicity of every route. It makes no wall-time, host RSS or universal admission guarantee. A smaller accounting number alone demonstrates no computational advantage.

## Model selection and compatibility

- Existing creation paths, default values, public layouts, callbacks, symbols and `mesh.work.v1` semantics stay intact. A v1 prepaid ceiling remains charged in full. No automatic migration or conversion factor is allowed.
- A future additive, versioned creation interface must explicitly select `mesh.work.v2`, its execution policy and an explicit work limit. Model and policy are immutable for the context. Unknown choices fail before creating a context. Existing usage queries must identify the selected model. New diagnostic fields require a separate versioned interface.
- Graphs, plans, values and extensions cannot cross context ownership boundaries. A plan binds the model, tariff revision, policy, registry generation, request, input signatures and any proofs used for admission. Generation mismatches return `MESH_STALE_PLAN` before execution. Signature and intermediate checks follow the ordering below. A fresh context requires a fresh plan.
- Both policies use the same tariff. A tariff or accounting-rule change needs a distinct model identifier and new baselines. Algorithm and route changes may change event counts. Record build and route identity when comparing charges.
- V2 remains opt-in through migration. No published v2 support claim until all registrations have a reviewed contract. Never silently invoke v1 prices inside v2. A missing contract makes that route unavailable under v2, with an explicit reason. An implementation pin names exactly one implementation. A specialist pin restricts selection to direct matches within that specialist. Both bypass automatic input conversions and candidate and state limits. Format, precision and resource guards still apply.

This proposal covers context-owned facade operations. The standalone core execution interface retains its existing work contract. A facade bridge to a core algorithm must price its work explicitly under v2. Context creation starts a provisional ledger after fixed configuration checks. An unsuccessful creation publishes no context, releases all provisional resources and discards that ledger. No later context inherits it.

## Quantities and invariants

Let W be the context's cumulative work limit, C irrevocably consumed work, R outstanding reserved capacity, and A freely available capacity. All start at zero except W and A, which start equal. Context initialization work after ledger creation follows the same rules as any other work. The following identity must hold after every transition.

```text
C + R + A = W
R = sum of exclusive balances of all active scopes
0 <= C <= W
```

Each route supplies independent quantities.

| Quantity | Meaning | Permitted use |
| --- | --- | --- |
| E | Deterministic prediction of ordinary work, possibly unknown | Ranking feasible routes |
| D | Proven upper bound on further consumption, possibly unknown | Cost analysis and composition |
| U | Proven sufficient starting capacity including nested reservations, possibly unknown | Guaranteed admission and explanation |
| H | Required reservation for the next bounded phase | Incremental admission |
| C | Total price of events actually committed, including failed attempts | Enforcement and usage reports |
| R | Capacity held exclusively for unfinished work | Preventing overcommitment |

E cannot authorize execution or cause a budget refusal. An unknown bound is distinct from zero, a finite maximum and arithmetic overflow. Use checked integer arithmetic, including on 32-bit hosts. Check against remaining capacity by subtraction before addition. An unrepresentable estimate ranks as unknown. An unrepresentable whole-work bound cannot support guaranteed execution. Incremental execution remains eligible if a reviewed bounded decomposition exists. An unrepresentable concrete allocation, index or shape fails under its existing range or budget contract.

### Ledger transitions

Every transition is atomic with respect to the context. Existing context access and callback reentry restrictions remain in force. No operation may observe another scope's exclusive balance as available.

| Action | Precondition | Effect |
| --- | --- | --- |
| Direct debit d outside a reservation | d ≤ A | Increase C by d and decrease A by d |
| Reserve h from the context | h ≤ A | Decrease A by h and increase R and the new balance by h |
| Delegate h from a parent | h ≤ parent balance | Transfer h to the child without changing R |
| Debit d inside a scope | d ≤ its exclusive balance | Decrease that balance and R by d and increase C by d |
| Close child | No open descendants | Transfer remainder to parent |
| Close root | No open descendants | Return remainder to A and reduce R equally |

A rejected transition changes no counter. A failed request retains all earlier debits. A scoped operation cannot fall through to a direct debit or borrow outside its parent. A reservation has one owner and closes exactly once on every exit. Transferring a balance never counts as consumption. C never decreases. On return from an outermost public operation R must be zero. Successful and failed calls must expose their charged deltas without requiring tracing.

**Safety argument.** The initial state satisfies the identity. Each permitted transition transfers equal quantities between disjoint balances. The precondition prevents a negative source and the identity bounds every destination by W. Induction gives the invariant for arbitrary nested scopes. This establishes ledger safety only. To establish execution coverage, every reachable work event must also be priced and dominated by a successful debit before it runs.

Only top-level releases count as returned context capacity. Repeatedly reserving and returning capacity can produce totals greater than the work limit or the largest representable integer. Saturate such diagnostic aggregates with an explicit overflow flag. Never saturate enforcement counters or feed diagnostic totals back into admission.

### Worked boundary

With W = 100 and C = 20, a root reserves 60, spends 12, delegates 30 and the child spends 9. C is now 41, R is 39 and A is 20. The child returns 21 to its parent. Closing the root returns 39 to A. The next phase may reserve 59. A request for 60 fails without changing C. A later failure releases outstanding balances and leaves C at 41 if no further events ran.

## Tariff and coverage

The proposed v2 tariff counts logical implementation events. Work units are dimensionless. Use unsigned 32-bit limbs for accounting independent of pointer width. For a magnitude with b significant bits use L(b) = max(1, ceil(b / 32)). Charge signed values by magnitude and include sign handling in the operation. Prices apply before executing each listed event.

| Event | Units |
| --- | ---: |
| Fallible metered operation entry, planner node visit, candidate probe, conversion edge visit, kernel or phase dispatch | 1 each |
| Structural iteration, sparse entry, state transition, table lookup or comparison of fixed-width keys | 1 per visit or comparison |
| Fixed-width scalar arithmetic, comparison, bit operation or elementary interval endpoint operation | 1 per operation |
| Explicit block copy, scan, clear, hash or serialization of b bytes | ceil(b / 4) per pass |
| Tracked allocation or resize attempt | 1 plus any explicit copying or initialization |
| Integer comparison, addition or subtraction of limb lengths m and n | 1 + max(m,n) |
| Integer multiplication by schoolbook arithmetic | 1 + m × n + m + n |
| Integer shift producing k limbs from m | 1 + m + k |
| Long division of an m-limb numerator of a bits by a nonzero divisor of b bits, b ≤ a | 1 + (a − b + 1) × (4m + 4) |
| Shorter dividend, division by zero check or trivial identity path | Fixed check plus any actually executed copy or comparison |
| Rational operation | Sum of executed integer operations, comparisons and reduction steps |
| Euclidean reduction | One structural visit and one priced remainder per iteration, then any exact divisions |
| Extension callback | Declared entry price and metered body, or a reviewed opaque fixed charge as defined below |

Constant-time configuration access, usage and diagnostic snapshots, non-fallible handle queries, ledger operations, refusal reporting and prepaid release or destruction have no entry charge. They must remain available at zero work. No unbounded scan may be hidden in an exempt query.

Each event has one owner. A fixed-key comparison counts once, even when implemented by scalar comparison. A table lookup includes its fixed address calculation. Price separately any variable probe chain. A structural visit covers loop control and address selection, with arithmetic in the body charged separately. A byte pass pays the increase in ceil(prefix bytes / 4), so two consecutive one-byte chunks on the same pass cost one unit together. Never inspect a byte past a terminator or a declared boundary. A fresh pass resets the prefix.

A composite price replaces the covered inner arithmetic and its internal limb traffic. It excludes separately allocated storage, explicit passes outside the primitive and caller loop visits. Never charge both a composite and its constituent events. A word-sized remainder on the machine-word path costs one fixed operation. A general remainder uses division pricing. A rational add must account for each cross-product, sum, denominator product and actual reduction. Neither a zero shortcut nor cancellation can erase earlier charges.

Commit a composite only when its preconditions and required initial storage are ready. If setup fails, charge only attempted setup events. After commitment the whole named primitive price is spent, even on failure. Any fallible inner allocation or input-dependent early exit must instead delimit a separately priced stage. For example, before a long division loop, prepare the remainder, shifted divisor and quotient storage. Account for setup copies and shifts outside the loop price. Charge the loop only when that bounded loop can start. Do not prepay a chain of future divisions as one primitive.

An implementation may batch a known number of unconditional events with a single checked debit. A batch spanning an early exit must split before the decision or reserve the ceiling and debit only the executed events. Price and debit a bounded scan chunk before reading it. No data-dependent loop, retry, validation pass, fallback, implicit traversal or collection of proof metadata may run for free. Tariff bookkeeping itself is exempt. New algorithms outside this table require an explicit event decomposition before admission.

Destruction, rollback and release must remain possible at zero available work. Pay for bounded cleanup when acquiring ownership, including traversal of initialized elements, or include it in a documented composite event. The ownership contract must prove that the prepaid cleanup covers every exit, without a second debit at destruction. Host allocator internals and arbitrary callback code are outside Mesh's instruction accounting.

## Planning and execution

### Guaranteed policy

After charging planning, require a finite U for the complete run. Compilation checks feasibility without holding a reservation across calls. Run checks again and reserves U before the first execution event. This guarantee covers work only. Invalid input, allocator failure and other independent limits can still fail. Every required debit and delegation must fit the remaining balance. A final balance of zero is valid. An overrun under an accepted signature is a contract defect. Return `MESH_INTERNAL`, report the responsible phase and prevent publication.

For every accepted input and every execution prefix of a scope, including failure paths, let d be committed debits in that scope and its descendants since opening. Let r be the sum of outstanding exclusive descendant balances, excluding the scope's own free balance. The scope needs a capacity bound at least max(d + r) over those prefixes, including the instant after each delegation. Establish this recursively for every child. D bounds d alone and must not substitute for U. Spending 3 then delegating 8 to a child that spends 2 requires 11 units even though the final consumption is 5. Test admission at 11 and refusal at 10 for that schedule.

For consecutive, non-overlapping scopes X then Y, a sufficient composition is D = D(X) + D(Y) and U = max(U(X), D(X) + U(Y)). A conservative sum of both capacity bounds is also safe. For overlapping scopes use the prefix rule. The same capacity proof applies to H within a phase. For exclusive branches charge the decision plus the maximum branch bound. For repeated phases sum over a proved iteration limit. For a graph count each scheduled node once per execution, plus conversions, validation, staging, output processing and bounded cleanup. Include shared subexpressions once when executed once. A fused route must supply its own proof. Do not sum a parent ceiling with work already delegated to children.

### Incremental policy

A route may start with unknown U only if it has a finite, reviewed entry phase and a progress argument. Every phase specifies its input facts, bounded tasks, output facts, safe stopping point and cleanup obligations. A phase may be one scalar event. At each boundary perform the following steps.

1. Use already established facts to select a deterministic next chunk. Any extra inspection or bound computation must itself be metered within a preceding phase.
2. Check independent structural, memory and output requirements. Reserve H for the chunk. If it does not fit, select a smaller certified chunk when available, down to the smallest declared safe step. Never retry an unchanged state indefinitely.
3. Debit each committed event from the reservation before executing it. Keep intermediate values private. A debit exceeding its phase proof is a contract defect even if the context has spare work.
4. Close the phase, release the remainder, update the proved facts and advance the progress measure. On refusal unwind all scopes, staged values and temporary storage.
5. Publish only after all outputs and guarantees have passed validation. No partial result, resumable token or automatic restart is implied.

Use a well-founded progress measure such as remaining cells or ordered worklist positions with a proved expansion limit. Charge chunk selection and retries. When the next shape is unknown, start with a finite metered inspection step. No zero-cost cycle may inspect new input. A phase requiring more than its proved H aborts with `MESH_INTERNAL`. A legitimate inability to reserve the next minimum step returns `MESH_BUDGET`.

An incremental compile success does not promise completion. A request can consume work and then return `MESH_BUDGET`. A smaller valid chunk cannot change the mathematical operation, reduction order where observable, precision guarantee or output identity. A route with no safe split must declare an indivisible phase. Report its minimum required headroom. Never split an irreversible external action across an unprotected boundary.

### Selection and metadata

Filter by requested pin, format, domain, precision, policy, structural limits, available conversions and search limits. Then test work feasibility for the selected policy. Rank eligible candidates by E then predicted peak live bytes, reversing these priorities for memory preference. Unknown predictions sort last on each axis. Break ties by stable implementation and conversion identifiers, then stable graph order. An exhausted search is distinct from a proved lack of feasible routes. Charge search even when no route wins. Do not switch routes after a run begins.

When pruning alternative prefixes, equivalent result metadata alone is insufficient. Require equal continuation semantics, compatible proofs and dominance in prediction, consumed-work bound, reservation headroom, live sets, future peak and output requirements. Unknown quantities cannot establish dominance over a finite alternative. Explicit search truncation must report incomplete search. Test two prefixes with equal visible metadata and opposite E and U order, where only the higher-E prefix can complete. With sufficient frontier width both preference orders must retain the feasible route. With width one, record any truncation.

A proof used to reduce a bound must be established on import or by a metered phase and preserved by every relevant transformation. Record the scope and validity of integrality, common denominators, active support, local ranks, block widths and reachable states. Propagate only facts implied by the operation. Invalidate unknown facts. Recheck required facts on plan reuse before relying on them. A tighter measured result may narrow a downstream envelope but never expand the planned guarantee silently.

Check generation before dispatch. Include input validation and runtime re-probes in the work proof. An inability to fund validation can return `MESH_BUDGET` before a mismatch is known. Check input signatures before the first kernel, retaining source identity for inference and Schur operands. Check intermediate envelopes after conversions and before each consumer. A mismatch at either point returns `MESH_STALE_PLAN` and retains earlier charges. A valid signature that violates the implementation's own proved work ceiling is an internal contract defect.

For example, an elimination route can reserve one pivot search, measure the resulting active row widths, then reserve a bounded row update. A parser can separate feasible-rule discovery from weighted accumulation. A tensor transfer can count local bond pairs and meter only visited cells. Each needs a proof of charge coverage, overflow handling, termination and cleanup for its smallest step.

## Other limits, failures and extensions

Preserve all eleven [budget fields](../reference/types/configuration.md). Work capacity cannot pay for memory or output. Track resident bytes, owned live bytes and the historical peak separately. Check additional live storage before allocation, including overlapping inputs, temporaries, retained results and plan storage. Use actual liveness for sequential phases and sum simultaneously live objects. Preserve coefficient, term, rank, context-width, conversion and search ceilings. Incremental work permission never waives these checks.

A failed call leaves caller output slots unchanged and restores staged emission charges to the entry value. Retain earlier successful emissions, consumed work and peak history. Release all unpublished handles and allocations and restore borrowed references. Acquire every output reference, validate all destinations and debit the entire final slot-copy pass before writing the first caller slot. The publication pass must then be infallible, including with input aliasing and duplicate output positions. Export is a separate charged operation. Host effects already performed cannot be rolled back. Preserve the sampler's full bit-limit preflight before any external read.

Current extension probes have no metering scope and the existing envelope requires finite bounds. Unknown whole-run bounds and metered probes require versioned declarations and a compatible callback interface. Do not reinterpret existing fields or pass a v1 callback a different scope contract.

For extensions, include probe, execution and validation in the contract. Use a child scope for execution and validation with shared scratch limits. Require v2-aware callbacks to declare event coverage, charge before work and release scratch on all exits. An opaque callback is eligible only with an explicit trusted finite v2 declaration covering all paths. Debit that fixed service price before invocation and report it separately. Never infer it from v1 telemetry. A callback cannot mint capacity by returning early. Reject unsupported callbacks before invocation. Callback cooperation is a trust boundary. Mesh cannot enforce host instruction counts.

Under v2, scratch consumes live bytes including headers. Price its allocation attempt, initialization and linked-list search by the event table. Prepay final reclamation when linking a block. The first scope failure is sticky through validation and publication even if the callback ignores it and reports success. An opaque declaration covers the callback body only. Mesh-owned plumbing remains separately metered. Verify ignored overruns, failing validation, re-probes, scratch remaining live through validation, early free and forced cleanup.

## Diagnostics and acceptance

A plan explanation must identify the model, policy, selected route and conversions, E, U, first H, structural proofs and independent limits. Include D and represent unknown quantities explicitly. Execution diagnostics must identify the failing node, phase, resource, requested amount, remaining capacity, direct and scoped debits, opaque fixed charges, peak reservation, released capacity and whether the failure was ordinary exhaustion or a broken proof. Classifications must distinguish work, live memory, output, coefficient width, rank, terms, context width, conversion depth, search and arithmetic range. Preserve the public error and ownership contract. Diagnostic reporting must work without allocation on the refusal path. Optional detailed tracing must not change billed events.

Each registration requires a versioned record of supported policies, pricing decomposition, phase boundaries, proof dependencies, bound derivations, cleanup obligations, external effects and independent reference fixtures. Shared implementations may share a proof only after documenting differences in domains, attributes and shapes. Reviewers must trace the record to source and challenge worst cases independently.

| Gate | Required evidence |
| --- | --- |
| Ledger | Transition and fault tests for exact fit, one less, zero, nested reservations, failed delegation, overflow, repeated contexts and cleanup at exhaustion |
| Coverage | Independent event recounts for small inputs, bounded-loop proofs for larger inputs and checks that every registered route has a record |
| Mathematical behavior | Preserve all 394 registrations, oracle checks and 1,182 three-size conventional comparisons. Verify pinned, routed, fused, unfused and reused plans wherever applicable |
| Adversarial behavior | Wide coprime denominators, cancellation, zeros, sparse and dense extremes, rank growth, malformed requests, stale proofs, allocator faults, callbacks and output aliasing |
| Guaranteed execution | No work overrun after successful reservation on valid inputs. Validate the derived bound independently of measured averages |
| Incremental execution | Inject refusal at every phase boundary on small cases. Verify progress, minimum step, unchanged outputs, retained charges and no leaks |
| Compatibility | Existing consumer and ABI tests, v1 regression suite, both build systems, supported word sizes and sanitizer runs |
| Performance | Paired captures on the same host and build settings, separate reference timings, explicit matching and disclosure of unresolved noise or regressions |

### Evidence protocol

Freeze the [registration inventory and capture procedure](../performance/benchmarking.md) from the source checkout (see `benchmarks/registrations/README.md`) by exact implementation ID, including the three core IDs. For both policies require all 394 pinned contracts, oracle receipts and three named scale observations per ID. Preserve the original 2,737 case identities separately from any new cases. The 1,182 grid rows are a subset. Keep context and fixed-width axes labeled as such. No route substitution, dropped refusals or smaller input replacements. Record deterministic generators, seeds where used, operand payload fingerprints, request attributes, policy, reference identity and correctness tolerances. Shape metadata alone cannot establish identical values.

Maintain separate correctness, resource-safety, admission-efficiency and computational-advantage reports. For each model and policy record both prepared calls and complete application lifecycles. Include planning and reuse costs. Capture constrained, default and high-capacity work, live and output profiles plus unrestricted calibration. Retain failures, clock-floor observations and unmatched fixtures. Compare conventional algorithms using identical mathematical tasks, precision, memory scope and timing boundaries. Mesh work units cannot be imposed on unrelated implementations.

Record configured caps, resident floor, limit scope, isolated work, live and emission trials, and combined outcomes. Report prepared, attempted, rejected before start, succeeded and failed counts with denominators. A profile below starting residency is a pre-start refusal. Preserve raw records and run the inventory audit with `--require-complete`. Pin build, platform, compiler flags, runner, clock and binary identities. Use the paired comparison rules in `benchmarks/registrations/regression.md` with at least four independent alternating pairs and the predeclared 15% threshold. Report clock-floor and noisy comparisons as inconclusive for equivalence. Investigate repeatable regressions before approval.

For a fixed route and deterministic event stream, define T as minimum remaining free work at entry with no outstanding scope and all other limits held fixed. Recreate identical starting state for each trial. Define B = C(exit) − C(entry). Report T, B, T − B, peak reservation and largest indivisible phase. Verify adjacent integer limits by replay. Binary search requires a monotonicity argument. If budget-sensitive route or chunk choices change the stream, report observed intervals and route changes instead of asserting a global minimum. Classify every refusal. A zero refusal target, lower unit counts across model versions or a single aggregate speed ratio cannot establish readiness.

Approval requires complete case reconciliation, no unresolved correctness, accounting or safety failures, independent recounts under the frozen tariff and documented disposition of each performance regression or inconclusive comparison. Compare admission changes only within the same model, policy, route and event stream. Report changed routes or algorithms separately with their own evidence. Reject any apparent improvement caused solely by increasing B to shrink the gap.

## Adoption sequence

1. Freeze v1 fixtures, contracts, build identity and accounting traces. Approve the v2 tariff and versioned interface design separately.
2. Prove the ledger and fault behavior in isolation. Instrument event coverage in a development build before permitting release of unused reservations.
3. Pilot one direct-charge route, one reserved route, a multi-node plan and a callback. Compare guaranteed and incremental outcomes under identical inputs.
4. Migrate by shared kernel family, beginning with the largest unexplained admission gaps. Require a coverage record and adversarial evidence per registration.
5. Run the complete gates, publish measured limitations for review and require a separate decision before any default change.

Changing the default remains a separate decision.
