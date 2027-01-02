# G3 verification and comparison protocol

[Project](../README.md) · [Operations](operations.md) · [Evidence](record.md) · [Model](mathematics.md) · [Execution](specialists.md)

## Checks for the specification

**IN-T01 · Formal package.** Follow the [clean build](../README.md)
using Lean 4.36.0, matching Lake and bundled Std (Apache-2.0). No external
packages. Compare [Audit.lean](../formal/Audit.lean) with every named
theorem under `formal/Inference/` and compare its output byte for byte
with the [trust report](evidence/axioms.txt). Reject placeholders,
unreviewed assumptions and native evaluation shortcuts. Only `propext`,
`Classical.choice` and `Quot.sound` may occur as foundational axioms.
Review the [correspondence](proofs.md) and concrete hypotheses as well.

**IN-T02–08 · Reference.** From the project directory run
`make -s -C reference check CFLAGS="-O2 -Werror"` with the installed
public library. Use the [capture](evidence/check.txt). Use 64-bit
counters, built-ins, default v1 limits except 128 MiB context live,
$10^{15}$ charged work and 8 MiB emitted. Run the GCC binary after
compilation with `(ulimit -v 196608; /usr/bin/time -f '%e s %M KiB'
timeout 30 build/reference/check)` on Linux. Limit stdout to 8 KiB.
No external data or randomness. These are functional checks in one
process. Its diagnostic time and peak combine both work and checking.

| ID | Fixture and independent checks |
| --- | --- |
| IN-T02 | [Tiny](../reference/feeders.c). Supply, one feeder and two loads, M08. Set each of the 16 complete assignments by masks. Require R06 and R10 to equal the direct product over 524288. Verify all 12 unnormalized bag cells by summing assignments, mass one and exact host max-product for both loads down. First winner 0111, weight 16128/524288. Also test the 2 × 3 table $(1,4,2,4,1,1)/13$ and first tied maximum 01. Apply scores −2 and +1 by first-axis state. Expect −8/13 before and 1/6 after likelihood (3,0,1) on the second axis, with new mass 18/13. |
| IN-T03 | **Radial57.** Use M08, 56 pair tables, 224 input coefficients, first-edge prior. Verify S51 maximum product four, S52 total one, exact probability of all loads working by the independent product in M08 and the diagnosis below. Check the two root-conditioned best tuples from M08, including all 57 coordinates down. Capture the first clean context peak after the base job. |
| IN-T04 | **Incremental.** Use the nine states below. Reconstruct mass, feeder-down mass and posterior with R12 and compare with a new R03–08 preparation after every edit. Check impossible evidence, recovery and the exact hit count. |
| IN-T05 | [Diamond](../reference/controls.c). Enumerate all eight upstream triples and their deterministic ternary outcome. Verify all 12 cells of the second bag, exact outage expectation and total. Compare R10 and R09 after masking $Y=2$. Repeat on changed $A$ with expected risks $7/16$ and $11/32$. |
| IN-T06 | **Width.** Ten binary axes, every pair of the first $k$ axes forbids 11 with unit weight elsewhere. Others are isolated. Use one clique bag plus singleton children. For $k=2,4,6,8,10$ verify maximum product $2^k$ and total $(k+1)2^{10-k}$ by counting the possible location of at most one set bit. |
| IN-T07 | **Native scale.** Extend M08 to 128 and 1,024 axes. At 128 check the two-load posterior then a live load on axis 117. At 1,024 use axes 9, 10 down and 981 live. Require $Z_e=8407665/268435456$, weighted feeder mass $29295/1048576$ and posterior $256/287$. Each remote observation lies on another branch. |
| IN-T08 | **Refusal and recovery.** Chain the bags 01, 12, 03, where axis 0 is disconnected. Expect `MESH_INVALID` on direct checked-tree import. Fix the parent of 03. Require `MESH_BUDGET` in a fresh context with four axes and `max_terms=3`. In the normal context restore the valid tree and check total eight for one normalized unary prior and three free axes. Require initial live bytes on exit and successful close. |

In T04 use feeder 1 and loads 01, 02 and 07 (axis positions 9, 10,
15). The last column is the supply. A dash means no observation.
Run the following rows in order. Use one `batch set` action per row
with all non-dash entries in column order, including the initial empty
set. Visit the two-slot change from 6 to 7 without an intermediate row.

| State | 01 | 02 | 07 | Supply | Expected posterior |
| --- | --- | --- | --- | --- | --- |
| 0 | – | – | – | – | 95/2048 |
| 1 | down | – | – | – | 1520/3473 |
| 2 | down | down | – | – | 24320/26273 |
| 3 | down | down | up | – | 256/287 |
| 4 | down | up | up | – | 0 |
| 5 | down | up | up | down | undefined |
| 6 | down | up | up | – | 0 |
| 7 | down | – | – | – | 1520/3473 |
| 8 | – | – | – | – | 95/2048 |

The initial regional build computes eight conditional root-pair tables.
All later changes together rebuild seven more, with 57 hits in 72
regional uses. Root evidence alone requires a new final contraction
and no branch rebuild. These are host cache counts, independent of the
fresh oracle runs. Test the exact Q results through R11. For T05 the
bags are $(R,A,B)$ and $(A,B,Y)$, separator $(A,B)$. Conditioning on
$A$ for R09 leaves bags $(R,B)$ and $(B,Y)$ with the original factors.
This is a sum over both slices. For T08 the direct tree import uses the
same native descriptor and validates during import.

Repeat the diagnostics with Clang and with GCC ASan and UBSan under
`-O1 -g -Werror -fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer`. Set `ASAN_OPTIONS=detect_leaks=0` under process
tracing. Run leak checks separately on a compatible host. Omit address limits under sanitizers. Check
cleanup and require identical mathematical output. The combination
of installed build, ABI and accounting version determines the counters.

**IN-T23 · Required calculation checks.** Use the same limits, compiler
matrix, timing command and cleanup rules as T02–08 with `operations` in
place of `check` for both the Make target and executable. Compare the
[second capture](evidence/operations.txt). These fixed computations cover
math shared with planned application tests T09–22. They do not run those
application tests.

- [Investigation](../reference/investigation.c) checks row sums, a cycle,
  negative and zero base weights, a scalar $3/2$, weights $(2,1)$ and a
  free bit giving mass nine. Permute the T12 table into demand-first
  internal order and compare both public and declared layouts cell by
  cell. Observing backorder leaves stock posterior $(1/2,1/2,0)$.
- Start from M08 with both failure rates $1/2$. `direct` loops over
  all 24 assignments in R,A,B,Y order using the source and path
  probabilities and physical status equation. It never reads a Mesh
  descriptor. With blank evidence expect $(12,0,24,0,12,16)/64$ for
  Y,R. Verify all six unnormalized and normalized rows, including
  zeros, by separate temporary masks and S53 with cutset A,B. Compare
  pre/post evidence mass. Read both the S53 total and all six S53
  numerators through R11. Normalize from these exports alone when
  positive. Compare against enumeration, including 24/64 and 28/64
  evidence and all six zero cells with no posterior at zero mass.
  Also cut the first two axes of the T06 ten-axis width-two model and
  request both states of axis zero. Require 768, 512 and 256 for
  total and pinned masses, then 2/3 and 1/3 in that order. In the single-path model use 12 assignments
  and denominator 16. Removing B while observed must fail. With only
  Y=2 retained, remove B and restore it. Expect $10/16$ and $28/64$.
- Cache separate R,A,B and A,B,Y tables. Request all 20 bag cells,
  six private joint cells and mass at each state. Compare to enumeration
  and the two complete bag tables of a fresh S52 job. Run blank, repeat,
  observe Y=0, add R=1 (impossible), retract R, set R=0 and Y=1 together,
  change A to $1/4$, then restore the last job cold. Expect ten builds
  and six hits. The double edit and the cold restart each need two builds.
- [Recovery](../reference/recovery.c) must select tuple 1112 with mass
  $16/64$ at the start and 0011 over 0101 at R=0,Y=1. The latter
  conditional probability is $1/2$. Require no tuple at zero mass.
  Verify the winning weight by original-row multiplication and R06
  after pinning the whole assignment.
- At baseline $P(A=1)=P(B=1)=5/8$. The expected count of unavailable
  paths, signed loss $-2A+B$ and local A fault are $5/4,-5/8,3/8$.
  At Y=1 only two equally likely single failures remain. The means are
  $1,-1/2,1/2$ with mass $3/8$. Compare S54 raw and normalized components
  and the independent M02 conjunction for a local fault.
- Evaluate the T15 repairs plus A worsened to $3/4$ at unit cost.
  Direct risks follow from $1/4+3ab/4$. Require gains in sixty-fourths
  of 6, 6, 9 and −6, or 6, 6, 3 and −6 per cost. Check invalid event
  and cost, zero mass, exact ID ties and signed secant $3/8$ for A.
  B observed up implies no outage. With B down the B repair instead
  gives $28/40-22/28=-3/35$. Recheck the unmodified base.
- Compare the descriptor-derived work and cache counts with
  [O03](operations.md) and `diamond_work`. Record the context peak
  separately for each binary. Do not aggregate their peaks.

**IN-T24 · Unnormalized evidence and state migration.** Run the
[third executable](../reference/migration.c) with the same compiler,
instrumentation, timeout, address-space and context limits as T02–08,
substituting `migration` for `check` in the Make target and binary.
Compare [the exact capture](evidence/migration.txt).

1. Use general potentials on axis 701. In order `low,ok,high`, use
   $(2,3,5)/3$ and likelihood $(1,4,3)/2$. Without evidence the mass
   is $10/3$. The three direct products in sixths are $(2,12,15)$.
   Require all three R07 values and the R06 mass $29/6$. Compute
   $Z_e/Z=29/20$ from the two R06 exports. The allowed subset
   `low,high` contributes $17/6$. A third, masked R06 solve must give
   conditional probability $17/29$. Recheck the live mass.
2. Change the state order to `high,low,ok` with potentials $(5,2,3)/3$.
   Keep the soft slot by name. Require the staged vector $(3,1,4)/2$,
   fresh R07 rows $(15,2,12)/6$ and the same two ratios. Retaining
   likelihoods by position would instead give total $22/6$.
3. Reject replacement of `ok` by an unknown name, a duplicate `high`,
   a shorter list, a different axis ID and a compatible order with
   zero base mass. Only the last refusal needs R06. After each check
   the committed ID, names, arity, values, revision, message handle,
   base mass and live bytes. Then read all three R07 rows and repeat
   both ratio calculations against the preserved state.
4. Replace the likelihood on a separate solve with three zeros.
   Require a zero active-to-base ratio. There is no event posterior.
   Release every handle and restore the context live-byte baseline.

## Application tests, all planned

Generator `inference/1` uses the fixed recipes above, exact rationals
and no random seed. Ship the generator, small models, ordered scripts,
independent expected values and license. Freeze canonical bytes and
SHA-256 before trials. The full and compact workers receive the same
inputs. No prepared messages or precomputed answers enter a cold run.
By default request the base mass, evidence mass and a final portable
snapshot, action log, answers and result records per session.

| ID | Job, workload and required observations |
| --- | --- |
| IN-T09 | **Quick.** T02 four binary variables. Run the two load outages in order then change the second to up and retract both. After each edit read the feeder posterior and mass. At both down read the complete joint table, the supply/feeder marginal, local feeder fault, expected number of down loads and MPE. Verify against all 16 assignments. Print differences and resource results offline under 128 MiB address space, 10 s and 16 MiB files per worker. |
| IN-T10 | **Investigation.** Run the [product transcript](product.md) verbatim on Radial57, then on a fresh job run the complete T04 stream. For each state request the ordered supply/feeder joint, branch posterior, MPE, expected count of unavailable loads and risk of any down load. Verify the first-edge absorption, the M08 hand results including the all-down explanation at state 2, and each output against an independent tree pass. |
| IN-T11 | **Redundancy.** T05 before and after replacement, then remove the backup. Compare the original, repaired and single-path risks $7/16,11/32,5/8$. For the single path define failure as path A unavailable with its original local rate. Preserve event meaning through an explicit output-down flag in each comparison file. Reintroduce B and verify exact recovery. |
| IN-T12 | **Generality.** Read an unrelated multivalued inventory model. One stock axis with states 0,1,2 and prior $(1,2,3)/6$, binary backorder with conditional rows $(0,1),(1/2,1/2),(1,0)$. Use state IDs `zero`, `one`, `two` and `no`, `yes` in index order. Check the two orderings of the joint, every observed axis, the posterior stock given backorder $(1/2,1/2,0)$, and the soft likelihood $(1,2,0)$ on stock alone. Test negative integer scores, duplicated queries, an empty scope, isolated variables, nonunit potentials and T02 ties. Reproduce the T24 unnormalized evidence and event ratios. |
| IN-T13 | **Model construction.** Read and create T02, T05 and T12 through records and the API. Change factor order and axis order with exact coordinate remapping. Compare the whole law on every small assignment. Include the two distinct laws with identical singleton marginals from M01. Reject cyclic CPTs, invalid row sums, arity mismatches, unchecked offsets, dangling references, zero base mass and the T08 decomposition. |
| IN-T14 | **Incremental.** Compare T04 with fresh preparation after each action. Reject a duplicate slot and a bad last state in a batch without committing any part. Include the unchanged read, replacement with a zero likelihood, simultaneous edits on different feeders, late observation on 117 at 128 axes, topology change reconnecting branches and a subsequent reversal. Verify affected directions, hit counts and fresh equivalence. Require an actual clean regional hit and an actual rebuild on local changes. Repeat T24 through the model command and the embedding API, checking the cursor after each refusal. |
| IN-T15 | **Candidate ranking.** Base T05 with $a=b=1/2$. Repair A, B or both by reducing each selected rate to $1/4$ with costs 1, 1 and 3, IDs A, B and AB. Expect improvements 3/32, 3/32 and 9/64. Check descending risk reduction AB, A, B and per-cost ranking A, B, AB, exact ties, an incompatible event, a zero posterior denominator, and unchanged base state after rejection. Compare observation of a component with changing its conditional row. |
| IN-T16 | **Persistence and visualization.** Snapshot before and after state 5 in T04, on state 5 itself and after changing topology. Test all mesh/conventional resume pairs, the full replay bundle and duplicate-free prefix plus suffix. Inspect SVG and JSON IDs, arcs, incident scopes, evidence marks, values, invalidated regions and impossible labels. Mutate version, counts, cursor syntax and state references. Reject incompatible snapshots. |
| IN-T17 | **Width and cutset.** Repeat T06 at fixed 20 axes for $k=2,4,6,8,10,12,16,20$. All other axes remain isolated. Request the singleton for axis 0 and the mass, then repeat with the first two clique axes conditioned and recombined by R09. Try splitting the clique into an invalid tree. Record first refusal, actual storage, work and all larger attempts. |
| IN-T18 | **Capacity.** Use the ladder below. Try the full joint output separately at 57 axes. Require a reported output refusal before writing or allocating the answer under the declared cap. Verify full joint streaming on T02 and T12. |
| IN-T19 | **Legitimate limits.** Trigger each A02 status, exact and one-past limits, wide numerator/denominator growth, cancellation, interrupted output, exhausted context budgets, bad paths and an I/O failure. Confirm no false completed outputs, exact diagnostic, retained prior state, reuse after recovery and complete cleanup. |
| IN-T20 | **Delivery.** Test each A05 build, installed copy and embedding consumer. Independent sessions, repeated open/read/release, failed edits, cancellation and recovery must work without an application entry point. Check strict compiler warnings, ASan, UBSan and available leak detection. |
| IN-T21 | **Performance.** Follow the frozen protocol below. Preserve individual trials and reproduce every reported result from the raw evidence. Failure controls include changed precision, dropped output, a deliberately stale likelihood, a slower paired result and a missing pair. |
| IN-T22 | **Regional stress.** On an eight-feeder 128-axis tree, cycle through the eight noninitial states of T04 four times without resetting. After each state read feeder 1 and load 07 separately, total mass and the local feeder outage event. Verify all 32 updates against independent full recalculation. |

Use exact equality of every scientific value, tuple order, multiplicity,
units, status and tie. No numeric tolerance. Require canonical file
round trips. Compare the actual state before serialization. Include
individual assignments and intermediate separator checks on small
cases. Compare all phases under both input representations, with
recovery from partial actions. Treat mismatches and unverified required
results as failures of acceptance.

## T18 · Capacity and scalable checks

Use the same increasing sequence on each method. Test 57, 128, 256,
512, 1,024, 4,096 and 16,384 binary axes using the M08 radial generator.
At each point read the prior mass, insert outages on 9 and 10, then
confirm the last load belonging to feeder 3 live. Read the
supply/feeder 1 joint, conditional feeder probability and evidence
mass before and after that confirmation. Save the checkpoint. Require
validated application completion at 57 and 128. Record the independent
outcome at every larger point even after a refusal. The reference also
exercises 1,024 with a different fixed remote observation.

Use an independent exact probability pass, leaf normalization, the
M08 observed-branch reduction and explicit enumeration of the reduced
relevant subtree. Check every returned cell against this smaller
calculation. Validate the entire graph and each silent row before
dropping its subtree from the check. Check remote observations by
their actual variable IDs. A selected output check alone cannot
certify a malformed network. Keep the graph and canonical state for
replay. For T17 use the exact combinatorial count including the
marginal $p(X_0=1)=1/(k+1)$, when present in the clique.

Use one worker per point and method. Apply 512 MiB address space,
120 s, 64 MiB file output, 256 MiB context live, $10^{16}$ Mesh work
and 64 MiB API emission. Keep active representation, selection rule
and query contract fixed. Record unattempted points and the limiting
stage. A preflight estimate must describe the chosen method, including
simultaneous storage and exact widths. Never charge a streaming method
for a joint allocation it does not require. A refusal establishes no
global maximum. Report an unreached limit if the final point succeeds.
For C03 divide largest validated Mesh size by largest validated
conventional size in **variables**. Show the corresponding logical
assignment counts separately. Omit the ratio when either size is absent.

## T21 · Conventional comparisons and performance gates

Use the practical versioned implementation on the exact same tasks.
On acyclic factor graphs use optimized two-way sum-product with ordinary
reuse and exact max-product when required. On the diamond use bucket
elimination with order $Y,A,B,R$ omitting retained axes, remapping
to canonical result order. For general graphs choose a deterministic
minimum-fill order with declaration-order ties. Permit normal packing,
specialization, sparse zeros, safe machine widths, early termination,
reusable orders and cached unaffected tables on both paths. Verify each
order and record it. Enumeration and dense materialization supply small
controls and derived counts. A native duplicate of the specific Mesh
schedule may be measured as a diagnostic only. No speed claim follows
from the explicit-table ratio.

Use one pinned CPU on an otherwise idle Linux host, same compiler and
Release flags without fast-math, no accelerators and no result caches.
Use fresh worker processes and output roots per trial with ordinary OS
file cache. Include model reading, validation, factor construction,
decomposition, admission, all required queries and outputs, checkpoint,
close and cleanup in the directly measured cold time. Report component
times and separate input generation from the common canonical job.
Measure monotonic ns, timer resolution and overhead. Measure OS peak
with Linux `wait4` worker `ru_maxrss` in KiB times 1,024. No worker
children. Exclude the checking supervisor, include all worker memory
and ordinary mapped pages as reported. Record Mesh peak and current
live separately. Do not difference cumulative peaks.

- **Required cold** pairs are T09, the T10 transcript, T11 base and
  repaired two-path jobs (read full $Y$ marginal, event, mass and MPE),
  T12 inventory (both joints, mass, backorder and stock conditional)
  and T22. Every pair protects total elapsed time.
- **Required prepared** pairs are T10's nine-state investigation and
  T22, each for 2 and 8 repetitions per worker. Reset to the same
  blank evidence after each repetition and keep only compatible
  static data. Include reset, updates, all results and checkpoint
  writes in prepared time. Protect worker elapsed including setup and
  teardown, prepared elapsed and completed investigation repetitions
  per prepared second. Count rebuilds and the first tested crossover.
- Use T18 limits per worker including all repetitions. T09 instead
  uses its smaller envelope and 64 MiB context live. One quick
  invocation is indicative only. T17 and T18 are separate scaling
  studies, with no timing ratio unless both runs succeeded.
- Record the fixture and host first. Use one warmup per backend, then
  twelve matched positive observations per workload, alternating the
  leading backend six times each. Keep every original pair. Repeat
  only documented external interruptions. Record inconclusive results
  for insufficient resolution, dependent pairs that invalidate the
  interval or missing valid trials. Use the median and third and tenth
  ordered paired Mesh/conventional ratios as an approximately 96%
  per-comparison interval for the median under independent continuous
  sampling. Never select the best repetitions.
- Upper endpoint at most one passes elapsed time. Lower above one
  fails. Lower endpoint at least one passes throughput. Upper below
  one fails. Other intervals are inconclusive. Every required gate
  must pass without rounding before application acceptance. No
  averaging between workloads. For strict measured savings require
  the lower endpoint of the conventional/Mesh ratio above one with
  positive matched denominators. C04 counts hits, rebuilds and
  invalidations directly. Report cache memory and extra work even
  when elapsed benefits are absent.

## Evidence contract

Write UTF-8 `results.jsonl`, schema `inference/1`, with string `run_id`,
`kind` and schema on every row. Preserve the complete raw files,
immutable input and a SHA-256 manifest. Use integers for counts, bytes
and ns, decimal strings for arbitrary-width quantities, rational strings
for exact probabilities, finite numbers for measured ratios, and null
with reason for unavailable data.

| Kind | Required fields |
| --- | --- |
| run | Revisions, generator, model and script digests, physical inputs, methods, dependencies, hardware, OS, compiler, flags, commands, clocks, cache policy and limits. |
| observation | Workload, pair, order, attempt, repetition, phase, requested and actual backend, pins, terminal status, reason, dimensions, arities, logical assignments, factor and bag products, cutset, order, largest live allocation, width, cache cells, hits, rebuilds, exact bit widths, process and context peaks, work, API emission, file bytes, time and file paths. |
| validation | Source IDs, matching rule, reference method and limitations, status, mismatches, failed action or first differing coordinate, reruns and excluded observations. |
| comparison | Source IDs, quantity, units, boundary, direction, numerator, denominator, statistic, endpoints, decision and rationale. |

Generate the readable report from these records. Lead with the largest
validated job per method. Separate derived representation quantities,
actual per-route counters, measured whole runs and proposed targets.
