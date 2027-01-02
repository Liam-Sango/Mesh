# Verification and comparative experiments

[Record](record.md) · [Mathematics](mathematics.md) · [Route map](specialists.md)

T01–T05 and T19–20 are [specification checks](operations.md). T06–T18 are acceptance procedures
for the future application. Run the [reproduction commands](../README.md)
from a fresh project copy. A failed comparison stops a claim, even when
the execution completed quickly.

## Checks available now

**T01 — Lean.** Build the default package with the pinned compiler.
Run [Audit.lean](../formal/Audit.lean) and compare the printed declaration
names with every theorem in `formal/Volume/*.lean`. Reject missing
declarations, proof holes, unreviewed axioms or a change of premises.
The accepted foundational dependencies are `propext`, `Classical.choice`
and `Quot.sound`. Inspect the statements as well as the build status.

**T02 — Boundary witness.** The exact Q fixtures are the 2³ unit impulse
in M07's worked example, once with zero exterior and once with wrapping.
The direct oracle uses integer numerators and common denominators. Check
the opposite corner at step one independently as 1/64 and 1/8.

**T03 — Composition.** Repeat both boundary modes with a 3 × 4 × 5
field of three terms. For zero-based term q, axis d and coordinate i
generate `(i*(q+1) + 2*d + q + i*i) mod 5`. No external data or seed.
Run the same observations for all four small fixtures.

1. Expand the input and use all 27 neighboring contributions for H.
   Compare against S48 through the complete output paths R05–R09.
2. Branch from H separately to H again, three first differences, three
   second differences and positive half-cell interpolation in all axes.
   Spacing is one. Do not feed one diagnostic into the next.
3. For each of nine states check every voxel, every depth sum and the
   grand total. The dense oracle uses positive and negative neighbors
   directly. The Mesh path instead supplies convolution offsets.
   Compare reduced dyadic fractions exactly using canonical scalar text.
   Require 117 values per pulse and 657 per mixed case.

The input magnitude is at most 192. The first heat numerator is bounded
by 192 × 64, and the second or any branch by 192 × 4096. The total over
60 cells fits in signed 64 bits. This argument covers the fixed fixtures
only. No dense oracle runs on the large cases.

**T04 — Capacity witnesses.** Use periodic cubes of side n = 2048,
4096 and 8192 with R = 3. Place unit impulses at (p,p,p) for
p = n/4, n/2 and 3n/4. Use singleton intervals on input.
Run H and H². The supports remain disjoint. The independent 1-D impulse
responses are [1,2,1]/4 and [1,4,6,4,1]/16. Their products give voxel
values. Each z response sums to one, so the projected image uses only
the x and y responses. At each step check the following.

- All three centered 3³ windows and matching 3 × 3 projected windows.
- The origin in both the volume and the projection, with expected zero.
- The total, with expected value three.

That is 111 values per step. Require containment of each exact dyadic
answer and absolute enclosure width at most 1e-8. These tests deliberately
sample a large field. They do not verify every voxel or the outer ring
of the second impulse response. Report only the observations executed.

For each size, also apply R10 to the two measured totals. Interpret
each impulse as 1 K above ambient with cell side 1/128 m and diffusivity
1/65536 m²/s. A heat step takes one second. Use uniform volumetric
heat capacities 4,194,304 and 8,388,608 J/(m³ K). The three impulses
give a conserved sum of 3 K, hence 6 J and 12 J. Check containment
and width ≤ 1e-8 J for each of four energy readings per size. These
are host conversions of existing observations, recorded separately
from the 222 Mesh scalar checks.

**T05 — Limits.** A fresh one-byte output budget must refuse an int64
read of rational one with `MESH_BUDGET`, leave the output unchanged
and emit nothing. Also import the exact 2 × 2 × 1 diagonal from M07
twice. At `max_rank=1` require `MESH_BUDGET`, a null result and no
emission. At `max_rank=2` require the R01 → R08 → R09 route to return
[1,0,0,1] in order at time zero. The rank limit is the only change.
Each T02–05 and T19 numerical trial uses a fresh default v1 context,
64 MiB tracked live for T04 and 32 MiB for the other numerical trials,
16 MiB output and 10¹² work units, except for the isolated one-byte
refusal. T20 uses 32 MiB live, 16 MiB output and the default 10⁸ work
units per boundary, sharing that context for both signs. Require
the initial live count after cleanup and successful destruction.
Run the reference on a 64-bit host with a 128 MiB address-space cap
and 10 s local timeout in the Linux verification environment. Exclude
build and sanitizer overhead from this check. A 32-bit work counter
cannot represent this reference profile. Charges are conservative
accounting units, not CPU instructions. The limit is explicit because
the tiny exact outputs can incur large admission and work charges.

### T19 — Signed physical observations

Run [physical.c](../reference/physical.c) after T05 with the small-case
limits, one fresh interval context per boundary. E16 retains stdout.
On a 3 × 4 × 5 grid use clipped triangular plumes of radius two cells
at the origin and opposite corner, amplitudes −2 and 1 K. Set spacings
to (1,2,4) m. The independent [oracle](../reference/dense.c) generates
all cells in eighths directly, then uses the dense 27-tap stencil.
Each row below gives the comparison count **per boundary**.

| Checks | Test and independent decision |
| ---: | --- |
| 6 | R11 → R05 at entry, then R05 on H. Compare the full sum, integral and C = 3 energy with the dense cells at both positions. |
| 24 | At entry and H, extract the origin 2³ box. Check all eight values, their sum, physical integral and energies for C = 3 and 6. Require a deficit. Reject absent or nonpositive capacity, scalar units and a generic-filter prefix. |
| 120 | Custom filter at entry and on H. The x offsets −2,2 carry weights −1,2. The y offsets −2 through 2 carry [1,4,6,4,1]/16. Use z identity. Compare all 60 values each time with direct neighborhoods. Distinct y offsets can wrap to the same index. |
| 47 | On H select sections normal to each axis at index one. Scan the dense array independently to check order. |
| 12 | Six depth sums and six physical line integrals on the xy window starting at (1,1) with extents (2,3). |
| 420 | Six derivative channels and one Laplacian on every cell of H. Use the explicit divisors 1,2,4 and 1,4,16 on direct differences. |
| 35 | Source origin (−2,3,−4) m. Sample a 3³ grid starting at (−2.25,4.5,1) m with strides (0.75,2.5,9) m and a 2³ grid from the source origin with strides (2,2,8) m. Compare against integer quarter-index tent products, including aligned samples and both exterior sides. |
| 1 | With source origin zero and h_x = 3 m sample (−1,0,0) m on H. Compare the output multiplied by three against twice the first x value plus the left exterior value, which is zero or the last x value. Require containment after inward rounding of the test bounds. |
| 2 | Replay source and H for a cubic grid of side 2 m per cell. At one second compare the origin probes at H for diffusivity 1 and H² for diffusivity 2 m²/s with direct heat histories. Require the doubled diffusivity's one-step label to be half a second. |

Require 667 checks in each boundary mode. Additional predicates check
the VOL1 term boundary, duplicate and out-of-range offsets, undefined
clock labels, cancellation, excessive width and displaced intervals.
Every independent numerator is a small integer. The initial magnitude
is at most 3, the largest denominator is bounded by 8 × 4096 × 64 × 16
for even the combined heat, sampling and derivative factors. A factor
of 60 cells, 48 for energy and 16 for absolute stencil weights still
leaves these integer intermediates below 2⁵³. The fixed dyadic oracle
values are exactly representable. For the non-dyadic third compare
the dyadic numerator instead. R15 requires containment and absolute
width at most 1e-8, including on that rescaled test. Widen the computed
width before accepting. Use IEEE binary64 with gradual underflow and
ordinary rounding, no fast-math. The checks cover these fixtures only.

### T20 — Exact VOL1 heat and energy

Run [exact.c](../reference/exact.c) after T19 in the same executable.
For each exterior rule evolve the signed corner pulse for one step.
Use the actual Q total and corner tile to calculate joules for capacities
16 and 32. Compare all 16 signed energies against independently weighted
cells from the dense 27-tap loop. For a positive unit pulse at C = 16
the whole volume must give 16 J with wrapping and 27/4 J with zero
exterior. The origin gives 2 J in both. Reject 1/3 and a zero divisor
in this fixed-denominator reader. Keep all E13 output as the E16 prefix.

## Application fixtures

Provide deterministic presets with their generator revision, exact
input file and SHA-256. Distribute the small files under the project
license. Use the same term order on all paths. T14 uses practical
precision, unit spacings, zero origin and thermal diffusivity 1.
At each named step issue queries in the listed order. A total or box
integral returns two channels (sum, physical integral), depth returns
two (sum, line integral) and gradient returns x, y, z. Keep all channels
even where unit spacing makes values coincide.

- **Quick.** 64³, unit spacing, zero origin, thermal diffusivity 1,
  periodic, three triangular plumes with centers at the three diagonal
  quarter points, amplitudes 1, 2 and 4 K. Each factor is
  `max(0, 1 - abs(i-center)/8)`, amplitude in x only. Heat steps 0, 1
  and 2 observed in one history. Set capacity to 16 J/(m³ K).
  At each time request the total, whole-volume energy,
  a probe at the first center and a 9 × 9 section centered there,
  normal to z. Each axis profile sums to 8 before amplitude scaling.
  The periodic energy must remain 16 × (1 + 2 + 4) × 8³ = 57,344 J.
  Require completion within 30 s and 256 MiB per worker
  on the recorded Linux reference class, one thread per worker. Limit
  required numeric output to 4 MiB. No downloads.
- **Representative.** 128 × 96 × 64, same profiles with centers at
  corresponding per-axis quarters, zero exterior. Include a fourth
  plume at (1,2,3) of amplitude 2 K, clipped at the boundary. Request
  at each of steps 0, 1, 2 and 8 a full depth image, the full section
  at z index 32, both integrals (full and 8³ corner starting at the
  origin), gradient and Laplacian on that corner,
  a first-center probe and a 9³ grid sampled at half spacing from the
  origin. Track heat loss near the face. Compare the dense three-sweep
  method and Mesh. This synthetic transient tests the discrete model.
- **Capacity.** Periodic with three diagonal unit impulses as T04.
  Use side lengths 32, 64, 128, 256, 512, 1024, 2048, 4096 and 8192. Centers are
  quarter points. At H and H² request the centered boxes in increasing
  center order followed by the origin, the corresponding depth windows
  in that order, then the total, using T04 geometry.
  Compare logical voxel counts, not side lengths. Attempt all feasible
  points on the common ladder. Require the complete ladder on Mesh.
  These comparison jobs use the standard unit spacing and integral
  queries. T18 separately reproduces T04's material observations.
- **Structure.** Fix 32³. Vary R over 1, 3, 16, 128, 512, including
  the payload crossover. For term q and axis d use center
  `(q*(2*d+3) + q/32 + 7*d) mod 32` with integer division, the same
  triangular profiles and unit amplitude. Include the initial construction
  cost. Record any duplicate terms. Also test T03's grid with R = 6
  using T03's modular generator with q extended through 5. Do not
  silently compress duplicates. Both series use unit spacing, zero
  origin, periodic boundaries and the practical precision profile.
  Start at the original factors, advance twice and at both H and H²
  request the total, the 3³ box starting at (0,0,0) and the 3 × 3 depth
  window starting at (0,0). Independently expand the source and check
  every requested value using the direct 27-tap stencil. The initial
  triangle uses absolute index distance and clips at the grid edge even
  for periodic evolution. Use common denominator D = 512 for the product
  of three triangular profiles and D = 1 for the R = 6 integer case.
  Track numerators over D × 64 after H and D × 4096 after H². The
  32³ total numerator is bounded by 32³ × 512 × 512 × 4096 = 2⁴⁵.
  Use checked signed 64-bit arithmetic. Run one complete history per cold
  trial. For prepared repeats use the final observation set on the same
  retained H² state, with the counts in the protocol below.
- **Full output.** Use the 32³ capacity input. After two passes request
  only `2 box 0 0 0 32 32 32` with explicit full export consent. Check
  the 32,768 CSV values in M01 order against the sum of the three
  products of the T04 five-tap responses, including every zero. Count
  the actual stream bytes. The logical packed payload alone would be
  256 KiB for binary64 or 512 KiB for endpoint pairs.

The resulting numeric row counts **per observed step** are 85 for
quick, 39,646 for representative, 140 for capacity, 47 for structure
and 32,768 for full output. A pair of endpoints occupies one row.
T04's reference counts fewer channels than the capacity application.

Use 512 MiB process memory, 120 s wall time and 32 MiB required numeric
output per worker for other application presets unless a test explicitly
tightens limits. Default Mesh settings for those runs are v1, 128 MiB
tracked live, 32 MiB emitted, 10¹² work units. Quick uses 64 MiB tracked
live. Set `max_rank` to 512 for the structure profile so that the
default 256-term limit cannot preclude the last point. Record platform
enforcement and caller-owned storage separately.
If a bound is predicted to be exceeded, report the basis, skip that
allocation and distinguish the estimate from a measured refusal. Never
deliberately exhaust host memory. Do not stop at a first refusal.
Charge all streamed output. An admission gap is not a capacity proof.

Require quick, representative and full output on Mesh and dense,
plus dense capacity through 256³. Test both on the first two structure
ranks and the R = 6 counterexample. Record every other point even if
refused. The native factored implementation has independent correctness
checks in T06 and T17. Its timings and capacity are optional diagnostics.
A successful point requires all requested
values, checks and cleanup within budget.
Report a limit with its diagnostic or the explicit preflight arithmetic.
An incorrect answer is always a failure.

## Application acceptance tests

| Test | Check and decision rule |
| --- | --- |
| T06 | Build from clean checkout and exported copies. Run the quick workflow offline, vary the case, compare Mesh with dense and check the native factored answers separately. Parse reports and verify the displayed result against the saved files. |
| T07 | Reproduce T02–T04 in the application and run the representative case. Verify required observations, enforce the ceiling through the 8192³ Mesh run and inspect actual routes. Reject a constant result or host fallback. |
| T08 | Use axis lengths 1, 2 and unequal dimensions. Verify a signed impulse, a constant periodic field, a clipped edge, a unit shift on one axis, identity and unequal taps, and a five-tap binomial row [1,4,6,4,1]/16. Verify periodic total and nonincreasing nonnegative heat maximum. Use the direct stencil as oracle. |
| T09 | On an interior affine field with unequal spacings (1,2,4), verify its physical gradient and zero Laplacian. On the sum of squared physical coordinates verify second derivatives 2 and Laplacian 6. Check all faces separately by direct differences under both boundary rules. |
| T10 | Use distinct axis markers. Reassemble ordered chunks and compare with the full small volume, all section orientations, partial boxes and projected plane. Verify quadrature on a constant, trilinear interpolation on an interior multilinear polynomial and coarser/finer aligned samples. |
| T11 | Save after two passes, terminate the worker, restore in a fresh process with a new context and advance six. Compare with eight uninterrupted passes. Verify all exported queries, metadata and preview orientation. A diagnostic must leave the next evolution unchanged. |
| T12 | Reject wrong counts, bad units, offset overflow, nonfinite data, invalid tap tables, unknown versions, invalid sizes and excess output. Test allocation failure, partial write, cancelled sink and refusal followed by a valid call. Check outputs, cleanup and diagnostics. |
| T13 | Exercise the public consumer with two inputs, two independent serial sessions and a rejected query. Compare against separate command runs. Check static and shared linkage, leak and undefined-behavior diagnostics on supported hosts. |
| T14 | Execute both scaling series and every required comparison below. Preserve actual outcomes, including slowdowns, blocked cases and unattempted points. Recalculate summaries and each performance decision independently. |
| T15 | Use a new source via VOL1, a changed coordinate and a different kernel. Round-trip the input, verify the worked session and confirm a downstream user needs no Mesh checkout. Review installed headers, examples, licensing and offline documentation. |
| T16 | Check exact, enclosed and conventional numerical paths independently, including cancellation, near zero, wide intervals and range refusals. Demonstrate that violating a tolerance prevents a favorable comparison. |
| T17 | Submit the M07 513 × 513 × 1 diagonal with 513 terms and a time-zero point at (512,512,0) via VOL1 and caller descriptors. Require an unsupported term count before execution on each backend. No fitting or partial result. Pass the full output case on all three. Request the same full box operation on the 2048³ capacity input at H². At least 8,589,934,592 CSV rows exceed the 32 MiB cap even at one byte each. Require preflight refusal with the count, no allocation of the full result and no published prefix. |
| T18 | Check material conversion, clock, region, validation and replay as specified below. |

### T18 material checks

Use the VOL1 example in [architecture](architecture.md). At step one
check the full periodic energy (16 J) and a single corner cell (2 J).
Use the same input with zero exterior and expect 27/4 J for the whole
box. Negate the impulse and require the opposite signs. On a fresh
periodic job double capacity and require doubled energy at unchanged
temperature. Double diffusivity alone and require half the elapsed
physical time at the same step. Save, restore and verify the parameters,
units and observations on each path. Reject absent, zero or negative
capacity for energy, scalar data and energy following a generic filter.
A thermal job without capacity must still allow an integral.

On Mesh reproduce both T04 materials at each of the three sizes using
the physical inputs from T04, full-box energy queries at steps one and
two and the same acceptance bounds. Enforce the application budgets.
Use small exact dense checks and M04 conservation as independent
references. Never request a full voxel export to calculate energy.

## Comparison protocol

### Methods and fidelity

The independent 27-tap oracle checks correctness outside timing. For
T14 compare Mesh with the optimized dense C11 baseline pinned to the
candidate revision. Dense expands M01 once and applies separable
sweeps in z, y, x order, reusing buffers and exploiting contiguous z
access. Native factored applies the same axis rows to the supplied
profiles, using M04 contractions for reductions and evaluating only
requested coordinates. Both may block, stream and reuse state. Neither
calls Mesh. Record the actual schedules, compiler, settings and caches
before collecting trials. The native factored method implements the
same compact mathematics. Keep any timings separate from T14 decisions.

Start from the same input bytes, output list, hardware limits and
numerical task. On small exact fixtures require rational equality.
For practical comparisons check every required output, including the
saved file, order, position, units and multiplicity. Expand the quick,
representative and structure inputs independently with rational arithmetic.
Use the 27-tap stencil, direct differences and direct reductions, with
checked multiword intermediates as needed. For capacity and full output
use the analytic T04 impulse products. Repeated reads must meet the
same checks. For an exact reference value v define
`tol = 1e-8 + 1e-10 * abs(v)` in that output's units. Reject nonfinite
answers. A point estimate must be within tol. A Mesh interval must contain
the reference and have width at most tol, with the stricter T04 width
on the impulse task. If the oracle has uncertainty, use an independently
certified enclosure and require the comparison to hold throughout it,
or mark the result inconclusive. Do not claim equivalent certification
for binary64 versus interval arithmetic. If certification is required,
compare only methods that provide it. In T16 test the validator with
exact values at each inclusive bound and just beyond it. Resolve threshold comparisons
using exact values of the reported numbers or certified bounds. Leave
unresolved decisions inconclusive.

### T14 required comparisons

| Workload | Mesh and dense | Protected measurements per pair |
| --- | --- | --- |
| Cold quick, representative and full output | All | Whole-run elapsed |
| Cold capacity | 32³ through 256³ | Whole-run elapsed at each listed size |
| Cold structure | R = 1, 3 and the mixed R = 6 case | Whole-run elapsed per case |
| Prepared quick and structure | Quick and the three required structure cases | Whole-run elapsed, prepared elapsed and sets per second at each repeat count |

Use one thread, the same isolated Linux host and local filesystem, fresh
processes and output directories, matched Release flags and no fast-math.
No prior process state or result caches. Leave the OS file cache intact.
Time each complete run directly with a monotonic clock from common
input preparation through disposal. Include generation, reading the
identical VOL1 bytes, validation of inputs, import or expansion,
planning, passes, extraction, host work, required CSV and replay files,
the final requested section preview for quick and representative,
recording results and closing outputs. Record phase times separately.
Exclude only independent verification, comparison summaries and optional
plots. Accumulate output and work charges across the worker's lifetime.
The cold case executes its full history and query list once.

For prepared runs generate and read the same source, advance to H²,
then issue only the final query set k = 1, 2, 8 or 32 times on the same
state. Start a fresh worker per k. Allow the same state and intermediate
reuse on all paths. Count every repeated result, including copies and
writes. Measure the complete run including setup, any rebuild and final
cleanup, and separately the elapsed time from the first prepared query
through the last required output. Protected throughput is k divided by
that prepared time in seconds. Report the first observed crossover, if
any. Run the remaining structure points cold and prepared, and attempt
the larger dense capacity points cold, as scaling diagnostics. Keep every
result separate from required comparisons. No timing from a refusal.

### T14 decision rule

For acceptance and publication, record host and timer resolution first.
Use one untimed warmup per method then 12 matched blocks of Mesh and
dense, alternating which method starts, six times each. Keep interruptions
and timeouts in the log. Repeat a whole
block only for documented external interruption. Require 12 valid blocks.
For each protected measure form **Mesh divided by dense** in the
same block. Sort the 12 positive ratios and report their median and
the third and tenth order statistics as the interval endpoints
(about 96% coverage for the median under independent continuous trials,
per comparison). Use unrounded ratios for decisions.

- **Elapsed time** passes when the upper endpoint is at most 1 and
  fails when the lower endpoint exceeds 1.
- **Throughput** passes when the lower endpoint is at least 1 and
  fails when the upper endpoint is below 1.

All other intervals, unresolved clock readings or doubtful independence
are inconclusive. Only strict separation supports a directional
claim. A missing, invalid, failed or inconclusive mandatory check blocks
acceptance, even with no performance claim. Keep decisions per case, k,
measure and comparator. Never average away a regression. The standalone
demo run is indicative only.

Measure peak resident memory on a fresh Linux worker using `wait4`
`ru_maxrss` in KiB, including resident shared pages. Use no child
processes or external devices in a worker. Label unsupported values
unavailable. Report Mesh context counters separately. For optional
reduction factors only, divide conventional time or memory by Mesh at
the same scope and recompute the paired interval in that direction.
For capacity divide the largest successful tested voxel count on Mesh
by that on dense. If 8192³ succeeds, mark the limit as unreached.
Require positive denominators. Record limits
not reached and gaps in the ladder. No ratios
from failed, missing or incomparable observations.

### Report contract

`report.json` uses integer schema version 1. Include run ID, software
and input digests, environment, compilation and invocation, budget and
worker method. Store an array of observations keyed by case, backend,
phase and trial. Include requested and actual backend, route IDs, status,
reason, duration in ns, process peak in bytes, context counters, dimensions,
source and per-pass term counts on compact paths, peak live terms,
spacing, diffusivity and any heat capacity, actual output rows and bytes
per file, validation method,
expected and observed values, tolerance and evidence paths. Store large
integer counts and exact values
as decimal or fraction strings, finite elapsed and byte counts as integer
strings, and unavailable values as null with a reason. Status distinguishes
success, mismatch, refusal, unsupported, timeout, unattempted and error.
Comparison records identify numerator and denominator observations, scope,
units, k, statistic, uncertainty, per-gate verdict and whether measured,
derived or projected. Record order, clock resolution, live and peak
context bytes, phase deltas for work and emitted bytes, and refusal stage.
Retain raw samples and exclusion reasons. Publish a reproduction command,
digests and independently checked summary with any promoted result.
