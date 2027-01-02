# Verification and comparison protocol

[Product](product.md) · [Model](mathematics.md) · [Routes](specialists.md) · [Record](record.md)

## Specification acceptance

ST-T01–09 and ST-T21–22 must pass before handoff. Use one low-priority core on 64-bit
Linux, installed static Mesh 1.0.0 Release with built-ins, v1 default exact
policy except T09's interval case. Default limits except $10^{17}$
work, 128 MiB context live, 16 MiB emission and $2^{20}$ coefficient
bits. Do not treat work charges as instruction counts. No inherited
handles. Every fixture is deterministic. No external data or seed.

**ST-T01.** In a clean copy run the [Lean commands](../README.md).
Pin Lean 4.36.0 and its Lake 5.0.0-src+611c117 with bundled Std (Apache-2.0). Compare every
named theorem to `Audit.lean` and [the output](evidence/axioms.txt).
No placeholders, custom axioms or native evaluation shortcuts. Allow
only `propext`, `Quot.sound` and `Classical.choice` as foundations.
Check the [proof index](proofs.md) against inputs and algorithm premises.

**ST-T02.** Run [the bridge](../reference/bridge.c) as described in the
README. Regenerate the exact certificate every clean build. The Python
preparation constructs all M11 members using fractions, performs sparse
ordered elimination, checks positive pivots and validates the solution
again by member force scatter. It emits only the reciprocal flexibility
to the compiled program, with a separate check file containing the
solutions derived by verifying the updated balance identity. The
expected file is never a solver input. Compare every R11 output with
the exact canonical fraction, test strict decrease and check all
coordinates against the separately assembled binary64 band solution
after each edit. Require absolute differences at most $10^{-10}$ mm
for this unit load and these geometries. Exact fraction verification
is separate and has no tolerance.

C uses the uncondensed lower band in station order, overwrites a new
copy per change, factors each revised system and solves all coordinates.
Width seven covers any adjacent stations. Count both triangular passes
and the diagonal. Check the strict nonzero floor before fill. Bind the
14-operation model to `denominator_at` and the degree-one branch of
`observation_at` in `src/specialists/simulation/s27_response.c` at
the recorded Mesh revision. Inspect the response type and input width.
Count one addition or subtraction per weight, one rational division
and one addition. This is source-derived from the path executed, not
a processor counter. Any change in this path requires a recount. Compare
M12's integer inequality before division. Less than 601×, a different
load, skipped setting, hidden approximate answer or changed physical
model blocks G4. Keep the [flagship capture](evidence/flagship.txt).

**ST-T03–09.** Run the [small harness](../reference/corrections.c).
Preserve [the complete output](evidence/check.txt). Require exact Q
matches except the documented interval and independent floating checks.

| ID | Reference, controls and failure criteria |
| --- | --- |
| ST-T03 | M11 guided case. R02–05 check the base, both unit directions and a changed load through one factor. Compare all solution and residual coordinates, including reversal of elimination order. |
| ST-T04 | R06. Check both reduced entries and recover the interface and both interiors before reinforcement, after it, after removal and after restoration. Both left bars gone must yield a guarantee refusal. The mechanism follows from common rigid translation. |
| ST-T05 | R07, R10–12. Check both switch vectors, end displacements 4 and 8/5 and the complete switch-weight derivatives including end values 4 and −1/25. The coupled case cannot be obtained by adding these derivatives. |
| ST-T06 | R08, R09 and R13. Both left bars reinforced. Expect $z=(4/3,4/3)$, $x'=(4/3,1/3,1/3)$ from R08 and reassembly, and correction applied to the base equal to $(0,4,4)$. Both removed must fail. |
| ST-T07 | [Mechanics](../reference/mechanics.c). Generate rotated 2D and 3D bar joints from orthogonal directions. Check displacements, stress-derived reactions, cantilever tip and uniform load, two-element frame end forces and spatial bending and twist. Unit $EI=L=1$ and tip force 6 give displacement 2 and rotation 3. Uniform load 12 gives 3/2 and 2. Require the rotated frame and all seven sensitivity cases below. |
| ST-T08 | M04–09 [studies](../reference/studies.c), [campaign](../reference/campaign.c) and edits in mechanics. Eight states with six local hits, lost supports, recovery, prescribed motion, cross-link, nested levels and alternative rankings. In four bars test every member at changes −2, +1, +4 and each of three force positions. Compare every R11 vector with 3 × 3 determinants and check the ordered envelope and one gravity update. Verify both extrema with all ties, cost and mass screens and ineligible cases. |
| ST-T09 | Refuse a three-entry import under two terms and recover with one. Distinguish a singular family from a denominator of 1/1024. Enclose the displacement of two equal orthogonal bars with length $\sqrt2$ and $E=A=1$, requiring both squared endpoint checks and width below $10^{-6}$. Use both signed directions from M10 to assemble stiffness and recover negative stresses under load (1, −2). Check both force enclosures to the same width. Require live bytes restored and both contexts closed. |

T07 uses a unit spatial frame with $E=2,\nu=0,A=3/2,I_y=1,I_z=1/2,J=5$.
Clamp the origin. Use local basis rows $(1,2,2),(2,1,-2),(-2,2,-1)$
divided by three. The other end is one local x unit away with reference
vector along local y. Apply local forces $(3,6,-12)$ and moments
$(10,0,2)$ rotated into global coordinates. Expect global translation
$(11,1,-2)/3$ and rotation $(-2,17,-7)/3$. Check the two midspan
deflections $7/8,-5/8$, fibre stresses $-2,6$ at $(1,1),(-1,-1)$,
zero total force and moment and twice the energy 75. Use M02 with
$\sigma=1,-1$ for the two planes. For physical tip displacement $a$,
rotation $b$, force $f$, moment $m$ and $k=EI/L^3$ the inverse rows
are $12kLa=4Lf+6\sigma m$ and $2kL^2 b=\sigma Lf+2m$.

The [T07 sensitivity check](../reference/sensitivity.c) uses a second
spatial member along x, length 2, global y as reference, $\nu=0$.
Prescribe the origin at translation $(1,0,0)$ and zero rotation. Use
$(E,A,I_y,I_z,J,\rho,\lambda)=(12,2,2,4,4,1,1)$, acceleration
$(0,-3\cdot10^6,0)$, tip force $(24,78,-36)$ and moment $(24,-24,-50)$.
These normalized test units isolate gravity and support terms.
The free field in local $(u,\theta_x,v,\theta_z,w,-\theta_y)$ order
is $(3,2,2,1,-2,-1)$. Vary each parameter by +1 independently.
Read $u,u,w,v,\theta_x,v,v$ respectively. Require exact direct and
adjoint derivatives $-1/6,-1,1,-1/2,-1/2,-1/4,2$. Compare all
coordinates of each solve against the physical cantilever law. Solve
each finite alternative independently and check the M08 increment
identity. Only density and load scaling give the tangent exactly.

In T08 fork the eight-state [edit trace](../reference/mechanics.c)
at the cached $(6,2)$ split with field $(8/5,2/5,4/5)$. Add the M11
link of stiffness 2 by spring scatter with unchanged local keys.
Require the old field's signed residual $(0,-4/5,4/5)$, retirement of
both entries, zero hits and a new R03–05 solve. Check all three
exports against independent force cuts and $(14/9,4/9,2/3)$. Remove
the link and require a cold split rebuild and the former field.
The fork contributes no hits to the main trace.

In T08 the nested test has two parent springs of stiffness 2. Each
connects to two series pairs with fixed-end stiffness changed from 2 to
6 on first one and then two leaves. All other stiffnesses are 2. A load
of 4 produces end responses 2, 36/19 and 20/11. Twice the improvement
of the first exceeds the second. The second gives the largest absolute
improvement. Use one mass unit per changed leaf. Assign costs 3 and 2 respectively.
The double edit wins per cost. A mass cap of 1 leaves only the first
improvement. Adding cost cap 2 leaves none. Include an unstable candidate
and zero denominators. In the separate four-bar campaign index removals
as three times the member index plus load index. Maximum end translation
4 occurs at 0, 1, 3, 6, 8, 9 and minimum 0 at 4, 11.

**ST-T21.** Run [the connected cases](../reference/pipeline.c) with
the same exact policy. Compare with [the capture](evidence/pipeline.txt).
Follow M13. Check both the constructed axes and free rank, including
lifting the unsupported mode after pivoting. The port case must solve for the directions, build the
reduced family from the actual result, then check the three independent
physical equilibrium equations for each of 4,096 fields. The coupled case
must use the new load and a non-diagonal correction, compare the two
public routes with fresh assembly and match every cantilever coordinate.
The enclosure case must certify the radius, enclose the independent R05 solution
and refuse the singular pivot, invalid contraction and ambiguous decision.
A substituted answer, missing check or stale input fails the test.

**ST-T22.** Run the [connected study](../reference/decision.c) and
compare its [capture](evidence/decisions.txt). Use the [M14 derivation
and controls](decisions.md) for all nine orders, changed loads,
material calculations and revision checks. The saved study must restore
from physical inputs. Require rejection of stale or neutral proposals.
At revision 7 tighten the ceilings and reject A. Exercise the M14 key
changes and reject stale studies before scoring and stale orders before
application. With ceilings $(0,2)$ and D cost 3, raw compliance selects
L at gain $9/2$. Change only gravity weight from 1 to 0. Reject the
old study and order, rebuild, and check the zero-gain tie L,N against
the new cut solutions. Verify unchanged state, output sentinel and
charged work on rejection and success after a cursor-only save.
Check separate named commits of B (tied with A, $\nu=1/4$), W
(negative gain) and N (zero gain in raw mode) against the M14 cut
solutions. Reject X, I, U, H, K and N in the original mass order.
Reject stale named B after a selection change and L after the load
change, both still at revision 7. Count all 60 solves in M14.

Bound fixed C executions after compilation. Reserve 192 MiB address
space per worker, 16 MiB generated certificate files, 8 KiB stdout
and 30 s small or 150 s flagship wall time on the verification host.
Run generation separately under the same address and file allowance
with a 60 s target. Shell example from a standalone project root

```sh
make -s -C reference small large pipeline decisions CFLAGS="-O2 -Werror"
(ulimit -v 196608; /usr/bin/time -f '%e %M' timeout 30 build/reference/check)
(ulimit -v 196608; /usr/bin/time -f '%e %M' timeout 30 build/reference/pipeline)
(ulimit -v 196608; /usr/bin/time -f '%e %M' timeout 30 build/reference/decisions)
(ulimit -v 196608; /usr/bin/time -f '%e %M' timeout 150 build/reference/bridge build/reference/expected.txt)
make -s -C reference all CC=clang-21 OUT=../build/clang CFLAGS="-O2 -Werror"
ASAN_OPTIONS=detect_leaks=0 make -s -C reference all OUT=../build/san CFLAGS="-O1 -g -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer"
```

Compare the compiler and sanitizer captures byte for byte under the
same ABI. No address limit under sanitizers. Run leak instrumentation
on a compatible host separately. Shorten the test only for a diagnostic
and retain failures. Never infer paired performance from this harness.

## Application verification after assignment

The obligations below are frozen now. The full application does not
exist yet. T10–20 test delivery of the same equations and operations
with real files, APIs, sessions and measured work. No mathematical or
reference obligation from T01–09 or T21–22 is replaced by these trials.

Use generator `structures/1` with the M11 models. Fixed cases have no
random seed. Publish original files, scripts and independent answers,
license and SHA-256 of all bytes before trials. Unless stated use the
M01 unit convention, no gravity in point cases, M07 station defaults
and a fresh output root for every worker. Default limits per worker
are 1 GiB address space, 300 s, 128 MiB files, one thread, 256 MiB
context live, 64 MiB emission and $10^{18}$ charged work. Record and
enforce host and output limits for every backend.

| ID | Required workload and decision |
| --- | --- |
| ST-T10 | Offline quick comparison. Guided case, three load positions and the 36 T08 edits as independent scenarios, with full recovery and reaction tables. Display numerical differences and measured resources. Limit to 192 MiB address space, 30 s, 16 MiB output, 64 MiB context live. |
| ST-T11 | Product transcript on Bridge512. Use M11 geometry. Reproduce T02 on the application route and the same exact stiffness family. Verify every displacement by the exact certificate and the full-field solution at both endpoints, codes 1, 1024, 2047, 2048 and 4094. Trace the actual probe arithmetic. Enforce C01 independently of timing. |
| ST-T12 | Repeat T03–08 from model files and typed inputs. Load the angled joints, planar and spatial frames, shear, end moment, distributed force, gravity changes and nonzero support motion. Reverse an element with correct local-axis remap. Check ordered station and fibre results. Change supports and repeat the T08 link insertion and removal with unchanged local keys. Require no stale reuse. |
| ST-T13 | Irrational geometry T09, invalid lengths, negative E, duplicate IDs, free rigid motions, zero and near-zero pivots, a singular local reduction, invalid rotations and cancellation. Test exact ties and overlapping interval winners, comparing with independent refined bounds. |
| ST-T14 | Perform remove-each, reinforce-each and material-each on all 2,561 members under all three cases below. Require 7,683 alternatives and 23,049 terminal rows, including every mechanism. Check all outputs, statuses, individual winners, rankings by mass and cost, full fields for the first/last and every winning candidate, and reconstructed maxima. |
| ST-T15 | Test independent and sequential paired changes to adjacent and distant members. Repeat T08 twice without restarting. Check overlapping edits, restore, invalid last line rollback, new DOFs, affected ancestors, repeated loads, and fresh full assembly after every small change. Require actual hits and rebuilds. |
| ST-T16 | Moving load. Add a downward 1 kN load to each top node in order in the gravity case on 16 and 128 panels. Save all probe values and signed envelope extrema, with first and all tied cases. Verify all SVG IDs, differences, units, deformations, fixed scale, ordered manifest and numeric correspondence. |
| ST-T17 | Scale and capacity protocol below, including width, rank and full-output challenges. |
| ST-T18 | Paired comparison protocol below. Keep complete attempts including failures. |
| ST-T19 | Lifecycle. Save before and after edits and after a study, resume on every backend pair, repeat a ranking and compare with uninterrupted replay. Repeat T22 at unchanged model revision. Include an eligible nonwinning ID `best` and verify `accept id best` versus `accept best` and their typed API equivalents. Check the A03 observation revision through a change and reversal, reject stale ranking and both named and automatic stale acceptance. Inject cancellation and output failure. Check exact and one-past limits, no partial commit, prefix reporting, fresh solves, cleanup and repeated independent sessions. |
| ST-T20 | A05 checkout, standalone installed and separate consumer. Require strict warnings, static and shared linkage, GNU Make and CMake, supported platforms, user-supplied model, malformed input then recovery, repeated release, ASan, UBSan and available leak checking. No private symbols or parent tree dependencies. |

**Load definitions.** In addition to `port` at station $p/2$, define
`deck` as 1 kN down at every bottom joint except supports and `gravity`
as the same deck loading plus gravity $(0,-9810,0)$. Retain every
external force under each candidate. Use area and inertia doubling,
elastic-modulus multiplier 5/4, and removal as specified by A03.
At application scale all candidates must produce checked outcomes or
an explicit failure. An unresolved required candidate blocks completion.

**Retention.** Apply A03–04 throughout T11, T14 and T17. Store every
requested answer once. T11 retains the product transcript's full solves,
the probe sweep and study summaries. T14 retains all summary rows and
rankings. Stream independently requested verification fields for endpoint,
sample and winning cases through the checker one at a time. Account for
their generation, peak and check time separately. Do not use this path to
omit required paired outputs, including T17's full-output run. Include
all retained files under the worker cap.

**Validation.** Compare every exact mathematical value, sign, unit, ID,
order, status and tie. For non-rational cases require certified M10
intervals containing the independently verified answer or intersections
with tighter independent certified enclosures. Require each width and
the maximum possible difference between enclosures at most
$10^{-9}+10^{-9}\max(1,|x_{\rm ref}|)$ in M01 units, using the smaller
absolute reference endpoint or zero for a sign-spanning interval.
Require positive pivot certificates for successful solves, zero in
residual enclosures, free residual and global force and moment imbalance
below the same tolerance scaled to the total absolute contributing
loads or moments. Resolve every decision or return unresolved. Check
exact equilibrium, symmetry, work balance and action/reaction on small
models and verify each large field by independent element scatter.
At larger scales require an independent method at the tested size,
including exact substitution or rigorous enclosures. A sample of full
exports cannot substitute for validating all requested outputs.

## ST-T17 · Limits and capacity

Use panel counts 16, 32, 64, 128, 256, 512, 1024, 2048, 4096 with the
same support spacing. At each size solve `port`, run the 4,096-point
sweep on the supported centre vertical and recover the complete field
at both endpoints. Include one independent full-output run with every
field at 16 and demand a preflight or observed file refusal at 4096
under the same cap. For fixed 128 panels change 1, 2, 4, 8, 16, 32,
64 upper chord members in declaration order simultaneously, increasing
E by 1/4 of itself. Compare single and nested partitions with leaf
widths of 1, 2, 4, 8 and 16 panels. Repartition after linking private
nodes across regions. Report widths, actual rank, storage, time and
which work survived. A narrow probe result cannot satisfy full output.

Use identical ordered attempts for both paths. Record every result,
refusal and stage including unattempted points. Justify preflight by
the actual chosen method and declared output bytes. No imputed failure
for a dense allocation that the conventional method can avoid. Report
C03 as largest validated panels under the budget for each route and
their ratio only with two positive results. If all points fit state
that the limit was not reached. C04 counts actual hits and rebuilds
at each level with retained memory, excluding verification reads.

## ST-T18 · Matched performance

Use one physical core on an otherwise idle Linux host. Record hardware,
affinity, OS, library, CPU policy and clock resolution. Use identical
Release optimization, thread budgets, input bytes, numerical quality,
requested outputs and limits. Require no fast-math. The practical
baseline is independent sparse FEM with deterministic minimum-degree
ordering (tie by original ID), symbolic reuse, cached factors across
loads, ordinary compatible numerical updates and batched probes where
available. Permit the conventional worker to select ordinary banded
storage for the bridge. Record version, configuration and actual decisions
before timing. Do not require it to form an inverse, allocate a dense
matrix or recompute available identical work. M12's explicit sparse
substitution count and a diagnostic clone of Mesh's scalar representation
are separate from this practical comparison.

Required cold pairs are T10, T11's port solve and sweep with endpoint
recovery, T12's two-element frame and T16 at 16 panels. Also require a
T14 study pair at 16 panels with all three cases and summary rows. For
prepared pairs run the T11 sweep and T16 at 128 panels for 2 and 8
repetitions with reset to the original state each time. Repeat T11
at 512 panels. Keep compatible data only. Do not cache final answers.
Test T14 separately at 512 under identical limits. Report both results
with no timing ratio for unmatched completions. Limit pair qualification
to the specified shared workloads. Do not drop a required cold or
prepared pair after seeing the results.

Time cold end to end including parse, validation, preparation, import,
planning, execution, requested output, flush and cleanup. For prepared
runs also measure reset through last required write. Include all
rebuilds, projection and host recovery. Report crossover at 1, 2 and
8 repetitions or undetermined. No verified result file may be used as
an input. Exclude common fixture generation and separate verification
from worker timing. Use monotonic nanoseconds. Record timer overhead,
component timings, direct total, and process peak via Linux `wait4`
`ru_maxrss` in KiB times 1,024 with fresh childless workers and common
OS cache policy. Use fresh contexts and report live and peak bytes
independently. Never infer a phase peak by subtraction.

Use one warmup per method and 12 matched pairs per workload, alternating
leader, separate workers. Preserve raw data. Repeat only documented
external interruptions. Report the median and third and tenth ordered
Mesh/conventional ratios as an approximately 96% interval per comparison
under independent continuous sampling. Record insufficient resolution,
dependence or missing observations as inconclusive. For each required
cold and prepared workload the upper endpoint for total elapsed must
be at most one. Prepared phase elapsed must also pass, with a lower
endpoint of at least one for completed repetitions per prepared second.
An interval strictly on the wrong side fails. A crossing is inconclusive.
All gates must pass individually without rounding for application
acceptance. No loss may be excused by C01. For a strict measured saving
require the lower conventional/Mesh endpoint above one for the stated
resource with positive denominators.

## Evidence schema

Write UTF-8 JSON Lines, schema `structures/1`. Each record includes
string `kind` and `run_id`. Use integers for counts, bytes and ns,
decimal strings for wide integers, reduced rational strings for exact
values, endpoint pairs for bounds and null with a reason if unavailable.

| Kind | Required fields |
| --- | --- |
| run | Immutable revision, input and script digests, invocation, build versions, hardware, timer, route settings, policy, budgets and cache state |
| observation | Job, pair, position, trial, backend requested and used, stage, data and output IDs, terminal status, dimensions, rank, widths, fill, hit and rebuild counts, scalar work by class, bit widths, elapsed ns, process peak, context counters, disk and output bytes |
| validation | Linked answer and reference IDs, test, units, status, mismatch coordinate, tolerances, residuals, exclusions and rationale |
| comparison | Ordered source IDs, denominator, numerator, scope, statistic, uncertainty bounds, decision and limitations |

Retain raw data and a SHA-256 manifest. Generate the readable report
from the raw records. Lead with largest validated workloads. Separate
derived arithmetic, observed storage, measured execution and projected
targets. Record independent reproduction before promoting any claim.
