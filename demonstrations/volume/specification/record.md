# G1 evidence and assignment record

[Project home](../README.md) · [Product](product.md) · [Verification](verification.md)

**Stage** — Mesh Volume, G1. The [operation inventory](operations.md)
and [proof index](proofs.md) cover the mathematical completeness revision.
GR1 adds the exact VOL1 energy path. The application is unassigned.
The user task is to evolve a field, inspect and export scientific
observations and compare equivalent backends under a fixed budget.

## Identity and reproduction

- G0 mathematical completeness contract and Mesh source baseline are
  at `901a2f9951897fe2abc451be94e1ccdb9ab973e4` in Liam-Sango/Mesh.
  The previous preservation baseline was
  `45edc52466cd9f0dda48f5cdee3761c3a3bee8f4`.
  Framework path is `demonstrations/framework/`.
  Mesh 1.0.0, built-ins enabled, static linkage, default v1 accounting.
  The Mesh sources and public headers are unchanged from the original
  baseline `fc0cb60b1a50a555cc7a933b219fdd502a6a93ee`.
- The capacity and energy revision
  `da4dbfa414ba8c299745fdc4e2a17cf24ca9567b` has E09–E11.
  Prior G1 revision `2152bd56072dc0db5a237ffb0950015185bab5f7`
  has review evidence E06–E08. The original G1 revision is `ab7cd5010459599629f4e4d01b7f89cd1009061b`.
  Its independent decision and E01–E05 apply to the original snapshot only.
  Use the delivering Git revision and its `demonstrations/volume` tree
  for this revision. Record the exact snapshot before authorization.
- [Reproduction steps](../README.md) run from the project root. The
  initial evidence is Linux x86-64, Intel Core i7-1165G7, serial, GCC
  15.2.0 and Clang 21.1.8, C11, `-O2 -Werror` in addition to the
  reference Makefile warning flags. The installed Mesh library in this
  capture is a Debug build. The generated fixtures use no external data.
- Files under `evidence/` are small checked snapshots. Digests are SHA-256.
  Regenerate the outputs and compare, investigating any difference before
  replacing them. Accounting can vary by ABI or Mesh revision. The check
  counts, mathematical answers and success statuses remain mandatory.

## Mathematical checks

All names below are in namespace `Volume`. Each row points to the
defining module and dependencies. T01 reports only the foundational
axioms listed in [verification](verification.md). C descriptor layout,
finite precision, resource admission and elapsed time are outside Lean.

| Claim | Declarations and assumptions | Correspondence and evidence |
| --- | --- | --- |
| M01 | [Field](../formal/Volume/Field.lean) defines `Term`, `outer` and `decode` on supplied factors. The [Contract](../formal/Volume/Contract.lean) module proves `entry` for the packed coefficient order. | R01, T02–T03 compare independent indexing. No dense decomposition theorem. |
| M02 | [Rows](../formal/Volume/Rows.lean) proves `stencil_value` for signed offsets with both boundary mappings. [Field](../formal/Volume/Field.lean) uses dot linearity in `dense_add`, `dense_outer` and `observation`. | R02–R03. T02 aliasing, T03 signed derivative orientation. |
| M03 | [Field](../formal/Volume/Field.lean) proves `step_correct`, `pipeline` and `rank_bound` for finite sequences. [Projection](../formal/Volume/Projection.lean) proves `resume`. [Bounds](../formal/Volume/Bounds.lean) proves `maximum_principle` for substochastic rows. [Example](../formal/Volume/Example.lean) discharges `heat_smooth`, `diffusion`, `pulse_valid`, `pulse_periodic` and `pulse_zero`. | R03–R04, T02–T04. Exact discrete claims only. Replay I/O is T11. |
| M03, periodic case | [Conservation](../formal/Volume/Conservation.lean) proves `next_sum`, `prev_sum`, `heat_total`, `periodic_step` and `periodic_total` for positive axis lengths. | R03–R05. T04 checks the total after both steps. No conservation assumption for zero exterior. |
| M04 | [Field](../formal/Volume/Field.lean) proves `readout`, `depth` and `tile`. [Projection](../formal/Volume/Projection.lean) proves `project_correct`, `projected_tile`, `project_terms` and `total` using ordered coordinates. | R05–R09. T02–T04 cover full small grids and selected large windows. T19 adds `line_integral`, `box_integral`, `trilinear` and `resample` from [Physical](../formal/Volume/Physical.lean) with host R12–15. |
| M05 | [Field](../formal/Volume/Field.lean) proves `branches` for finite sums of readouts. | R04 and R05–R09. T03 checks separate derivative components at unit spacing. T19 checks `gradient_second` and `laplacian` on unequal spacings from [Physical](../formal/Volume/Physical.lean). |
| M06 | [Accuracy](../formal/Volume/Accuracy.lean) proves `history_error`, `enclosed`, `reciprocal_covers` and `width_error` under explicit primitive bounds. | Mesh enclosure contract, T04 containment and T19 signed propagation. T16 covers application arithmetic. |
| M07 | [Bounds](../formal/Volume/Bounds.lean) proves `coefficients`, `banks`, `dense_slots`, `schedule` and `payload_example`. [Projection](../formal/Volume/Projection.lean) proves `axis_bound`, `pass_bound`, `filter_publication` and `projection_publication`. | Scalar slots and tap counts under the stated schedules. Allocation overlap is source-reviewed. Actual context use is measured separately. |
| M04, M07 | [Bounds](../formal/Volume/Bounds.lean) proves `full_output` via `tile`, including length. [Example](../formal/Volume/Example.lean) proves `diagonal_not_one` on a 2 × 2 × 1 field. The general column argument is in M07. | T05 tests R01 refusal and R08–R09 recovery with a fresh context. T17 must check the job limit and successful and refused full exports. |

[Thermal](../formal/Volume/Thermal.lean) extends M04 and M07.
`box_energy` uses `total` and distributivity to equate R10 with the
sum of cell energies. `periodic_energy` applies `periodic_total` to
unchanged geometry and capacity. `material_example` checks the T04
material conversions. `larger_payloads` checks the equal-width counts
for 4096³ and 8192³. Numerical scaling in C is checked separately.

[Cost](../formal/Volume/Cost.lean) proves `cubic_comparison`,
`capacity_counts`, `tile_arithmetic` and `capacity_arithmetic`. See
[O01–O12](operations.md) for all declarations, adverse cases and
the full comparison, including the costs of explicit observations.

The imported helper theorems and all acceptance declarations are
enumerated in the [axiom audit](../formal/Audit.lean). The [route
table](specialists.md) gives the input, operation and output for each
observed pin. No graph-plan or full-application reuse claim is made.

## Evidence

E01 and E02 digests refer to the original snapshots, retained as the
first 47 lines of the current audit and first six lines of the C log.
E06 and E07 use the first 49 and eight lines respectively.
E09 and E10 use the first 53 and eleven lines respectively.
E06–E14 use the same Linux host and compilers,
with the installed static Release Mesh build. The Lean toolchain is
4.36.0 with bundled Std (Apache-2.0), no third-party packages.

| ID | Verification | Result |
| --- | --- | --- |
| E01 | T01, Lean 4.36.0, clean `lake build` and `lake env lean Audit.lean` | Passed. [47 declarations](evidence/axioms.txt), digest `1799c0921aa64dd125f62275d6b0635c9c83646ee0aaa310f075104ac51ce4c6`. |
| E02 | T02–T05, `make -C reference check`, GCC and Clang, installed headers and static library | Passed. [Five fixtures](evidence/check.txt), 1,548 exact comparisons, 222 enclosure comparisons and isolated output refusal. Digest `682be071b8d7d275834c249926b9307c4cb5386462377b9481feccd2d24e1140`. |
| E03 | T02–T05, [bounded repeat](../README.md), GCC, one worker | Passed under 128 MiB address-space cap and 10 s timeout. One indicative process run took 0.20 s and peaked at 10,288 KiB RSS across all five fixtures. See E02 for its stdout. |
| E04 | GCC reference built with `CFLAGS="-O1 -g -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"`, `OUT=../build/sanitize` | Passed outside process tracing, leak detection enabled. Instrumentation covers the reference, not every instruction of the separately built library. |
| E05 | T02–T05 with the [checkout installation recipe](../README.md), serial Release build and a fresh prefix | Passed with the E02 output digest. |
| E06 | T01, fresh copy, default Lake build and audit as in E01 | Passed. [49 declarations](evidence/axioms.txt), digest `d0b3496e39bbb9cd84abb6381dc0d64a11444cddf80663e0361c5f71f3c413c2`. Original 47 lines reproduced. |
| E07 | T02–T05, `make -s -C reference check CFLAGS="-O2 -Werror"` with CC set to GCC then Clang | Passed. [Seven trials](evidence/check.txt) including E02 unchanged, the rank refusal and four further exact values. Digest `15e1496b9f18a4065926f8c2b239fe177d2626843eb6babede0942a6d352e65b`. |
| E08 | Bounded GCC repeat as in E03 and separate sanitizer run as in E04 | Both reproduced E07. LeakSanitizer could not run under tracing. It passed with leak detection enabled outside tracing. |
| E09 | T01, clean build and audit | [53 declarations](evidence/axioms.txt), SHA-256 `099e8c9479eb7dd554f3ea49981bb971058b3b164dea3ed64b7c85697f0b8800`. |
| E10 | T02–T05, GCC and Clang as E07 | [Nine trials and thermal summary](evidence/check.txt), SHA-256 `7214ea79fb301d834b5238a195e82337ce2d6133774811f683ad7232baffd639`. Both reproduce the original E07 output followed by the two larger sizes and energy checks. |
| E11 | Linux bounded repeat and reference instrumentation as E03–04 | GCC finished in 0.68 s, 31,096 KiB maximum RSS across the reference process. ASan, UBSan and leak detection reproduced E10. Leak detection ran outside tracing. |
| E12 | T01 in a clean copy, Lean 4.36.0 commit `611c117bfaf7b7ae1cfcf246ce6fba31e8f509e9`, Lake 5.0.0-src+611c117 | Passed all 26 build jobs and [97 audited declarations](evidence/axioms.txt), SHA-256 `28b8590b9f5eecaabd719791d0d3828928ccab208ce50b0deb6346aacbae6245`. Matches E09 prefix and all theorem names. |
| E13 | T02–05 and T19 in an isolated reference copy, Release installed public Mesh 1.0.0, GCC 15.2.0 and Clang 21.1.8 | Passed with identical [output](evidence/check.txt), SHA-256 `85cb4e19e2eb72c9e7e309c44a1bde99dd80e91bfdc2bf36e84a775246ac1c8a`. E10 prefix unchanged. Each T19 context peaked at 18,110 tracked bytes and checked 667 results. |
| E14 | GCC bounded repeat plus separate reference instrumentation as E03–04 | Passed in 2.22 s, 30,956 KiB maximum RSS for the whole numerical reference. ASan and UBSan reproduced E13. Leak detection ran outside tracing. |
| E15 | GR1 · T01 · Clean Lean 4.36.0 build | 98 reports including `pulse_joules`, E12 preserved as a prefix. SHA-256 `5721402a6574e2a174f9d394f93ed36d67d99e8107f5e298ff5834da37989637`. |
| E16 | GR1 · T02–05, T19–20 · GCC 15.2 and Clang 21 | Both reproduce [check.txt](evidence/check.txt) with the E13 prefix. SHA-256 `f5da0e6ac4a6e92b647ed0ad51d67eabd430f5d9dd3b271e0064c8fbffeb3c18`. |
| E17 | GR1 · Bounded GCC repeat and instrumented C client | 0.97 s and 30,900 KiB RSS for the whole numerical reference under 128 MiB. GCC ASan/UBSan matched E16 with leak detection disabled. |

**G1-Q · F01, F03, O06–07.** At `6a651cf` only the interval branch
consumed the energy input. The revised exact branch converts both live
exports and checks all outputs. E15–17 supersede E12–14 for reproduction.

### E15–E17 reproduction

Start from a fresh exported project with `PKG_CONFIG_PATH` set for
an installed Release build. Use [the README](../README.md) for the
clean Lean build and audit comparison. For the C reproductions use
the compiler names for your installation. The captured Linux runs
were serial, low priority on one logical CPU, with a shared host.
Instrument only the reference. Run LeakSanitizer outside process
tracing, which blocked leak detection in the sandbox.

```sh
mkdir -p build
make -s -C reference check CC=gcc CFLAGS="-O2 -Werror" OUT=../build/gcc > build/gcc.txt
make -s -C reference check CC=clang-21 CFLAGS="-O2 -Werror" OUT=../build/clang > build/clang.txt
(ulimit -v 131072; /usr/bin/time -f '%e s %M KiB' timeout 10 build/gcc/check > build/bounded.txt)
ASAN_OPTIONS=detect_leaks=0 make -s -C reference check CC=gcc \
  CFLAGS="-O1 -g -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie" \
  OUT=../build/san > build/san.txt
for log in gcc clang bounded san; do diff -u specification/evidence/check.txt "build/$log.txt"; done
sha256sum specification/evidence/*.txt
```

**Capacity and energy.** All three periodic cubes completed two heat
steps under a common 64 MiB context limit. Each returned 222 checked
observations and four checked energy conversions. The two materials
gave 6 J and 12 J at both steps. A preliminary run at the previous
32 MiB context limit completed 4096³ but refused the first 8192³
S49 projection after the total. A repeat with only the T04 limit
restored to 32 MiB reproduced that refusal at 23,010,212 tracked
peak bytes. A budget check can exceed the amount
ultimately allocated. The successful 8192³ run peaked at 25,563,910
context bytes. The reference process remained under the same 128 MiB
address-space limit. No full dense allocation was attempted.

A trial with a 4,294,967,295-unit ceiling refused the first mixed
fixture's tile. E02 records 387,843,343,422 charged units across the
successful mixed-zero trial under the wider cap. The cap is not a claim
about minimum admission or physical runtime.

| Claim | Disposition and boundary |
| --- | --- |
| C01 | Mandatory mathematical target passed by derivation M07/E01 and E12, workload T04/E13. 8,589,934,592 dense entries divided by 18,432 supplied coefficients gives 466,033.78×. The 64 GiB versus 144 KiB calculation assumes eight bytes per slot on both sides. |
| C02 | Supported for T04 only. Two interval passes on each of 2048³, 4096³ and 8192³ met the specified observation checks. Mesh tracked peaks of 6,394,630, 12,784,390 and 25,563,910 bytes respectively. Dense binary64 inputs would require 64 GiB, 512 GiB and 4 TiB. |
| C04 | Derived schedule E12/O02 and O12. Two 2048³ passes cost 154,618,822,656 dense versus 110,592 compact padded taps. Equal 222 scalar and four material outputs. No timing claim. |
| C03 | Proposed only. T14 compares Mesh with optimized dense C. Native factored timing is diagnostic. No claim of a maximum feasible size. |

## Mandatory acceptance decisions

Freeze the same supplied field, geometry, boundary, passes and ordered
queries under the [M03 relation](mathematics.md). Preserve every cell at
each prefix and the full output regardless of tiling. M06 and T16 bound
and check numerical effects separately. Reject the 513-term diagonal
outside the job envelope. Never fit a replacement field.

| Decision | Mesh and optimized dense sweeps |
| --- | --- |
| Preservation, outputs, restart, energy and refusals, T06–T12 and T15–T18 | Planned |
| Whole-run elapsed including setup and output, Mesh/dense upper endpoint ≤ 1 | Planned |
| Prepared elapsed, Mesh/dense upper endpoint ≤ 1 | Planned |
| Prepared sets per second, Mesh/dense lower endpoint ≥ 1 | Planned |
| C03 elapsed-time and process-memory reductions, separate paired intervals | Proposed |
| C03 capacity ratio, largest successful tested voxel counts | Proposed |

Apply the [T14 matrix and interval rule](verification.md) separately to
each required pair. No advantage or cost derivation can waive a missing,
inconclusive or failed gate. C01, C02 and C04 confer no application verdict.

## Application traceability

Each row is mandatory and **planned**. The product defines acceptance
behavior and [the verification plan](verification.md) defines the checks.
The implementation owner must record the candidate, raw evidence and
individual pass, failure or blocked status before acceptance.

| Requirement | Computation or host duty | Tests |
| --- | --- | --- |
| F01 | Shared workflow, R01–R15 and reporting | T06, T07 |
| F02 | M01, R01, generator and file reader | T07, T08, T12, T15, T17 |
| F03 | M02–M03, R02–R04, state and clock | T07, T08, T11 |
| F04 | M02, R02–R04, custom tap validation | T08, T12, T15 |
| F05 | M04, R06, R08–R09 and output order | T07, T10, T12, T17 |
| F06 | M05, R04, R06, R08–R09, R12 and R15 | T09, T11, T16 |
| F07 | M04, R05–R09, R11–R12 and R15 | T07, T10 |
| F08 | M04, R06, R08–R09 and R14–R15 | T10, T16 |
| F09 | M03, replay, file contracts and previews | T11, T12, T15, T17 |
| F10 | All routes and backend attribution | T06, T14, T16 |
| F11 | M07, limits and worker isolation | T07, T12, T14, T17 |
| F12 | Public ownership and independent consumer | T12, T13 |
| F13 | Packaging, documentation and supported platforms | T06, T13, T15 |
| F14 | M03–04, R05, R10–R13 and R15, energy and clock | T04, T07, T11, T16, T18 |

## Findings and assignment

**Predecessor decision, 2026-12-31 — ready for owner review.** An
independent Astra Extra High reviewer checked the initial G1 package and
rechecked the four findings below against the revised documents and
E01–E02. No blocking findings remained for that version. The reviewer used an isolated
project copy on the same Linux host and the supplied installed Debug
and Release Mesh libraries. The reviewer did not rebuild Mesh itself.

The clean Lean build and all 47 axiom reports matched E01. GCC and
Clang reproduced E02 and the isolated refusal. The reviewer's bounded
GCC repeat took 0.23 s and peaked at 10,336 KiB RSS. The sanitizer
check also passed. These are reference checks only. Cross-platform
execution, application tests T06–T16 and comparative performance
remain unverified. No owner or implementation approval is recorded.

| Finding | Evidence and response |
| --- | --- |
| G1-SR01 | Initial Astra review requested a two-dimensional CP projection proof. The revised representation scales the first surviving factor exactly as S49 does. See `project_correct` and `projected_tile`. |
| G1-SR02 | Initial Astra review identified publication scratch arrays. M07 and the two publication theorems now include those array counts and distinguish branch retention and process overhead. |
| G1-SR03 | The structure comparison lacked a fixed workload. T14 now specifies both heat steps, geometry, observations, common denominators, rank limit, repeats and required outcomes. |
| G1-SR04 | The minimum input envelope and arithmetic defaults were ambiguous. The architecture now fixes the profiles and the exact invocation. T11 requires process restart. |

**Prior G1 revision, 2026-12-31 — ready for owner review.** A separate Astra
Extra High reviewer checked the stricter G0 obligations, including
the two new Lean declarations, rank challenge, full export requirements
and mandatory T14 decisions. No blocking findings remained. In a clean
copy on the shared Linux host, all 49 E06 declarations matched. Both
GCC and Clang reproduced E07 using the supplied static Release installation.
The seven trials checked 1,552 exact values, 222 enclosures, rejection
at rank one and successful import at rank two. The separate output
refusal passed. The bounded GCC repeat took 0.16 s and peaked at
10,204 KiB RSS. The reviewer also passed the sanitizer and leak checks
outside tracing. This review covers the specification and reference.
Application performance and portability remain unverified.

**Capacity and energy revision, 2026-12-31 — ready for owner review.**
An independent Astra Extra High reviewer reproduced all 53 declarations
and verified the historical evidence prefixes in a clean copy on the
shared Linux host. GCC and Clang matched E10 against the installed
static Release Mesh library. The checks covered 1,552 exact values,
666 enclosures and 12 host energy conversions, plus the rank and output
refusals. The bounded GCC repeat used 0.82 s and peaked at 31,028 KiB
RSS. ASan, UBSan and leak checks passed outside process tracing.
The reviewer verified the material examples, row counts and dense
comparison protocol. No blocking findings remained. The README now
links the process measurement separately from the context counters.
Application benchmarks and cross-platform builds remain planned.

**Mathematical completeness review, 2026-12-31.** An independent Astra
reviewer at Extra High found the specification **ready** at
`fc478ccc7087799cd8ecbe93bcdaa64cbec0aa2c`. This revision addresses
the earlier gaps in physical operations and numerical checks (G1-R1)
and in per-operation comparisons (G1-R2). E12–14 cover O01–12.
From a clean export on the shared Linux host using the same installed
static Mesh 1.0.0, the reviewer reproduced 97 audited theorems and the
C capture with GCC, bundled Clang 23.1.1 and GCC ASan/UBSan. Leak
detection was off for the review. The library was uninstrumented.

The reviewer verified 8,589,934,592 versus 18,432 input slots, two
heat passes at 154,618,822,656 versus 110,592 padded tap visits,
61,440 simultaneously held coefficients at projection publication
and the arithmetic ledger for 222 observations and four energy outputs.
The independent review also confirmed the extra work of resampling and
reconstruction. No blocking findings remain for these checks.

## GR8 independent decision · 2027-01-02

**Ready** for the G1 specification at
`aefc13e27a730da1647e3b59beab2b8121b3a9d0`. Independent Astra at
Extra High reviewed the clean export at `00a87c7` and rechecked the
subsequent work-limit, singleton and buffer descriptions. The Linux
rerun matched all 98 Lean reports and E16 with GCC 15.2, including
the bounded run and ASan/UBSan client with leak detection off and
the shared static library uninstrumented. The reviewer independently
recovered the sixteen signed energy results, the two-pass arithmetic
and the input ratio $4,194,304/9$. This closes G1-Q.

**Assignment pending.** Owner approval of a named G1 snapshot and
explicit authorization to implement are separate decisions. Only then
may one dedicated Astra Extra High implementation agent work within
`demonstrations/volume/`. Follow the [architecture](architecture.md),
complete F01–F14 and T06–T18 and preserve T01–T05, T19–20 and their independent
oracles. No scope reduction, change to approved math, dependency or
comparison, Mesh library edit or unsupported success claim without a
recorded decision. Supply build and test results and a portable evidence
index. A fresh Astra Extra High reviewer must verify the candidate and
recheck corrections before the owner accepts it. Implementation permission
does not grant publication rights.
