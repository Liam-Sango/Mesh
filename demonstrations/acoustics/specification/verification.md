# G2 verification and comparison protocol

[Record](record.md) · [Mathematics](mathematics.md) · [Builds](architecture.md)

## Executable specification checks

**AC-T01**. Run the [proof commands](../README.md) in a clean
`formal/` with pinned Lean 4.36.0, matching Lake and bundled Std
(Apache-2.0, no external packages). The default build imports each
module. Check that every named theorem occurs in [Audit.lean](../formal/Audit.lean)
and compare [the report](evidence/axioms.txt) exactly. Allow only
`propext`, `Quot.sound` and `Classical.choice`. Reject proof placeholders,
extra axioms, native evaluation shortcuts and missing premises.
The instance calculation uses kernel reduction. The mathematical model
does not verify the compiler or the C implementation.

**AC-T02–06**. Run the [C commands](../README.md) from this project.
The fixtures are generated from [cases](../reference/check.c) and
[dense input construction](../reference/dense.c) with no random seed.
For each zero-based physical coordinate use $a=x\bmod p_x$ and
$b=y\bmod p_y$. All have a unit gain only where $a=b=0$. The uniform
profile starts from rest with unit faces, zero loss and wall. For mixed
cases set horizontal weights to $1+[b=1]$, vertical to $1+[a=1]$,
loss to $[a=0\land b\ne0]$, initial pressure to $[a=0\land b=1]$
and history to $-[a=p_x-1\land b=0]$. Wall is zero except in the
channel. There the bottom south and top north faces have zero coupling,
and the top wall equals the removed vertical weight. All other faces
use periodic indexing. Drive samples beyond the listed three are zero.

| ID | Case | Tile × repeats | Profile and drive | Required check |
| --- | --- | --- | --- | --- |
| T02 | pulse | 5 × 5 by 2 × 2 | Uniform, 1 0 0 | The four hand values in M01 including receiver (9,0). |
| T03 | aliases | 1 × 2 by 4 × 3 | Mixed, 0 1 −1 | A self face, parallel neighbors, delayed drive and sign reversal. |
| T04 | channel | 4 × 5 by 3 × 1 | Mixed channel, 1 −1 1 | Only the periodic direction folds. |
| T05 | array | 8 × 8 by 16 × 16 | Mixed, 1 −1 0 | 360,448 exact full pressure comparisons including both layers. |
| T06 | wide-25 | 1 × 1 by 4 × 2 | Uniform, 1 0 0 | Constant spatial mode gives $u^t=t$. After 25 steps export exactly $25\cdot8^{25}=944473296573929042739200$. |

For **each** case check initial and subsequent steps 1–10. Read every
stored component, verify tape shift and scaling, decode every logical
cell and compare both levels with the independent physical stencil.
T06 continues through step 25 with Mesh alone and checks the closed form
there. `levels` counts both layers through step 10. `nnz` counts
coalesced entries. `peak` and `output` are context bytes and `work`
is charged work. The output total counts the diagnostic reads too.

**AC-T07**. Before propagating each case, independently change one copy
of the gain, wall, past and current pressure, restoring after each
mutation. Require each to fail the period check, including the initially
silent T03 source. Reject a nondividing width. Require the restored
period and full-grid period to pass. Fail the process on any bad
check, import, call, read, unreleased context bytes or close error.

The reference requires 64-bit counters and the [R01–06 budgets](specialists.md).
On Linux check the built binary alone with `(ulimit -v 131072; /usr/bin/time
-f '%e seconds %M KiB' timeout 10 build/reference/check)`. Enforce 128 MiB
address space and ten seconds, excluding compilation. Rebuild separately
using Clang and GCC with warnings as errors. For a diagnostic build use
`-O1 -g -Werror -fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer` and omit the address limit. These are feasibility
checks only. Comparing a combined verification process with one backend
would give a meaningless performance ratio.

## Application acceptance tests, all planned

All workloads use the exact input bytes of one AC2 job across the three
backends. Use generator version 1, the profiles above and no random
variation. Set $h=1/100$ m, $\Delta t=1/100000$ s and $P=1$ Pa.
Default probes, in order, are $(0,0)$, $(N_x-1,0)$, $(1,0)$,
$(p_x\bmod N_x,0)$ and $(0,0)$ again. By default request a tile-sized
frame anchored at the origin at steps 0, 2 and $T$ and save the final
restart and previews. Use compact job input except where indicated.
These software experiments describe a synchronized array or repeated
channel. A single point source in an otherwise empty large room is a
different input.

| ID | Procedure and exact acceptance |
| --- | --- |
| T08 | Run T02–06 through all three backends. Independently compare all cells and tape samples. Sum M05 with exact integers aligned to a common exponent at each step. Check unforced conservation, loss and driven work as applicable. Include $T=0$ and $T=1$ jobs with frames only at those available times. |
| T09 | **Quick** uses T02, 10 steps and a final full frame replacing the last tile frame. Verify the hand trace, first seam arrival at step two, all required output files and the complete decoded checkpoint. Run offline under 128 MiB address space, 10 s and 64 MiB file output per backend. |
| T10 | **Representative** uses T05 for 64 steps and **channel** uses T04 with 16 × 1 repeats for 32 steps. Also run T05 with a full final frame and a full input. Compare matched cold and repeated jobs. |
| T11 | **Structure** keeps the 128 × 128 domain while varying square tile side over 8, 16, 32, 64 and 128, mixed T05 drive, 32 steps. Move one source in one copy of a full job, change a single reciprocal face pair or a boundary, then test a nonrepeated history. Require rejection of each invalid fold and exact full-period recovery. Check an isolated source and an attempted fold across channel walls. |
| T12 | **Capacity** holds the T05 tile, drive and 32 steps fixed. Test square repeat counts 1, 2, 4, 8, 16, 32, 64, 128, 256, 512 and 1024 in that order on the full-grid and Mesh paths. Attempt the entire ladder independently including after refusal. Compare the largest tested successes only. Record an unbounded upper end if the last succeeds. |
| T13 | **Restart and editing** save immediately before and after each nonzero drive sample in T03, after step 8 in the channel and after step 24 in T06. Reopen, concatenate prefix and suffix and require uninterrupted observations. Test all nine source and destination backend pairs for valid periods, full-only restore for invalid periods, reset, changed job rejection, fresh-session edits, interrupted sink and no duplicated output. |
| T14 | **Failure and recovery** cover invalid dimensions, mismatched counts, nonreciprocal or inadmissible coefficients, malformed records, out-of-bounds probes, truncated state, checked arithmetic, unsupported version, context work, memory and output limits, cancellation, timeout and I/O failure. Confirm diagnostics, cleanup and recovery. Hit exact limits and one beyond. |
| T15 | **Delivery** test each build and platform in A04, static and shared. Copy only this project into a clean tree against an independent installation. Inspect resolved header, link, runtime and data paths for checkout dependencies. Use an installed-library C consumer without the driver to run two different jobs, inspect results, fail and recover. Run compiler warnings, ASan and UBSan where supported and leak checks. |
| T16 | **Cost and reproducibility** run the protocol below. Recompute the summary independently from raw records. Verify that a changed pressure, missing output, slowdown, missing comparison and inconclusive interval each block acceptance. |

T08–11 and T13 use an independent exact full-grid oracle, with widened
integer limbs for long horizons. Compare every requested numerator,
exponent, unit, index, order, duplicate, frame, preview and decoded
restart, including recovered history and tape. For T12 beyond feasible
full runs, independently evolve the 8 × 8 periodic stencil by M01 using
native exact arithmetic. Check every required output, every stored
restart component and logical seam probes. Verify the full solver's
pre-serialization state at feasible sizes in a separate correctness
run so an incorrect site cannot be hidden by tile output. This validates selected
observations and state using M02, without timing an unrun dense job.
No tolerance or missing observation is allowed. Require byte-identical
canonical checkpoints for a given successful comparison. Include exactly
the same output encoding and writing obligations in every timed run.

## Locked comparison rules

The conventional baseline is the optimized full-grid stencil in A01,
versioned with the candidate. It updates every physical site. Permit
face precomputation, zero removal, safe width selection and reuse.
Keep its calculation independent of the Mesh matrix. Use the same
thread, information, job, reset policy, compiler, Release optimization
and output obligations on both paths.

The native tile stencil already uses the spatial equivalence under
study. Retain it for independent correctness and restart checks. Any
timings for it describe the cost of implementing the same reduction
in different ways. Report them separately as optional diagnostics.
Only the full-grid comparison determines G2 performance acceptance.

Use one pinned CPU on the same otherwise idle Linux machine, Release
builds without fast-math, a fresh process and output directory for each
backend and trial, ordinary OS file cache and no result caches. Except
for quick, set 512 MiB process address space, 120 s elapsed and 64 MiB
file output per worker. Quick uses the T09 limits. Include all repetitions in that worker's limits.
Set Mesh context limits to half the worker memory, $10^{12}$ work units
and 64 MiB API emission. Enforce with address limits, supervisor timeout,
application output accounting and Mesh budgets. Record Linux `wait4`
worker `ru_maxrss` in KiB converted to bytes. Workers spawn no children
and use no accelerator. The supervisor and offline result checking are
outside the measurement.

- **Required cold** comparisons are quick, representative, channel and
  the full input and output variant, against the full grid. Protect
  complete elapsed time. Measure with a monotonic clock from input read
  through validation, construction, execution, required data and restart
  writes, close and cleanup. Record phase durations separately.
- **Required prepared** comparisons repeat representative and channel
  for $k=2,8$ identical solves per session on both paths. Include
  reset, each solve and all outputs in prepared elapsed time. Protect
  complete elapsed including setup and teardown, prepared elapsed, and
  end-to-end prepared throughput $kT$ divided by prepared seconds.
  Separately protect propagation rate, $kT$ divided by the sum of
  seconds spent in the step calls alone, including state updates and
  drive shifts, excluding observation and output. Measure those calls
  with identical instrumentation on each backend and record timer
  overhead without subtracting it. Count a step as one complete logical
  grid advance. Record rebuilds and the first tested crossover if any. The standalone quick action is a
  single indicative trial.
- T11–12 scaling and capacity are separate diagnostics with one run
  per point and method. Do not infer no slowdown at unqualified points.
  Keep timeout, refusal stage, error, mismatch, cancellation and unattempted
  points distinct. A failed capacity attempt establishes no maximum.
- For qualification record clock resolution and host first. Use one
  warmup per backend then twelve matched pairs, alternating which
  backend runs first six times each. Use positive raw paired Mesh/full-grid ratios, reporting
  the median and third to tenth order statistics as a per-comparison
  median interval (about 96% coverage under independent continuous
  sampling). Repeat a block only for documented external interruption
  and retain the originals. Require twelve valid blocks. Unresolved
  clock resolution or dependence makes a result inconclusive.
- Elapsed time passes when the upper endpoint is at most one and fails
  when the lower exceeds one. Throughput passes when the lower endpoint
  is at least one and fails when the upper is below one. Otherwise mark
  inconclusive. Use unrounded ratios. **Every** mandatory check must
  pass before application acceptance, even if a speed claim is withdrawn.
  No averaging across cases, workloads or baselines.
- For a strict reduction claim use comparator divided by Mesh, a
  positive denominator, named units and matching scope. Require the
  lower endpoint above one for a measured advantage. For capacity use
  largest tested successful Mesh size divided by the corresponding
  conventional size in logical cells. Omit if either is missing.
  For AC-C01 report the [M06](mathematics.md) counts for retained
  pressures and for spatial updates over the completed steps. Omit
  the update ratio at step zero. Report actual bytes separately.

## Evidence format

Write UTF-8 JSON Lines schema `acoustics/1`. Each row has string `kind`
and `run_id` and the schema string. Use integers for counts, bytes and
ns, finite numbers for ratios and explicit null with a reason for
unavailable fields. Keep signed pressure numerators as decimal strings.

| Kind | Required contents |
| --- | --- |
| run | Project, Mesh and generator revisions, job path and SHA-256, input dimensions, units, hardware, OS, compiler and flags, commands, budgets, timer and memory method, cache policy and dependencies. |
| observation | ID, worker, requested and actual backend, registration IDs, case, trial index, order, repetition count, phase, status, diagnostic, elapsed ns, process peak, context live and peak bytes, charged work and emitted bytes, required output bytes, result paths and digests, validation method and mismatch count. |
| comparison | Source IDs, case, comparator, metric, boundary, units, numerator, denominator, ratio direction, derivation or measured statistic, endpoints, decision and reason. |

Emit a row per phase and trial, including whole-run totals. Retain immutable
raw files and SHA-256 manifest, all exclusions and worker failures.
Reproduce tables via the [driver](product.md) from those records and
compare with an independent recomputation. Review the exact release build
before promoting any application advantage.
