# G2 specification and evidence record

[Home](../README.md) · [Product](product.md) · [Operations](operations.md) · [Proofs](proofs.md) · [Verification](verification.md)

**Mesh Acoustics, AC.** Simulate a periodic barrier and a layered room,
edit geometry and excitation, and compare pressure, transmission and
acoustic energy. The flagship C witness completed eight physical steps
at 16,384² using 1,024² representatives. A complete application, its
comparative capacity and performance are still pending.

## Snapshot

Use `Liam-Sango/Mesh` at `901a2f9951897fe2abc451be94e1ccdb9ab973e4`
for the installed Mesh 1.0.0 library with all built-ins, static Release
and default v1 accounting. G0 is `demonstrations/framework/` at
the same revision. Historical E09–13 used Mesh and G0 at
`9fee3df7ca249d49d946bb1910a9eede53f4ab1f`. E01–08 used Mesh
`da4dbfa414ba8c299745fdc4e2a17cf24ca9567b` and G0
`45edc52466cd9f0dda48f5cdee3761c3a3bee8f4`. This package replaces
the narrower scope in `0b58555`. The [architecture](architecture.md)
sets dependencies and supported platforms. The [verification plan](verification.md)
sets the budgets. Only the contents of `demonstrations/acoustics/`
are needed with an installation. GR2 author checks E14–16 and the GR8
independent recheck passed. No full application candidate exists.

## Requirements

IDs use the AC prefix. [Product](product.md) defines F01–12.
[Engineering](architecture.md) defines A01–06. [Specialists](specialists.md)
defines R01–14. [Operations](operations.md) defines O01–16 and
their comparative costs. T01–07, T17–19 and T27–28 are specification checks. All
remaining tests are **planned**. An executable witness checks selected
operations. It does not implement the interfaces, formats or workflow.

| Requirement | Observable result and correspondence | Reference evidence | Application tests |
| --- | --- | --- | --- |
| F01–02 | Physical inputs, forces, interfaces and propagation. M01–03, M07–09, R01–04, R07–12, R14 | T01–06, T17–19, T27–28 | T08–11, T20–22, T26 |
| F03 | Full state, boundaries and future sources checked before reuse. M02, M08, R01, R08 | T01, T07, T27 | T11, T13–14, T24–26 |
| F04–05 | Ordered samples, clock and restart. M03–04, M08–11, R03–06, R10–13 | T01–06, T17–19, T27–28, no file reader yet | T08–10, T12–13, T20–26 |
| F06 | Full-grid comparator, separate pressure, peak, timing and capacity results. M06, M12, R07, R11–14 | T05, T19 counts, T28 wide conversion | T09–12, T16, T20–22, T24–25 |
| F07–08 | A01–06 lifecycle, refusal, packaging and recovery. Interface behavior requires integration tests | T07, T28 carry rejection and context cleanup | T09, T13–15, T26 |
| F09 | A06 edits, nodes and diffraction. M07–08, R08–14 | T17–18 fixed controls, T27 edited inputs | T20–24, T26 |
| F10 | Complex frequency and transmission response. M11, R13 | T18 quarter-bin sums, T27 signed polynomial analysis | T20–21, T23, T25–26 |
| F11 | Global energy ledger. M10, R13–14. M05 separately checks AC2 | T01–06, T17 diagnostic, T27 exact ledger | T08, T20–21, T26 |
| F12 | A05 media and exact frames. M08, M11, R13. No codec theorem or encoder in the witness | T01 sample equality, T27 quantization | T20, T22–23, T26 |

## Mathematical and execution evidence

All theorem names are in namespace `Acoustics`. The [entry module](../formal/Acoustics.lean)
imports all obligations. R01–14 are defined in [specialists](specialists.md).
Each proof below passed T01. The [derivation](mathematics.md) defines
units, conventions and the boundaries of the proof.

| Claim | Module, declarations and premises | Correspondence |
| --- | --- | --- |
| M01 | [Wave](../formal/Acoustics/Wave.lean) `balance` checks the rational recurrence. [Example](../formal/Acoustics/Example.lean) `example_tiles`, `pulse_result` and `seam_receiver` witness a nonconstant admissible field. | R07 direct flux and R04, T02. |
| M02 | Wave `inside`, `entry` and `seam` use positive dividing periods and pointwise equality on the full rectangle. `commute` and `propagation` lift all four faces and both time layers. `defect` and Example `single_source` disprove an inconsistent fold. | R01, T02–05, T07. Check entry for each original field including gain. |
| M03 | [Operator](../formal/Acoustics/Operator.lean) `coalesce`, `scaled_row`, `scaled_step`, `factor_pos`, `scaled_run` and `finite_tape` prove exact sparse arithmetic and zero extension beyond the finite tape. | R02–04, T02–06 including repeated column merges and export beyond 64 bits. |
| M04 | Operator `recover` uses M02 and M03. Wave `observations` and `restart` use arbitrary ordered queries and augmented state. | R05–06, T02–06. File and cursor compatibility still need T13. |
| M05 | [Energy](../formal/Acoustics/Energy.lean) local identities and [Ledger](../formal/Acoustics/Ledger.lean) `calibration_work`, `calibration_stability`. | R07, T02–06 through step four. No continuum convergence theorem. |
| M06 | Example `state_count`, `storage` and `sparse_bound` count both layers and bound nonzeros given per-block counts. The run totals follow from the number of pressure rows per step in M01 and M03. | R01–04 and R07, T05. Width, peak and timing are distinct. |
| M07 | [Construction](../formal/Acoustics/Construction.lean) `face_impulse`, `flux_change` and [Balance](../formal/Acoustics/Balance.lean) `staggered_run` connect to [Analysis](../formal/Acoustics/Analysis.lean) `eliminate`, `pressure_balance`. | R08, R14. Check positive material data, face impulses and rest initialization. T17–18, T27–28. |
| M08 | [Physical](../formal/Acoustics/Physical.lean) `grid_entry`, `grid_seam`, `grid_links` under positive dividing periods. `physical_commute`, `physical_run`, `physical_observe` and `physical_resume` preserve fields, clock and velocities. `room_grid`, `flagship_grid`, Analysis `room_seam` instantiate premises. | R08–14. T17–19 and T28, with whole-job checking and restart files planned. |
| M09 | Analysis `gather_links` and `strip_row` require the M07 balance and denominator relation. [Exact](../formal/Acoustics/Exact.lean) `drive_integer`, `cleared_read` cover the scale from all reduced samples. [Limbs](../formal/Acoustics/Limbs.lean) `signed_reimport` proves the signed wide rescaling. | R08–12. T17–19 and T27–28 check exact numerators at each step. [Banks](../formal/Acoustics/Banks.lean) `scaled_lanes`, `bank_step`, `bank_run` and `bank_read` prove rotation and decoded full-field equality under positive scales and nonzero denominators. |
| M10 | Analysis `repeat_sum` and Ledger `incidence`, `global_work`, `pressure_stability`. | R13. T17 binary64 diagnostic, T27 full-grid exact comparison. |
| M11 | Exact `cleared_window`, [Spectrum](../formal/Acoustics/Spectrum.lean) `bin_correct`, `norm_correct`, `clipped`, [Certificate](../formal/Acoustics/Certificate.lean) `root_dft`, `certified_response`, [Preview](../formal/Acoustics/Preview.lean) `preview_holds`, `unresolved_iff`. | R13. T18, T27 cover recorded source and pressure windows, transmission, inverse checks, silence, display intervals, retries and limits. |
| M12 | Physical `flagship_cost` and [Bounds](../formal/Acoustics/Bounds.lean) `dot_bound`, `growth`, `layout`, `strip_peak`, `flagship_width`. | R09–12, T19, T27–28. Limbs `wide_cost` covers the T28 width, update and conversion counts. Actual widths and live allocations are separately checked. |

## T05 · Propagation over the whole array

The [full-grid reference](../reference/dense.c) advances 128 × 128
sites per step. The [Mesh path](../reference/check.c) computes the
next pressure at 8 × 8 representative sites and advances the history
and drive in the same sparse operation. Each result feeds the next
step. The verifier compares both pressure levels at all 16,384 sites
initially and after all ten steps. The [array capture](evidence/check.txt)
records 360,448 exact matches.

| Quantity | Basis | Result |
| --- | --- | ---: |
| Full-grid pressure updates | 10 × 128 × 128 | 163,840 |
| Mesh pressure updates | 10 × 8 × 8 | 640 |
| Full-grid pressure payload | Two arrays of 16,384 signed 64-bit values | 262,144 bytes |
| Mesh context peak | Measured by `mesh_context_usage` during T05 | 89,458 bytes |

The payload counts only the dense pressure arrays. The context peak
includes Mesh working storage and excludes the host oracle and verifier.
These two byte figures have different scopes. T16 measures whole-process
peaks and timing separately.


## Reproduction

Use the [README commands](../README.md) and [T01–07, T17–19, T27–28](verification.md)
from the project root. Captures use Linux x86-64, Intel Core i7-1165G7,
one low-priority CPU, GCC 15.2.0 and the public static installation.
E01–04 below refer to the original AC2-only snapshot
`4ff8602eb3a70e89bd191e259408875e74079cec`. E05–08 cover the revision.

- **E01–04, historical** · 27 theorems and five AC2 jobs passed, including
  Clang, GCC, reference sanitizers and an exported build. See the
  initial review below. The original reports remain in Git history.
- **E05, historical** · T01 passed. [Trust report](evidence/axioms-v1.txt), 51 theorems,
  SHA-256 `27335691d0443176c7516f7702bcd255c29eac26b8d898a8b83654c5e99ce192`.
  Clean Lean 4.36.0 build and audit, bundled Std only. The permitted
  foundational axioms are listed in T01. No C compiler or I/O proof.
- **E06, historical** · T02–07, T17–18 passed. [Small cases](evidence/check-v1.txt),
  SHA-256 `4ff76093618966fb53ebe76d0759c26bd810a9680808f34bc6b5b6ecb3c447bb`.
  GCC and Clang 21.1.8 with `-O2 -Werror` and the reference Makefile
  flags produced identical captures. Exact AC2 phase through ten steps,
  T06 through 25. Opposed sources, nodal planes, pressure on the far
  layer, positive absorbed energy and the two complex sums passed.
- **E07** · T19 passed. [Large case](evidence/flagship.txt), SHA-256
  `9ad27fc38afee5f4c2a69fa8b5e2c4a73489133b127bd67fd510db509e9b1fde`.
  GCC, same flags. All 8,192 rectangular S21 calls and 8,388,608
  independent flux comparisons passed. Final microphone numerator
  130249344 over $16^8$. Mesh peak 4,045,706 bytes and cumulative
  emission 67,108,864 bytes. The exact width argument is in M12.
- **E08** · Clean exported `reference/` and `formal/` using the same
  installation. Timed commands from T02 and T17–19 reported 0.07 s
  and 8,128 KiB for AC2, 0.15 s and 8,156 KiB for the small ACP cases,
  27.13 s and 32,236 KiB for flagship. Each passed at 128 MiB address
  space. These are single combined verification runs, including checks.
  The GCC ASan and UBSan build of both small reference binaries matched
  E06 with `ASAN_OPTIONS=detect_leaks=0`. The static library was not
  instrumented. All contexts returned to initial live bytes.

### Historical mathematical checks

The wider reference retains the earlier AC2 and physical cases.
The prior review verdicts below apply only to their historical
snapshots. The revised package passed independent review at
`bbec25ea871fb4eaad75932b098a4c55e0687ed9`.

| Evidence | Execution and result | SHA-256 |
| --- | --- | --- |
| E09 · T01 historical | Clean exported [build](evidence/proof-build-v2.txt), Lean 4.36.0 commit `611c117bfaf7b7ae1cfcf246ce6fba31e8f509e9`, Lake 5.0.0-src+611c117, 109 [audited theorems](evidence/axioms-v2.txt) | `b132a008f10300f4bc72b91427772a8e3125866a6ecd4ad48f03f7cc25c1167e` for the audit. Build log `11d9f842ebb73ed45ec71e1c2f0ac8ce939e2689e9b3edba543aecd35f06069a` includes host-dependent durations. |
| E10 · T02–07, T17–18, T27 historical | [Small cases](evidence/check-v2.txt) in an exported copy. GCC, Clang 21.1.8 and GCC ASan/UBSan outputs identical. Full-grid oracle, exact ledger, 0.5 Hz ratio and edit refusals passed. | `39c1619abbd23edd343270d3edeee08c07b2399ef92fdf93b72019a5f309d47f` |
| E11 · T19 passed | [Flagship](evidence/flagship.txt) GCC rerun matched E07 exactly. 37.28 s and 32,408 KiB RSS under 128 MiB address limit. | `9ad27fc38afee5f4c2a69fa8b5e2c4a73489133b127bd67fd510db509e9b1fde` |
| E12 · T01 historical | Clean exported [build](evidence/proof-build-v3.txt) of the revised modules on the E09 toolchain. All 148 [theorems audited](evidence/axioms-v3.txt). | Audit `b241d35693e3bf82f7473db3d5cf82ce19e97df0516c344e35e2259d0a768a5b`. Build log `7a3102a09b08670ea0e40281761c3578869ef6ee62bd9fd4a60300f746b8d1f5` includes host-dependent durations. |
| E13 · T02–07, T17–18, T27 historical | Exported [small cases](evidence/check-v3.txt). GCC, bounded GCC, Clang and GCC ASan/UBSan agree. Ten parameter-driven jobs, inverse certificates, interval retries and new admission checks passed. | `3e78cd2cf7979cfc0fefcf6ab3147d5affc785c62eb3e4445354056066bde5d0` |

The independent review of `c8c7a31` identified four blocking omissions.
The specification authors resolved all four. An independent Astra reviewer
at Extra High verified each correction and found the revision **ready
for an owner decision** on 2026-12-31.
The flagship source, build flags and outcome E11 were unchanged in that review.

| Finding | Counterexample or missing step | Correction and evidence |
| --- | --- | --- |
| AC-SR07 · O13, F10 | Testing against arbitrary linear probes did not establish the converse for a single complex root. | Require exact product certificates. E12 proves the single-root branch laws. T27 produces the inverses and rejects a corrupted witness. |
| AC-SR08 · O14, F10 | A scalar quadratic enclosure left complex interval evaluation, division and retry untested. | T27 runs signed endpoint products, Horner, division, two failure modes and bounded retry. E12 proves the composed width and enclosure rules. |
| AC-SR09 · O08, O12, F09–10 | The reference excitation was supplied separately. No square-drive edit passed through propagation and analysis. | T27 carries the actual unweighted input in the checkpoint window and checks two square periods, phase reset, fundamentals and invalid edits. |
| AC-SR10 · O01, F01 | All west taps zero and east taps one still repeat in T02. | Validate reciprocal pairs and coefficient ranges before comparing translations. T07 now rejects this mismatch and repeated excessive weights at both periods. |

The reviewer reproduced the revised 148-theorem trust report, GCC,
bounded and GCC ASan/UBSan small results on a clean copy with the same
installed static Mesh library. The independent checks included 90
nonzero denominator certificates and their corruptions, 6,558 quotient
enclosures, 416 signed rounding cases and the repeating asymmetric scene.
These additional challenges were reviewer diagnostics. E12–13 are the
retained replay targets. Clang was available for the authors' checks
only. The independently replayed E11 sources were unchanged. The
reviewer also reproduced the eight microphone samples from a separate
first-order calculation over their physical dependency region.

To reproduce E12–13 with the original filenames, use the historical
`bbec25e` export. The current package retains these as the v3 files
above. The E13 timed verification commands reported 0.42 s and 8,056 KiB,
0.21 s and 8,172 KiB, 0.10 s and 8,044 KiB respectively.

### GR2 author recheck · 2027-01-02

The findings apply to the G2 source at `6a651cfbe7f21d2ecd98d6236577bf18cd40ece5`.
The G0 update at `901a2f9` changed only the shared operation instructions.
The table records the author's results before independent recheck.
Prior recommendations apply to their named snapshots only.

| Finding and scope | Required and observed behavior | Author correction and recheck |
| --- | --- | --- |
| AC-SR11 · O07, O09–10, O16 · F02, F04, F06 | The old ACP strip exported only signed 64-bit arrays. T20 needs 24 wider screened numerators by step 16. T06 exported one AC2 value without continuing ACP propagation. | The G2 specification author added T28. R12 canonical export, checked signed limbs, history scaling and reimport now run through step 32 on both full T20 pressure problems. The independent 512² oracle matched both layers and the five ordered probes after every step. E14–16 passed. See GR8 below. |
| AC-SR12 · O08–09, O12–13 · F01–02, F10 | Clearing only mask divided by local mass plus loss yielded five with the pulse off and the repeat amplitude set to five. The correct scale is one. The previous integer-only table could not supply amplitude one third, requiring scale fifteen. | The G2 specification author changed T27 to reduce every weighted rational sample. Both cases propagate through S21 and agree with independent first-order pressures, velocities, energy and spectral quadratures. The two transfers both equal $3i/2560$. E14–15 passed. See GR8 below. |

| Evidence | Result and scope | SHA-256 |
| --- | --- | --- |
| E14 · T01 passed | Clean [build](evidence/proof-build.txt) on the E09 toolchain. All 165 [audited declarations](evidence/axioms.txt) use only permitted foundations. The first 148 results match E12. | Audit `82f40d352264e8af9b066cde8bd1baadda9b19b236f0b20838c35796cdb629e2`. Build log `71e6e6f858cff3591e591ee21f9d97335dfd596b4648664a239d47b932f64924` includes host-dependent durations. |
| E15 · T02–07, T17–18, T27–28 passed | [Captures](evidence/check.txt) match across GCC, Clang 21.1.8, GCC ASan/UBSan and bounded GCC. E13 is the unchanged prefix. The two new T27 cases and both T28 runs passed. | `e4b6f1cccc397d4203c1c69b68339508eb6a9acef19148a8a0161d20410a0470` |
| E16 · T19 passed | [Flagship](evidence/flagship.txt) with the revised shared strip code matches E11. GCC, 27.11 s and 32,232 KiB under the 128 MiB address limit. | `9ad27fc38afee5f4c2a69fa8b5e2c4a73489133b127bd67fd510db509e9b1fde` |

E14 used `LEAN_NUM_THREADS=1` on a clean copy with no generated Lake
files. Run the README proof commands there. E15 used a clean copy
of `reference/` against installed static Release Mesh 1.0.0. The
local library SHA-256 was
`58e563dc816c79f755d31061ee7539ff2fef57da07c11892790247ebf2182ca1`.
For E15 run from the project root with the compilers on the search path.

```sh
mkdir -p build
make -s -C reference check CC=gcc CFLAGS="-O2 -Werror" > build/gcc.txt
make -s -C reference check CC=clang CFLAGS="-O2 -Werror" OUT=../build/clang > build/clang.txt
ASAN_OPTIONS=detect_leaks=0 make -s -C reference check CC=gcc OUT=../build/sanitized \
  CFLAGS="-O1 -g -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer" > build/sanitized.txt
(ulimit -v 131072
 for f in check physical experiment; do
   /usr/bin/time -f '%e s %M KiB' timeout 10 "build/reference/$f" || exit 1
 done
 /usr/bin/time -f '%e s %M KiB' timeout 60 build/reference/wide) > build/timed.txt
for f in gcc clang sanitized timed; do
  diff -u specification/evidence/check.txt "build/$f.txt" || exit 1
done
```

The E15 bounded commands reported 0.13 s and 8,028 KiB, 0.06 s and
8,072 KiB, 0.03 s and 8,060 KiB, 2.74 s and 24,864 KiB respectively.
The static library was uninstrumented. For E16 the README flagship
target uses the following compile and bounded run, shown separately
to keep compilation outside the measurement.

```sh
mkdir -p build/reference
(cd reference && gcc -O2 -Werror -std=c11 -Wall -Wextra -Wpedantic -DAC_FLAGSHIP \
  $(pkg-config --cflags mesh) array.c strip.c $(pkg-config --libs mesh) -o ../build/reference/flagship)
(ulimit -v 131072; /usr/bin/time -f '%e s %M KiB' timeout 240 build/reference/flagship) > build/flagship.txt
diff -u specification/evidence/flagship.txt build/flagship.txt
```

E14–16 ran on Linux x86-64, each on one low-priority CPU. GCC was
15.2.0. These combined verification programs
include their oracles. Their elapsed times have no comparative standing.

### GR8 independent decision · 2027-01-02

**Ready** for the G2 specification at
`41802fef72b57dd0d1134575e12a4ab3a2497fc2`. Independent Astra at
Extra High matched all 165 Lean reports and E15–16 on a clean Linux
export with GCC 15.2 and shared static Mesh. The 128 MiB repeats
passed, including both 32-step wide cases and T19. The reviewer
independently recovered both source scales and transfer values and
the eight T19 microphone readings from a first-order recurrence.
This closes AC-SR11–12. The T19 comparison counts spatial pressure
updates. Only the compact side runs at that scale.

## Decisions and assignment

| Claim | Status | Scope |
| --- | --- | --- |
| Preservation | Supported for the discrete model and checked instances | Full product and cross-backend outputs still require T08–16 and T20–26. |
| C01 | Supported for T05 and T19 | 256× fewer spatial pressure evaluations. T05 runs both solvers. T19 derives the full-grid count and executes the compact calculation. |
| C02 | Proposed | Whole-application peak, cold time, prepared time, propagation and end-to-end throughput remain unmeasured. Each timing gate is independent. |
| C03 | Proposed | T12 and T25 largest validated sizes under matched limits remain unknown. |
| C04 | Supported for the named layout | Three signed 64-bit pressure banks occupy 24 MiB. At full resolution the corresponding three buffers require 6 GiB by M12. This excludes non-pressure allocations. |

Only the conventional full-grid calculation decides performance and
capacity under G0. The native tile diagnostic may independently check
the reduction. No time or process-memory ratio follows from C01 or C04.

**Independent review of the initial specification, 2026-12-31.** An Astra
reviewer at Extra High used a separate clean copy on the shared Linux
host and the supplied static Release installation. All 27 Lean results
matched historical E01. GCC, Clang and the separate ASan and UBSan build matched
E02. The bounded GCC repeat took 0.07 s and peaked at 7,920 KiB RSS.
The reviewer independently checked the symmetric face sum, energy
identity and width bounds with exact integers on all five inputs,
including step 25 for T06. Leak detection was checked by the author
only. The application tests and comparative performance remain open.

| Finding | Author resolution, independently rechecked |
| --- | --- |
| AC-SR01 · F04–06 | Backend-dependent restart sizes could force a refusal under the output limit. A03 and T12–13 require the same canonical checkpoint for every certified job and check full physical state separately. |
| AC-SR02 · F08 | T09 now fixes the quick output cap alongside memory and elapsed time. |
| AC-SR03 · F05–06 | The workflow specifies resume backend, generated case and default directory. T16 distinguishes propagation rate from prepared throughput including output. The slot ratio excludes the replacement vector. |


**Physical reference review, 2026-12-31.** Independent Astra at Extra
High used a separate clean copy on the same host with installed Mesh.
G2-C1 (F04, initial `array.c` digest prefix `44f42827c77e`, test
coverage) found that a wrong receiver could pass the old nonzero check.
The author added all six signed T17 samples. The reviewer repeated
both commands on `e77172d59caa` and confirmed the fix. A separate
first-order simulation matched every room pressure, exact energy
balance, both full 512² fields across eight steps and the Fourier
components. The reviewer checked the T19 microphone through its entire
eight-step region of dependence. Verdict **ready** for the C reference.
No dense 16,384² execution or application timings.

**Assignment pending.** No owner decision has been recorded.
Implementation waits for independent review of all G1–G6 packages and
explicit owner approval. Assign a dedicated Astra engineer at Extra High
only this project directory and its approved revision. Deliver F01–12,
A01–06, T08–16 and T20–26 with the public interfaces and exact dependencies
specified here. Preserve the runnable checks. Obtain a separate decision
for any new dependency, changed mathematics, limits, comparison boundary
or library change. A fresh independent Astra reviewer at Extra High
must reproduce the application evidence before acceptance. No authority
to merge, push or publish is implied.

## Historical independent specification review · 2026-12-31

A second independent Astra reviewer at Extra High checked the complete
package against G0 and the acoustic brief. Verdict **ready** for
specification handoff. The initial review snapshot was `c44832fb0ea0`.
The corrected snapshot before appending this review section was
`fd2a2b8aa180edf15d2e6aeeb0a2213307ad3c3fda78f3fd33dec30bbf17f994`.

| ID and scope | Finding in the initial snapshot | Author resolution and independent recheck |
| --- | --- | --- |
| AC-SR04 · F01–02, T22 | Reproducibility blocker. The 3D barrier position and source weighting across the interface were ambiguous. | Specify $j=1$ and each source site's own compressibility. Reviewer confirmed. |
| AC-SR05 · F09–10, T23 | Interpretation blocker. Moving the barrier beyond the probes would label upstream response as transmission. | Retain $j=1$ for the transmission experiment and explicitly test upstream labels after moving it. Reviewer confirmed. |
| AC-SR06 · C04 | Clarification. The original brief described FP64 storage. | M12 identifies the executed integer layout and bounds binary64 representability separately for T19. Reviewer confirmed the scope. |

The reviewer used a clean copy on the shared Linux host with the same
installed static Mesh 1.0.0. The complete Lean audit including the four
bank theorems matched E05. GCC small and flagship outputs matched E06
and E07 byte for byte. Clang and GCC ASan with UBSan reproduced E06
under the same instrumentation limits as E08. The bounded verification
commands peaked at 8,036, 8,088 and 32,212 KiB respectively for AC2,
small physical and flagship. Timings were 0.04, 0.06 and 47.85 seconds.
These are verification repeats only. No remaining specification blockers
were reported. Application approval and performance remain open.

To verify that older snapshot, first export the historical reviewed
revision. In that clean copy, omit this
final review section including the blank line before its heading. From
the project root compute the SHA-256 of the ordered file digest list
with GNU tools.

```sh
find . -name .lake -prune -o -name build -prune -o -type f -print0 |
  LC_ALL=C sort -z | xargs -0 sha256sum | sha256sum
```
