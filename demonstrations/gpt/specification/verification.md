# G5 verification and comparison protocol

[Workloads and prior decisions](pilot.md) · [Operation map](operations.md) · [Retained outputs](record.md)

## Reference acceptance

Build and run [the commands](../README.md) from a clean export. Require
a 64-bit POSIX host, installed Mesh 1.0.0, nearest-even, C11 with FP
contraction disabled, no fast math, one CPU thread, no GPU. Budget
512 MiB resident, 256 MiB emitted by Mesh, 128 MiB tracked live and
180 CPU seconds per release reference executable invocation. Limit
retained console text to 64 KiB per invocation. Separate proof envelope
4 GiB, 15 minutes active CPU. Allow host scheduling pauses. Do not use
the timing fixture to assert an absolute wall limit under contention.

All 35 rows are required. The first 27 follow below. [T28–35](practice.md)
add epoch, combined, refinement, plan, persistence and intervention
checks. Run both additional targets for complete evidence. The same
limits apply separately to each pairs, batch and restore process.
Use the arithmetic profile of T23–27 and OpenSSL libcrypto for these
checks. Each ID has prefix GPT-. E1–E12 identify exact
captures in [record](record.md). R1–7 and the tensor T labels in other
files are local to their own indexes. Trials use fixed inputs, checked
before results are interpreted. All reference programs fail closed on
a correspondence error. For T23–27 also require the [wider arithmetic profile and case matrix](schedules.md). Exploratory performance and ordinary training
screens must report unfavorable outcomes without turning them into
numerical failures.

| Test | Fixture and actual verification | Evidence |
| --- | --- | --- |
| T01 | Clean Lake build, printed dependencies of every public theorem, source and trust inspection | E1 |
| T02 | `routes` R1–7 fixed projected inputs. Compare raw scores 9, −6 and full TT/CP images, fused and separate observations, HVP, changed plan and rank refusal. `operators` all coordinates at n=2,4 | E4,3 |
| T03 | `product` uses four actual 16-square factors, CP query and key. Check 1,024 entries, all 65,536 products and scalar oracle, full 16⁴ coefficient formula, then five-axis stress | E3,1 |
| T04 | `dense_input` and `product` n=2,4,8,16. Non-product X, explicit row checks and reverse, plus product X through actual S17. Require every selected response | E3 |
| T05 | E3 uses every row and column up to N=256 then 17 indices floor(j(N−1)/16), j=0…16. CP checks all up to 256 then endpoints and i mod (N/8)=1. At four axes compute those complete W rows independently. At five check lifted local factors and every dot summand | E3 |
| T06 | Transposed explicit columns, pairing equality, separate transposed S17 application and WᵀW check | E3,4 |
| T07 | `polynomial` differentiates every factor, query and key occurrence in all 256 terms of a two-wide four-axis score. General X uses opposite sweep directions, one dense perturbation per axis. `directions` probes all learned slots and local subsets separately | E2,3 |
| T08 | No zero, one and two vanishing query factors, exact cancellation refinement, singular thin block, wrong transform and bond growth refusal | E2,4 |
| T09 | `compare` passes actual projected factors through Mesh for the complete four-block objective at n=4 and 16. Require a nonzero gradient in each factor and changed loss on removing each at n=16. Match every tape row, logit, gradient and store. Deliberately corrupt the first stored score and require rejection. Check one trained column and row. For Structured inspect both map directions after the update as detailed below | E2 |
| T10 | `prefix` checks every prefix 1–8, rebuild after eviction and all layers. `control` runs all 256 positions and checks full logit vectors at lengths 1,64,128,256 | E2,7 |
| T11 | `finite_rank` sweeps R=1,2,4,6,8 and both map shapes. Check every cell via independent direct, compact and reassociated calculations, every dX and dA,dB, rank crossover including loss | E2 |
| T12 | `decisions` checks stable equal scores at 1001, log 3, a translated nonuniform target and uniform probabilities. `offset_check` covers the large common shifts below. Check 21 GELU slopes. `ordinary_oracle` independently checks the initialization, affine norms, causal head and feed-forward recurrences and output gradients below. Full-model perturbations exercise two norms, residual, softmax, feedback and tied embedding gradients | E2 |
| T13 | `directions` uses bytes 97,0,97,255 on a three-position smooth objective. `compare` uses the first four labelled positions and compares every tape element and all gradients before an actual update | E2 |
| T14 | `decisions` checks global clip norm 5, zero next gradient, hand-derived first update and second moments. `compare` checks all parameters and moments after every step | E2 |
| T15 | Two subsequent updates each accumulating two three-token windows. `boundary_checks` exercises batch preflight and exact-end commit. Further independent training and validation on identical guide windows for all three architectures | E2,5,7 |
| T16 | `snapshot` reloads active arrays, step, cursor and stream after sampling. Continue with a single-block replay pool and compare to full tapes. Save after a generated byte and rebuild the prompt on the opposite backend | E2 |
| T17 | `sample` with k=8 temperature .8, fixed stream and feedback. Exact CDF seam at half, strict ties, greedy and full logits on two matched runs | E2,5,6 |
| T18 | Bad k, temperature, NaN, exponential underflow in softmax and sampling, draw rollback, out-of-range and ambiguous cells, changed checkpoint count and overlong prompt, nonrepresentable minor, incompatible rank and stale graph recovery | E2,4 |
| T19 | `practical` and `control` full n=16 training, gradients, complete state, cached generation and full-length forward check. Compare the explicit feature pilot with the smaller materialized W run | E5–7 |
| T20 | Independently recount C01–06, actual ABI sizes, every route's context restoration and work. Keep all paired raw observations and the independent architecture screen | E1–7 |
| T21 | `statistics` checks signed panel maximum at the limit and one representable step past it, missing data, first crossing and censoring, median calibration, reverse-ordered pairs, both directions, binomial counts, zero denominators and every verdict. Recount six-pair ratios and both three-seed means | E8 |
| T22 | `generate` checks 8 consecutive aligned training updates, the entire 9-byte prompt, 64-byte continuations with and without stochastic sampling and final states on both paths for all three models | E9 |
| T23 | Signed and zero axes, one and two vanishing dots, explicit pullback, basis image, incompatible rank and ambiguous interval rejection | E10 |
| T24 | Dense, built-in and tiled learned paths, seed 17. Compare every intermediate store, tape row and gradient. Sweep R=1,2,4,6,8 plus n=16 | E10 |
| T25 | Both full 256-position training cases. Independently enclose score (98,36), reject its binary64 neighbour and require certified learned-cell replay on both Mesh paths | E10 |
| T26 | Recomputed stores and full gradient, stale schedule detection, optimizer state, snapshot, five-byte prompt and four feedback decisions per case | E10 |
| T27 | Recount C07. Check call and store counts, context baseline with and without registration, packed offsets and additional retained bytes | E1,10 |

**Independent answers.** [oracle.c](../reference/oracle.c) checks every
one of Standard's 493,248 initial slots from seed 17 by independent
offsets and a wide modular recurrence. Then use bytes 0,255,0 and
two residual rows $c\mathbf{1}+a(e_0-e_1)$, initially
$(c,a)=(1/8,1),(-1/4,-1)$. Write $z(a)=a/\sqrt{a^2/48+10^{-5}}$.
For each block use queries $(1,-2,1/2,3/2)$, keys $z/2$ and values
$(1,-1/2,1/4,3/4)(1/4-z)$ in the four designated head lanes.
Position zero sees only itself. Position one's probability on the
first key is $\operatorname{logistic}(q(z_0-z_1)/(2\sqrt{24}))$.
If $m$ collects the four mixtures, advance in block b by

$$
u=a+(b+1)(1,2,-1,4)\cdot m/64,\qquad
a'=u+[G(z(u)/8-1/16)-G(-z(u)/8)/2]/8.
$$

After four blocks the amplitudes are about 0.718071 and −2.403863.
Only logits 0,255 and 42 can be nonzero. The unshifted normalizer
is $253+\exp l_0+\exp l_{255}+\exp(1/16)$. Check the two losses
(about 8.802028 and 8.907879), all probabilities and gradients at the
output table's unused input row 42 and final affine parameters. Use
the independent long-double scalar computation for the comparison,
never these rounded printed examples.

For a constant row on 0→255 the sparse residual branches give
$J=\log256$, $r=\sqrt{100000}$, $b=-255/256$, $f=1+95r/(96\cdot256)$
and $g=2br\cdot95/96$. The only nonzero gradients are the first shifts
of the final, block-zero second and first norms $b,g/256,gf/256$,
and the input token and position rows, each
$2brf^2(e_0-\mathbf{1}/96)$. Require exact zero in all remaining
slots. Both cases run on each backend. Standard has no Mesh kernel.

**T12 and T15 boundaries.** Set the first entry of each tied token row
to one, use identity four-by-four factors, set the first final shift to
each of $-2^{60},0,2^{60}$ and all other parameters to zero. On 0→255
check every logit, probability, loss against $-\log p_{255}$, 8 bits,
perplexity 256 and failure to reach 4 nats. Require identical forward
and recomputed results on both dense and compact paths. Repeat the
translation test on logits (2,0,−1) with offset $2^{50}$ and target 2.
At the 4,900-byte split reject two length-three windows at cursor 4894
before changing any model byte, trace length or result. Reject zero
length/count, length 257 and an excessive count. At 4893 the very last
target is available. Both tape modes must commit one step to 4899.
Compare the loss, norm, twelve stored scores, active weights, both
moments, step, cursor and stream between these two runs.

**T09 structured inspection.** Compare a saved R=2 checkpoint against
its first update. For each up and down map select its final row and
column. Request the entire line backwards followed by both endpoints
again. Compare all 968 responses and 968 signed differences to two
independent dense renders. Require an actual change on every line and
check containment of every trained entry by S17/S15. For both shapes,
a separate R=4 fold of $(1,2^{-53},-1,0)$ must yield zero. This catches
a wider or reassociated inspection sum.

For the updated Expanded checkpoint, [inspect.c](../reference/inspect.c)
constructs the full column 4,660 and row 65,244 in Cartesian order.
Compare every binary64 coordinate to direct indexing, require a nonzero
change from initialization, and check 17 evenly spaced S15 observations
including endpoints per line against the selectors. For the all-ones
case use column zero, rows 0, 4,352, 256 and 4,096 for the minor.
A unit edit at the origin breaks it.

**Correspondence tolerances.** Exact route projections, checked integer
host identities, dyadic small gradients, tapewise shared finite results,
parameter arrays, moments and all decisions must agree exactly. A
certificate must contain the direct integer answer with width at most
1e−7·(1+abs(answer)) for the interval scale sweep. Check every learned
structured cell before use by M13. The operational comparison is against
the same stored state, without a claim of exact real arithmetic.
Require all outputs finite. For independent finite differences, compare
the smooth reference before stores at the initial checkpoint, directions
from seeds 71–74, step 2⁻²⁰, maximum component error 2e−7·(1+abs(oracle)).
Use 1e−9·(1+abs(oracle)) at 1e−5 for GELU slopes. The scalar Standard oracle uses 1e−12·(1+abs(expected)).
Allow 2e−9 only for recounting the rounded nine-decimal means in E8
and require unchanged screening decisions. Use relative-plus-absolute
1e−12 for equal-logit loss and 1e−15 for uniform probability and moment
witnesses. The 256-token diagnostic uses a fresh, unrounded compact host
score and requires absolute logit error below 1e−6 on the four declared
rows. Finite differences and smooth replay are empirical cross-checks.
A sampled large check cannot establish all entries by itself.

## Combined exchange acceptance

[E13](roundtrip.md) adds a full-corpus training and exchange reference
to the original 35 cases. Use the [documented targets](../README.md#run-the-shakespeare-round-trip)
and one BLAS worker. The terminal training job is a long run with
15,652 updates. Use 512 MiB cumulative Mesh output for the eight-update
process and retain the 128 MiB live context cap. The training and
whole replay have their own measurements. The original short-run
limits above continue to govern E1–12.

| Check | Pass condition |
| --- | --- |
| State and images | Recompute the final model from MGPTTR02, check both format inverses, compare with the original exporter and loader. Reject inconsistent metadata, nonfinite payloads, aliases and damaged files. |
| CPU arithmetic | Compare the independent lifted score and every map output with rational arithmetic on the fixed probes. Exercise rounding seams and positive probability tails, including a nonunit partition. |
| Batched trainer | At initialization and the terminal weights, compare 4- and 256-target windows with the original scalar schedule. Require absolute errors at most 10⁻⁶ in logits, 10⁻⁷ in loss, probability high components, gradient and norm, 2 × 10⁻⁶ in updated weights, 10⁻⁸ and 10⁻⁹ in the moments. |
| Full paired run | Require exact trace bytes and expected lengths in five jobs, changed predictions and learned factors, eight identical update states, byte-identical restored weights and no refused stores. |
| Resource integrity | Check row, edge, plan, import, lift, saved-dot and middle counts. An intentionally duplicated tile must fail. Keep measured time, RSS, logical coefficients and nominal products separate. |

## Application acceptance after authorization

The [practice campaign](practice.md) adds GPT-A08–12 to GPT-A01–07.
Record the model, profile, seed, horizon, exact validated sample and
restart points. Preserve the [completed reference results](record.md#same-model-preservation)
at their tested horizons. Report these decisions separately for every
new workload.

* **Same-model preservation.** Compare Mesh with conventional
  evaluation of the same checkpoint using the same learned coordinates.
  Apply M13 to every required store, state transition and decision.
  This includes validation loss and generated bytes. A mismatch fails
  preservation even if the resulting text looks better.
* **Resource claims.** Use the same model and workload for both routes.
  Report the coefficient ratio, actual allocations and paired timings
  at their respective boundaries. Require preservation before crediting
  any measured advantage.
* **Architecture comparison.** Run the required Standard GPT controls
  and retain every outcome. Apply the loss margins only to the
  corresponding architecture claims. A favourable result cannot
  excuse a preservation failure. An adverse result leaves a successful
  same-model comparison intact.

All rows below are planned. Use the pinned guide, policy and seeds in
[pilot](pilot.md), same ABI/data order per pair. Application trials use
the identical problem on one physical CPU, explicit budgets, release
flags including contraction policy, no GPU, no downloads, fresh processes
per backend. Check v1 context charges separately. Include dependency
versions, CPU, governor, compiler, affinity, clock resolution and observed
limits. Refuse over-budget jobs before allocation if a lower bound suffices.
Do not infer that no other schedule can fit.

| Test | Fixed workload and outputs | Pass condition |
| --- | --- | --- |
| A01 | Quick command and each separate backend in product.md. One n=4 train window, eight held-out predictions and two generated bytes, plus n=16 probe. 512 MiB, 30 seconds per backend | Correct ordered outputs, immediate comparison, reports, preflight and no network on a four-core consumer laptop. Measure one pinned worker |
| A02 | Representative Expanded n=16, 32 training tokens and 32 prompt tokens, two greedy bytes, seed 17, 1 GiB and 120 s. Repeat with 256 positions in 2 GiB and 600 s. Structured R=2 and n=8 Expanded comparisons at length 32 in 1 GiB and 120 s. All four cases include saved state and raw output | Require fidelity and the paired performance gates below for every named size. Also test prepared repeats at fixed checkpoint for 16 prompts, separately charging setup. Count every output |
| A03 | Scale n=2,4,8,16 at context 32, then context 8,32,128,256 at n=16. FFN R=1,2,4,6,8 at length 32. Separate operator d=4 and 5 stress. 512 MiB and 180 s per point | All successful points meet the same fidelity rule. Keep every loss and refusal. Test capacity on each ordered ladder, continue past refusals when independent. Report largest verified point and whether still at the ladder edge |
| A04 | Guide study below. Report all seeds, bytes, sample text, pre/post loss, time-to-quality, training and generation throughput, peak memory, actual optimizer and checkpoint size | Require same-model preservation for each variant. Report a separate decision for each comparison with Standard. Use the predefined margin regardless of the appearance of samples |
| A05 | Train, save, restart, continue and generate with an alternate binary file 0…255 repeated 40 times, split 8192, length 32, two windows per step, seeds 17 and 29. Save after steps 1 and 4 and at generation byte 257. Generate 300 bytes, fixed temperature and greedy separately | Equal state and transcript after resume and eviction. Compare to full-prefix recomputation. Bad version, length, checksum, nonfinite number and mismatched corpus all refused atomically |
| A06 | Checkout, standalone and installed consumer procedures under A05 of architecture.md, GCC, Clang, MSVC, static and shared. Exercise every F ID, standalone manual and examples, JSON parser and raw data consumers | All builds and normal behavior pass. Two independent sessions, recovery, no private interface or checkout dependency |
| A07 | Force allocation failure at each ownership transfer on quick input, cancel every phase, exhaust work, emission and live caps, rebind rank and change graphs. Repeat cold and reused paths under address and undefined-behavior diagnostics where supported | No invalid access, leak, stale result or silent fallback. Live bytes restored, error status and recovery observable |

### Fixed comparison cases

A02 protects Expanded (n=16, lengths 32 and 256), Expanded (n=8,
length 32) and Structured (R=2, length 32). Cold starts train one
window at offset zero, batch one, seed 17. Save the updated state.
Prefill from offset 4900 with the same length, emit two greedy bytes,
feeding back the first. Rebase the full prompt when required by F18.
Preserve ordered prompt and next-token logits, decisions, moments and
checkpoint. For prepared repeats use that exact post-update state,
reset positions for each prompt of the same length at offsets
4900+32j for j=0…15 and request two greedy bytes per prompt. Reset
the cache between prompts. Retain eligible weight plans only. Charge
every rebuild and all 32 output bytes. Use the same cap per prepared
trial as per cold trial. Protect cold total, cold training tokens/s,
cold generation bytes/s, prepared total and prepared generation bytes/s
per case. Include prefill in generation throughout. Only cold has an
update. A01 is a functional and latency-budget gate. A03 uses the same
cold actions where applicable to report scaling and capacity. Neither
A01 nor A03 adds a relative speed threshold. Maintain fidelity on every
valid case. Capacity evidence cannot waive an A02 gate.

For F28, A06 must run the full schedules diagnostic on the reference
profile and check the same observations as E10. On other profiles test
the declared wider implementation or the explicit unsupported result
as defined in [A01](architecture.md). Include the context registration
and native blob lifetimes in A07. Keep the independent A02 performance
workloads and their prepared conventional baselines unchanged.

### Conventional baseline and gates

Use a tuned ordinary C or optimized single-thread BLAS CPU path, blocked,
SIMD and prepared reuse allowed to both sides under the precision contract.
Hold the linked BLAS build and thread count fixed. For the Expanded head
compare with the explicit full feature vectors, projecting each key once,
never forcing full W materialization for application timing. At n≤8 also
test materialized W with prepared reuse. Structured compares with both
dense matrices expanded once per frozen checkpoint, avoiding per-token
reconstruction. For each case freeze the faster valid conventional route
by the median total time of three disjoint calibration pairs on seed 13
per cold or prepared case. Break exact ties in favor of explicit features.
Report both measured paths where available.
A standalone hand-coded implementation of the reduction is a diagnostic.
Use Standard as a separate learning control. Baseline optimization cannot
change state, accepted precision, outputs or required decisions.

Use two warm pairs then 20 measured pairs, alternating starting with
conventional, same worker, monotonic clock. Cold starts include data,
initialization, representation construction, import, planning, execution,
checkpoint and output, reading results and cleanup. Report direct total
and phase times. Prepared repeats start with the same pretrained state,
include all rebinds, writes and final cleanup, and report setup separately.
Batch a fixed 32 repetitions for sub-millisecond operations and divide
by 32. Equal number of requested bytes and updates. Require two successful
and verified observations for a ratio. No outlier removal. Retain incomplete
trials, mark the gate inconclusive if there are fewer than 20 matched
valid pairs. Record OS high-water in bytes per process (Linux getrusage
KiB × 1024, macOS bytes, Windows peak working set), no children, include
shared pages as the OS counts them. Log Mesh work policy, tracked peak,
emission and deltas and host allocations. Report every preflight formula,
timeout and omitted scale.

For each protected quantity sort 20 paired ratios. Use order statistics
6 and 15 (one-based) as a distribution-free interval for the median,
assuming independent continuous paired trials with a common median.
The two-sided binomial tail is 2·21700/1048576. Report ties and
dependence, withhold qualification when assumptions fail. Require upper
Mesh/conventional time ≤1 for cold total and prepared total, and lower
Mesh/conventional throughput ≥1 for training tokens/s and generated
bytes/s separately. A crossing interval is inconclusive. A wholly worse
interval fails. Require correct outputs, independent builds, preserved
predictive behavior and all paired time and throughput gates for
performance qualification. Standard GPT is excluded from these ratios.
Avoid scheduling other work during qualification. Reference pilot
timing is indicative only.

### Controlled architecture validation

**A04, paired execution.** Train Expanded n=16
twice from one initialization using explicit features and Mesh, and
Structured R=2 twice from its common initialization using pre-expanded
dense maps and Mesh. For each matched model verify the ordered store
trace, gradients, state and decisions across all training, validation
and generation actions. A mismatch blocks the study.

**A04, Standard GPT comparison.** Train Standard independently.
Count one result per architecture and seed. Use the guide, the same
split, byte tokenizer and cursor, 128 updates of length 32, batch one,
seeds 17,29,43,53,67,79,83,97 and aligned shared initialization as in
control. Evaluate the first 38
complete non-overlapping windows of 32 targets in the held-out segment
at step zero and every 16 updates. Predeclare 4.0 nats/byte as the time
target. Record first observed crossing, or censored if absent. Record elapsed time including validation at each observation. No early
stop. Compare final paired excess nats/byte to 0.02, using the maximum
of eight seed differences as a conservative one-sided median upper bound
under independent random-seed sampling. Fixed seeds describe this panel
only. Under an independent continuous common-median model the chance
all eight fall below the median is 1/256. An incomplete panel is
inconclusive. An excess above margin or failed run blocks the claim.
Report all 64-byte continuations for prompts `Choose a `, `Mesh ` and
the first 32 validation bytes under greedy and fixed-stream top-eight
sampling at temperature .8. Reset each sample stream to its original
seed per continuation. Record repetition, invalid bytes and visible output verbatim
as escaped bytes. No claim of general language quality from a technical
guide. For any new corpus supply provenance, redistribution terms,
hashes, split, preregistered seeds and a separate outcome. Use 2 GiB
and one hour per run. Only an independent, matched same-model study
can support a performance statement for a particular learned function.

### Machine-readable results

UTF-8 JSON Lines v1. Each object carries integer schema=1, run and case
strings, record tag and status. Use separate comparison records for
same-model preservation, resource measurements, Standard comparisons
and interventions. Identify the model and both routes or the two
architectures in the case and source IDs. Run records include build and dependency
IDs, device, policy, corpus ID, configuration, seed, budgets, command and
ordered actions. Observation records add trial/order integers, phase,
requested and actual backend, checkpoint ID, registration list, count
and byte fields (nonnegative integers), elapsed_ns, cpu_ns, peak_rss_bytes,
context_peak_bytes, work, emitted_bytes, token count, numerical metrics,
tolerances, checksum and result path. Comparison records carry source IDs,
unit, numerator, denominator, statistic, lower, upper, sample count, scope,
kind derived/measured/projected and decision. Missing values use null
with reason. Raw results immutable. Distinguish refused, unsupported,
not attempted, timed out, invalid, mismatch and execution error. Never
emit infinity for a missing comparator or a zero denominator.
