# Verification and comparative experiments

[Record](record.md) · [Mathematics](mathematics.md) · [Route map](specialists.md)

T01–T05 are specification checks. T06–T16 are acceptance procedures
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
only. No dense oracle runs on the large case.

**T04 — Capacity witness.** Periodic, 2048³, R = 3. Place unit impulses
at (p,p,p) for p = 512, 1024, 1536. Use singleton intervals on input.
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

**T05 — Limits.** A fresh one-byte output budget must refuse an int64
read of rational one with `MESH_BUDGET`, leave the output unchanged
and emit nothing. Each numerical trial uses a fresh default v1 context,
32 MiB tracked live limit, 16 MiB output and 10¹² work units. Require
the initial live count after cleanup and successful destruction.
Run the reference on a 64-bit host with a 128 MiB address-space cap
and 10 s local timeout in the Linux verification environment. Exclude
build and sanitizer overhead from this check. A 32-bit work counter
cannot represent this reference profile. Charges are conservative
accounting units, not CPU instructions. The limit is explicit because
the tiny exact outputs can incur large admission and work charges.

## Application fixtures

Provide deterministic presets with their generator revision, exact
input file and SHA-256. Distribute the small files under the project
license. Use the same term order on all paths.

- **Quick.** 64³, unit spacing, zero origin, thermal diffusivity 1,
  periodic, three triangular plumes with centers at the three diagonal
  quarter points, amplitudes 1, 2 and 4 K. Each factor is
  `max(0, 1 - abs(i-center)/8)`, amplitude in x only. Heat steps 0, 1
  and 2 observed in one history. At each time request the total,
  a probe at the first center and a 9 × 9 section centered there,
  normal to z. Require completion within 30 s and 256 MiB per worker
  on the recorded Linux reference class, one thread per worker. Limit
  required numeric output to 4 MiB. No downloads.
- **Representative.** 128 × 96 × 64, same profiles with centers at
  corresponding per-axis quarters, zero exterior. Include a fourth
  plume at (1,2,3) of amplitude 2 K, clipped at the boundary. Request
  steps 0, 1, 2 and 8, a depth image, a central z section, both
  integrals (full and 8³ corner), gradient and Laplacian on that corner,
  a first-center probe and a 9³ grid sampled at half spacing from the
  origin. Track heat loss near the face. Use the dense three-sweep method
  and both factored methods. This is a synthetic transient, not laboratory
  validation.
- **Capacity.** Periodic with three diagonal unit impulses as T04.
  Use side lengths 32, 64, 128, 256, 512, 1024 and 2048. Centers are
  quarter points, observations scale by translating the T04 windows.
  Compare logical voxel counts, not side lengths. Attempt all feasible
  points on the common ladder. The 2048 case is mandatory on Mesh.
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

Quick and representative workflows must pass on all three backends.
Capacity must pass on Mesh across the ladder. Require all methods on
the 32³ capacity case and the first two structure ranks plus the R = 6
counterexample. Record other ladder points even if refused. A successful
point requires all requested values, checks and cleanup within budget.
Report a limit with its diagnostic or the explicit preflight arithmetic.
An incorrect answer is always a failure. The prepared observation
experiment is separate from the required cold cases.

## Application acceptance tests

| Test | Check and decision rule |
| --- | --- |
| T06 | Build from clean checkout and exported copies. Run the quick workflow offline, vary the case, compare all methods. Parse reports and verify the displayed result against the saved files. |
| T07 | Reproduce T02–T04 in the application and run the representative case. Verify required observations, enforce the ceiling on the 2048 Mesh run and inspect actual routes. Reject a constant result or host fallback. |
| T08 | Use axis lengths 1, 2 and unequal dimensions. Verify a signed impulse, a constant periodic field, a clipped edge, a unit shift on one axis, identity and unequal taps, and a five-tap binomial row [1,4,6,4,1]/16. Verify periodic total and nonincreasing nonnegative heat maximum. Use the direct stencil as oracle. |
| T09 | On an interior affine field with unequal spacings (1,2,4), verify its physical gradient and zero Laplacian. On the sum of squared physical coordinates verify second derivatives 2 and Laplacian 6. Check all faces separately by direct differences under both boundary rules. |
| T10 | Use distinct axis markers. Reassemble ordered chunks and compare with the full small volume, all section orientations, partial boxes and projected plane. Verify quadrature on a constant, trilinear interpolation on an interior multilinear polynomial and coarser/finer aligned samples. |
| T11 | Save after two passes, terminate the worker, restore in a fresh process with a new context and advance six. Compare with eight uninterrupted passes. Verify all exported queries, metadata and preview orientation. A diagnostic must leave the next evolution unchanged. |
| T12 | Reject wrong counts, bad units, offset overflow, nonfinite data, invalid tap tables, unknown versions, invalid sizes and excess output. Test allocation failure, partial write, cancelled sink and refusal followed by a valid call. Check outputs, cleanup and diagnostics. |
| T13 | Exercise the public consumer with two inputs, two independent serial sessions and a rejected query. Compare against separate command runs. Check static and shared linkage, leak and undefined-behavior diagnostics on supported hosts. |
| T14 | Execute both scaling series and the comparison protocol below. Preserve actual outcomes, including slowdowns, blocked cases and unattempted points. Recalculate summaries independently. |
| T15 | Use a new source via VOL1, a changed coordinate and a different kernel. Round-trip the input, verify the worked session and confirm a downstream user needs no Mesh checkout. Review installed headers, examples, licensing and offline documentation. |
| T16 | Check exact, enclosed and conventional numerical paths independently, including cancellation, near zero, wide intervals and range refusals. Demonstrate that violating a tolerance prevents a favorable comparison. |

## Comparison protocol

The independent small dense oracle and its rational expectations check
the mathematical meaning. For application comparisons use an optimized
dense CPU implementation with separable passes and a separate conventional
C implementation operating directly on the supplied factors. Permit
blocking, reuse and streaming on both. Describe caches and update costs.
Do not require a dense allocation from a conventional method that
does not need it. State when an optimized result applies only to the
chosen implementation.

Start from the same input bytes, output list, hardware limits and
numerical task. On small exact fixtures require rational equality.
For practical comparisons, compute independent exact or high-precision
reference answers for the requested checks. Use evaluated rational
profiles and independent direct summation for small cases. At large scales
use analytic T04 values or independent per-axis reference calculations
on specified samples. For an output of reference magnitude v define
`tol = 1e-8 + 1e-10 * abs(v)` in that output's units. Reject nonfinite
answers. A point estimate must be within tol. A Mesh interval must contain
the reference and have width at most tol, with the stricter T04 width
on the impulse task. If the oracle has uncertainty, use an independently
certified enclosure and require the comparison to hold throughout it,
or mark the result inconclusive. Do not claim equivalent certification
for binary64 versus interval arithmetic. If certification is required,
compare only methods that provide it.

Use serial isolated workers, release flags, equal optimization policy
and no fast-math. Time with a monotonic clock. Separate parse, construct,
import, plan, compute, extract, required output and disposal. Also measure
the complete worker. Exclude independent validation and optional plots.
Record cold runs and compatible repeats (1, 2, 8 and 32 observation
sets) separately. Count rebuilds. Identify the first observed crossover,
if any. A common preparation cost may be reported separately but must
appear in end-to-end results.

For comparative publication, predeclare cases, timer resolution and host.
Use one untimed warmup then 12 matched blocks rotating the six orders of
three methods twice. For a feasible pair alone alternate the order six
times each. Keep interruptions and timeouts in the log. Repeat a whole
block only for documented external interruption. Require 12 valid blocks
for timing claims. Report median paired time ratios and the range from
third to tenth ordered ratios as a distribution-free median interval
(about 96% coverage for independent continuous trials). If the interval
contains one, or independence is doubtful, make no directional claim.
Do not generalize one case to the product. A single quick run needs no
statistical claim.

Measure peak resident memory on a fresh worker using the OS high-water
counter with units and platform recorded. Label unsupported values
unavailable. Report Mesh context counters separately. For time and memory
divide conventional by Mesh at the same scope. For capacity divide largest
successful tested voxel counts in the reverse direction. Require positive
denominators. Record limits not reached and gaps in the ladder. No ratios
from failed, missing or incomparable observations.

### Report contract

`report.json` uses integer schema version 1. Include run ID, software
and input digests, environment, compilation and invocation, budget and
worker method. Store an array of observations keyed by case, backend,
phase and trial. Include requested and actual backend, route IDs, status,
reason, duration in ns, process peak in bytes, context counters, dimensions,
term count, output size, validation method, expected and observed values,
tolerance and evidence paths. Store large integer counts and exact values
as decimal or fraction strings, finite elapsed and byte counts as integer
strings, and unavailable values as null with a reason. Status distinguishes
success, mismatch, refusal, unsupported, timeout, unattempted and error.
Comparison records identify numerator and denominator observations, scope,
units, statistic, uncertainty and whether measured, derived or projected.
Retain raw samples and exclusion reasons. Publish a reproduction command,
digests and independently checked summary with any promoted result.
