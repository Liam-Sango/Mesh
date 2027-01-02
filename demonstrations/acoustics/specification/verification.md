# G2 verification and comparison protocol

[Record](record.md) · [Operations](operations.md) · [Proofs](proofs.md) · [Builds](architecture.md)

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

For calibration steps zero through four also compare twice the M05
energy from Mesh pressures with the direct full-grid stiffness product.
Use the tile multiplicity, count each bond exactly once and verify
the exact difference against applied work and damping at steps 1–4.
Check nonnegativity. This shorter diagnostic uses bounded fractions.
The pressure and tape checks continue through the horizons above.

**AC-T07**. Before propagating each case, independently change one copy
of the gain, wall, past and current pressure, restoring after each
mutation. Require each to fail the period check, including the initially
silent T03 source. Reject a nondividing width. Require the restored
period and full-grid period to pass. Fail the process on any bad
check, import, call, read, unreleased context bytes or close error.
For uniform T02 and T06 additionally set every west coefficient to
zero while keeping east equal to one. Reject both proposed and
full periods. Then set both west and east to three everywhere and
require rejection for range even though the pair is reciprocal.
Restore unit weights before the run.

The reference requires 64-bit counters and the [R01–06 budgets](specialists.md).
On Linux check the built binary alone with `(ulimit -v 131072; /usr/bin/time
-f '%e seconds %M KiB' timeout 10 build/reference/check)`. Enforce 128 MiB
address space and ten seconds, excluding compilation. Rebuild separately
using Clang and GCC with warnings as errors. For a diagnostic build use
`-O1 -g -Werror -fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer` and omit the address limit. These are feasibility
checks only. Comparing a combined verification process with one backend
would give a meaningless performance ratio.

## AC2 application acceptance tests, all planned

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

## Physical reference checks

**AC-T17 · Layered room.** Build `physical` through `make check`.
The room is 8 × 6 × 4, periodic in $x,y$, rigid below and matched
above. Use $h=1/8$ m, $\Delta t=1/5120$ s, density $(1,3,1,1)$,
speed $(320,160,320,320)$ in increasing $z$ and zero bulk damping.
This gives $\gamma/m=1/4$ at the top. At $(1,1,0)$ and $(5,1,0)$
set masks $+m$ and $-m$ respectively. Drive with `1 0 -1 0` repeated
from index zero. All physical cases start from rest.

The lateral integer weights by layer are 40, 10, 40, 32, lower
0, 15, 20, 32 and upper 20, 15, 40, 0 with $D=160,K=1$.
Check every new pressure by the separate face-flux formula. Require
zero pressure on planes $x=3,7$ and exact microphone numerators
`0 0 0 1536000 654336000 78538752000` over $160^n$ at $(1,1,3)$,
$n=1,\ldots,6$. A separate binary64 diagnostic reconstructs face
velocities in SI units from checked pressures. Require positive stored
energy at each of the six steps, positive cumulative absorption at
the end and absolute per-step M10 residual below $10^{-19}$ J.
This tolerance applies only to this small diagnostic. It does not
relax any pressure test or the application's exact ledger.

**AC-T18 · Open and slotted paths.** Use two 32 × 32 tiles repeated
16 × 16 on periodic axes. Each logical grid is 512 × 512. Use
$h=1/8$ m, $\Delta t=1/10240$ s, $\rho=5/4$, $c=320$ and $d=0$.
The source mask is $m$ along $y=0$ of each tile, zero elsewhere,
driven by one unit sample. Compare open with a rigid cut between
$y=1,2$ everywhere except $14\le x<18$. Use $D=16,K=1$.
The two successive axial transmissions each contribute $1/16$.
At step three pressure at $(16,2)$ is $1/256$ Pa in both cases.
At $(18,2)$ the open reading is $1/256$ and the screened reading
is zero. A lateral hop from the slit reaches the shadow at step four
with $1/4096$ Pa while $(0,2)$ remains silent behind the screen.
Use the equivalent receiver in the last copy. Check every representative
for eight steps. Require M11 with $b=1,W=8,k=2$ (2,560 Hz) to return
$(-530542336,715204064)/16^8$ open and $(-55070464,107537024)/16^8$
screened as real and imaginary Pa components. The unit pulse gives
$X_k=1$. This short-window response measures the first arrivals.

**AC-T19 · Flagship witness.** Run `make flagship` separately. T18
screened, with tile side 1,024, aperture $510\le x<514$ and the
same 16 × 16 repeats. The receiver at $(15874,15362)$ maps to
$(514,2)$. Require the same arrival checks and final $130249344/16^8$
Pa as T18. Test each of the 8,388,608 new representative pressures
against the direct flux stencil on the old levels. M08 covers all
copies. The independent comparison shares the state being checked.
Starting from rest, exact agreement step by step establishes the
entire sequence for these inputs. It cannot detect a common error in
the original scene or replace an independently constructed full-grid
control. No full-size conventional timing was taken.

For T17–19 require the [R08–14 budgets](specialists.md), all contexts
back at their initial live counts, successful close and exactly eight
export bytes per pressure. Use the same Linux 128 MiB address-space
limit as T02. Run `build/reference/physical` under `timeout 10` and
`build/reference/flagship` under `timeout 240`, individually after
compilation with `/usr/bin/time -f '%e s %M KiB'`. Limit diagnostic
stdout to 4 KiB per binary. Run the small cases with both compilers
and sanitizers as for T02. The large target is opt-in for routine
checks and required for handoff.

## AC-T27 · Parameter construction and response

Run `make -s -C reference experiment CFLAGS="-O2 -Werror"` from the
project root. This target is also included in `make check`. Use the
T17 context and process limits with `timeout 10 build/reference/experiment`.
The [capture](evidence/check.txt) must agree exactly on results and
counts. Check context bytes separately for the recorded ABI.

Use a full $8×4$ grid with an initially proposed $4×4$ period, four
steps, $h=1$ m, $\Delta t=1/2$ s, $c=1$ m/s, density three in row
one and one elsewhere in kg/m³. Use $d=1$ in row zero and zero
elsewhere. The lower face is pressure-release and the upper face
absorbing with $Z=1$. Other links are periodic except at the screen.
The pulse mask is $1/2$ in row zero. A second mask $1/4$ at
$x\bmod4=1$ on that row drives the repeating table $0,1,0,-1$
with phase one. Start from silence. Frames are compared at every
physical site. Take pressure readings at $(4,2)$ on steps 1–4.

1. Compare open, centered width two at pitch four and $j=1$, then
   width one at pitch two and $j=2$. At step three require the open
   reading to be nonzero, the screened reading zero and the moved
   reading equal to the open reading. Expect the screened arrival
   at step four. Each uses $D=40,K=5$.
2. Remove bulk and impedance loss and the repeating source in the slit
   job. Require exactly 1 J stored after the pulse with no losses.
   Remove the remaining source too. Require silence and zero energy.
3. At $W=4,b=1$ compare all three bins to direct even/odd quadratures.
   The second channel has zero DC and Nyquist and $X_1=2$. Verify
   undefined transfer there at the two unexcited bins. At 0.5 Hz
   require $H=9i/2560$, $R=(2115-600i)/21481$ and squared magnitude
   $225/21481$. Test a silent denominator and zero numerator separately.
   For $W=8,k=1$ the independent table $1,1,0,0,0,0,0,0$ gives
   $2+x-x^3$ for squared magnitude. Require a rational enclosure of
   $2+\sqrt{2}$ of width at most $10^{-6}$. Check a produced inverse,
   then change its second coefficient to zero and require rejection.
   Each ratio must use checked operands. Gather the actual second
   channel from the checkpoint window, preserving the phase shift.
4. Independently change $Z$ at $(5,3)$ to two, add mask $1/8$ on
   the repeating channel at $(0,0)$, or open the opposed pair across
   $(0,1)$ and $(0,2)$. Reject the original period for each. Rebuild
   at width eight and require full-grid equality with no savings.
   Also reject one unpaired link, a proposed fold after changing
   density at $(0,0)$ and an unstable $\Delta t=2$ s.
5. In every admitted run check both pressure layers and all four
   outward velocities at every site against [direct](../reference/first_order.c).
   Compute stored energy, signed work, both losses and residual
   independently at every step. Require exact zero residual and
   final cumulative equality. Copy the entire completed state at
   step two including the window prefix and continue against an
   uninterrupted oracle. Test pixel threshold inequalities with
   scale $1/256$ Pa and both clipping branches. Check one exact
   eight-byte export per representative per step and live-byte
   restoration. File parsing and external restore remain in T26.
6. Reject square periods three and six without changing phase.
   Starting from the original slit job and phase one, set period
   two then four. Each edit resets phase and regenerates the actual
   drive. Compare with the independently expanded tables in the
   full solver. At the selected fundamental require
   $(k,X,H)=(2,4,-9/5120)$ then $(1,2-2i,(-9+9i)/5120)$.
   Check zero input at DC in both jobs.
7. Enclose the recovered transfer and transmission components using
   the M11 interval calculation and compare with exact quadratures.
   At $W=8$ require the norm in check 3 to be too wide at 16 bits.
   For numerator and denominator both $1/1024$, require an unsafe
   lower denominator bound at 16 bits. A 16-bit limit must report
   unresolved in both cases. At 32 bits both pass. Also divide
   $1+x$ by itself to check a nonreal denominator. Independently
   bracket $\sqrt 2$ by $22619537/15994428$ and $54608393/38613965$,
   checking the signs by exact squaring. The norm interval must
   contain both endpoints shifted by two and its imaginary interval
   must contain zero.
8. In the slit job set the pulse sample to zero and use the repeat
   table $[0,A,0,-A]$ at phase one. Run $A=5$ and $A=1/3$ separately.
   Require the reduced common scale $K=1$ then $15$, always $D=40$.
   Feed $[A,0,-A,0]$ independently to R14. Compare all of check 5,
   the recorded input and the recovered half-Hz response against
   first-order quadratures. From the source at local $(1,0)$ only
   the path through $(1,1),(1,2)$ reaches $(0,2)$ by step four.
   Its gain is $(1/5)(3/8)(1/8)(1/4)=3/1280$.
   Thus $X=2A$, $Y=3iA/1280$ and $H=3i/2560$ in both jobs.

## AC-T28 · Exact pressure beyond signed 64-bit range

Run `make -s -C reference wide CFLAGS="-O2 -Werror"` or the complete
`make check` in `reference/`. Use the T17 context limits, compiler
checks and 128 MiB process ceiling, allowing 60 seconds for
`build/reference/wide`. Match the [capture](evidence/check.txt).

- Repeat both T18 scenes for 32 steps with the five ordered T20 probes.
  Use the canonical R12 path on every row, then reimport both layers
  for R11. Reject empty, malformed, noncanonical or oversized input
  and check both sides of the signed range at magnitude $2^{63}$.
- For each scene check every new and rescaled old pressure at all
  262,144 logical sites after each step. Independently update the full
  set of oriented east and north fluxes and pressures by M12. Check
  the five logical probes separately, including the last copy and
  duplicate. Require 24 screened numerators outside signed 64-bit
  range at step 16 and both signs outside range over each run.
- Require exactly $2^{128}$ as final scale. The screened shadow
  numerator at $(18,2)$ must be `769471158123576272247839629150904400`.
  Require full agreement with the open control's own independent
  oracle. Check emitted bytes against the sum of actual blob lengths,
  initial live bytes after releases and successful context close.
  `digits` counts decimal multiply-add passes, excluding signs and the
  zero fast path. `positive` and `negative` count wide numerators.

This is the pressure and probe portion of T20. Its energy, spectra,
movie, files, restart and application comparisons remain separate.

## Physical application matrix, all planned

Use ACP generator version 1, deterministic integer coordinates, exact
SI values above and the A05 canonical encoding. Ship these recipes,
the AC2 generators and small answers under the project MIT license.
Record input bytes and SHA-256 before measurements. Use identical
files, horizons and outputs across methods. Default to all steps for
probes, final checkpoint, report and no unlisted outputs. For any
2D screen of even tile side $p$ use centered aperture width four,
pitch $p$ and $j=1$ unless overridden. The sheet always lies at
local $y=0$. Use periodic faces except as specified.

| ID | Procedure and acceptance |
| --- | --- |
| AC-T20 | **Barrier** repeats the T18 screened tile 16 × 16. Run 32 steps. Probe $(16,2),(18,2),(498,482),(0,2),(18,2)$ in that order. Use pulse excitation. Request energy, M11 bins 0 through 16 for each probe over steps 1–32, and a movie of the first tile every two steps including zero, 12 fps, 1/128 Pa per level. Check both open and screened jobs against independent full fields, the first arrivals and all exact files. |
| AC-T21 | **Room** repeats T17 twice in $x,y$ and once in $z$, for 16 steps. Request energy, probes $(1,1,3),(5,1,3),(3,1,3),(9,7,3)$, bins 0–8 for steps 1–16 and a final full box. Check phases across four periods, nodal planes, the sign change, translated traces, fourfold energy scaling and the six T17 readings. Separately change the top to rigid then zero pressure, add bulk damping $d_i=m_i/\Delta t$ to layer one and check exact conservation or loss after replacing the drive by a single pulse. |
| AC-T22 | **Three-dimensional screen.** Use tile 16 × 16 × 8 repeated 2 × 2 × 1, T18 medium and pulse. Change density to $5/2$ and speed to 160 for $z\ge4$. At $j=1$ use a 4 × 2 centered aperture with pitch 16 × 8 and rigid outer $z$ faces. At local $y=0$ set the pulse mask to the site's own $m_i$ across both materials, zero elsewhere. Run 16 steps, probe $(8,2,3),(10,2,3),(8,2,5)$, save full box at 16 and $z=3$ slices of the logical field every step with T20 movie settings. Check the lit and shadow samples, lateral and vertical propagation, exact full state and open control. |
| AC-T23 | **Interactive and analysis.** Replay the product transcript starting with T20, compare each output with a fresh job and include a second run at the original frequency. Test a missing bin excitation, a silent open probe, nonzero phase, separate and simultaneous emitters, a zero aperture and a single emitter. Move the screen to $j=3$ and require source-side labels for the T20 probes. Reject overlarge aperture, invalid pitch and out-of-range plane without altering the job. Decode APNG independently to check pixels, order, axes, timing, clipping and checksums. |
| AC-T24 | **Broken equivalence.** Keep 512², eight steps and T18 physics. Generate full inputs with motif side 32, 64, 128, 256 and 512 by varying the spacing between identical slits and sheets. Test each certified period, then independently change one opposed pair of faces, one material site, one source delayed to step seven or one absorbing face on a cut. For the isolated changes reject the original subperiod where it exists, reject every false proposed smaller period, then recover at full period and compare all cells. Check both $x$ and $y$ seams. |
| AC-T25 | **Flagship and capacity.** Use the ladder and controls below. Require a validated Mesh completion at 16,384² with the exact T19 geometry, all eight steps, the requested signals, frames, response and restart. Preserve the separate dense outcome. |
| AC-T26 | **Restart and failure.** Repeat the applicable restart, failure and delivery checks of T13–15 for ACP using T20–22. Cross backends before and after a pulse, at a source wrap, mid-window, before and after a movie frame, and at the final step. Check prefix plus suffix and final movie against uninterrupted output. Verify positive impedance, stable step, valid dimensions, source lengths, phase, apertures, job and checkpoint caps, invalid direction pairs, missing records, expansion bounds, partial strip failure, analysis cancellation and recovery. |

T23 uses the T20 pulse followed by the transcript's two square drives.
Repeat period eight after period sixteen and require the original period
eight response. For the single-emitter counterexample use a 2 × 2 array
of the same tile with the first two T20 probes and one source at
$(0,0,0)$. Require the rejected period and an explicit successful full
period rerun. For the silent open control use a zero mask. For zero
input spectrum select DC of the periodic square drive. For separate and
combined emitters use the T21 room, enabling either or both point masks.
Check linear superposition of pressure and shift phase by one table
entry. Keep all other parameters fixed.

For T21 changes run a rigid lossless control, a pressure-release control
and a damped rigid room as separate pulse jobs. Require zero energy
residual in all, positive loss where excited and no unforced gain.
For T24 keep the T18 logical microphone $(498,482)$ and request
the final checkpoint. Place a single modified record in the first
tile only. Cut one previously open link at $(2,4)$ towards $+x$,
double density at $(2,4)$, add the extra delayed unit injection
at $(2,4)$ with mask $m_i$, or change the exposed side at $(0,1)$
towards $+y$ from rigid to matched, in separate jobs. For the largest
motif also try the 256² hint. Reject an invalid candidate even when
the requested microphone is unaffected. For
T20–24 and T26 use an independent dense staggered first-order
implementation of M07. Compare every site and owned face when tracked,
including the state before serialization, at every completed step in
a separate correctness run. Check exact rational samples and energy,
all ordinals, prefix and restart, and all polynomial components against
independent direct window sums. Validate the denominator branch and
the bounds of numerical readouts with higher precision enclosures.
An unresolved required readout leaves the check inconclusive.
Use byte equality for canonical data and independently decode media.
The film and the spectra must describe the same tested run.

### T25 · Fixed physics under a common budget

Hold the 1,024² tile, pulse, aperture, spacing and eight steps fixed.
Try square repeat counts 1, 2, 4, 8, 16 and 32 in order **on both**
full and Mesh. Attempt every point independently. Probe $(512,2)$,
$(514,2)$, $(0,2)$, $(N_x-1,N_y-1)$ and the last copy of $(514,2)$.
Request M11 bins 0 through 4 over steps 1–8 for each, two 16 × 8
snapshots starting at $(504,0)$ at steps four and eight and the final
pressure-only checkpoint. Use bounded row streaming. No energy or movie
on this ladder. Use 512 MiB process address space, 300 s wall time,
256 MiB total file output and Mesh limits 256 MiB live, $10^{12}$ work
and 128 MiB API emission per fresh worker. The cumulative exports alone
use 64 MiB on the fixed-width R12 route. Use the same limits on input
checkpoint bytes. These are separate from the reference limits.

At feasible sizes require full-grid agreement as above. At larger sizes
independently compute the entire representative physical history and
restart using a native first-order solver and M08. Cross-check each
probe and snapshot on logical coordinates by gathering its complete
eight-step backward dependency region, including wrapped faces, from
the original geometry. Check every exported value. Test all representative
faces and decoding across seams. Record exactly which checks ran. A
preflight refusal needs a bound for the **chosen algorithm**, with its
actual widths and live arrays. Allow the baseline to recycle history.
Record the largest successful logical cell count and unattempted ranges
per method. A successful top rung leaves the limit unreached. Never use
an unrun point for timing.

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
for quick and T25, set 512 MiB process address space, 120 s elapsed and 64 MiB
file output per worker. Quick uses the T09 limits. Include all repetitions in that worker's limits.
Unless T25 specifies otherwise, set Mesh context limits to half the worker memory, $10^{12}$ work units
and 64 MiB API emission. Enforce with address limits, supervisor timeout,
application output accounting and Mesh budgets. Record Linux `wait4`
worker `ru_maxrss` in KiB converted to bytes. Workers spawn no children
and use no accelerator. The supervisor and offline result checking are
outside the measurement.

- **Required cold** comparisons are quick, representative, channel and
  the full input and output variant, plus T20 (open and screened), T21
  (original repeated drive) and T22 (screened), against the full grid. Protect
  complete elapsed time. Measure with a monotonic clock from input read
  through validation, construction, execution, required data and restart
  writes, close and cleanup. Record phase durations separately.
- **Required prepared** comparisons repeat representative, channel,
  T20 screened and T21 original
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
- T11–12 and T24–25 scaling and capacity are separate diagnostics with one run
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
  the update ratio at step zero. For AC-C04 use M12 with three
  signed 64-bit buffers. Record actual widths and bytes separately.

## Evidence format

Write UTF-8 JSON Lines schema `acoustics/1`. Each row has string `kind`
and `run_id` and the schema string. Use integers for counts, bytes and
ns, finite numbers for ratios and explicit null with a reason for
unavailable fields. Keep signed pressure numerators as decimal strings. Record profile,
  generator, source schedule, active axes, origin, periods, powers of
  the scale, row count, cache and scratch high water, rejected hints,
  logical and stored sites, emitted rows, exact output checks and files.
  Keep the reference binary captures distinct from these future records.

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
