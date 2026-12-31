# G2 specification and evidence record

[Home](../README.md) · [Product](product.md) · [Verification](verification.md)

**Mesh Acoustics, AC.** Simulate a periodic barrier and a layered room,
edit geometry and excitation, and compare pressure, transmission and
acoustic energy. The flagship C witness completed eight physical steps
at 16,384² using 1,024² representatives. A complete application, its
comparative capacity and performance are still pending.

## Snapshot

Use `Liam-Sango/Mesh` at `da4dbfa414ba8c299745fdc4e2a17cf24ca9567b`
for the installed Mesh 1.0.0 library with all built-ins, static Release
and default v1 accounting. G0 is `demonstrations/framework/` at
`45edc52466cd9f0dda48f5cdee3761c3a3bee8f4`. This package replaces
the narrower scope in `0b58555`. The [architecture](architecture.md)
sets dependencies and supported platforms. The [verification plan](verification.md)
sets the budgets. Only the contents of `demonstrations/acoustics/`
are needed with an installation. Freeze the project commit externally
before assignment. No full application candidate exists.

## Requirements

IDs use the AC prefix. [Product](product.md) defines F01–12.
[Engineering](architecture.md) defines A01–06. [Specialists](specialists.md)
defines R01–14. T01–07 and T17–19 are specification checks. All
remaining tests are **planned**. An executable witness checks selected
operations. It does not implement the interfaces, formats or workflow.

| Requirement | Observable result and correspondence | Reference evidence | Application tests |
| --- | --- | --- | --- |
| F01–02 | Physical inputs, forces, interfaces and propagation. M01–03, M07–09, R01–04, R07–12, R14 | T01–06, T17–19 | T08–11, T20–22, T26 |
| F03 | Full state, boundaries and future sources checked before reuse. M02, M08, R01, R08 | T01, T07 | T11, T13–14, T24–26 |
| F04–05 | Ordered samples, clock and restart. M03–04, M08–11, R03–06, R10–13 | T01–06, T17–19, no file reader yet | T08–10, T12–13, T20–26 |
| F06 | Full-grid comparator, separate pressure, peak, timing and capacity results. M06, M12, R07, R11–14 | T05, T19 counts only | T09–12, T16, T20–22, T24–25 |
| F07–08 | A01–06 lifecycle, refusal, packaging and recovery. Interface behavior requires integration tests | T07 and context cleanup | T09, T13–15, T26 |
| F09 | A06 edits, nodes and diffraction. M07–08, R08–14 | T17–18 fixed controls | T20–24, T26 |
| F10 | Complex frequency and transmission response. M11, R13 | T18 exact quarter-bin sums | T20–21, T23, T25–26 |
| F11 | Global energy ledger. M10, R13–14. M05 separately checks AC2 | T01, T17 diagnostic | T08, T20–21, T26 |
| F12 | A05 media and exact frames. M08, M11, R13. No codec theorem or encoder in the witness | T01 sample equality | T20, T22–23, T26 |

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
| M05 | [Energy](../formal/Acoustics/Energy.lean) `work` uses `balance`. `face_pair`, `split_product` and `face_bound` support the finite symmetric-edge summation on paper. | R07, T08 planned. No continuum convergence theorem. |
| M06 | Example `state_count`, `storage` and `sparse_bound` count both layers and bound nonzeros given per-block counts. The run totals follow from the number of pressure rows per step in M01 and M03. | R01–04 and R07, T05. Width, peak and timing are distinct. |
| M07 | [Analysis](../formal/Acoustics/Analysis.lean) `eliminate` subtracts first-order balances. `pressure_balance` uses nonzero mass plus loss. | R08, R14. Check positive material data, face impulses and rest initialization. T17–18. |
| M08 | [Physical](../formal/Acoustics/Physical.lean) `grid_entry`, `grid_seam`, `grid_links` under positive dividing periods. `physical_commute`, `physical_run`, `physical_observe` and `physical_resume` preserve fields, clock and velocities. `room_grid`, `flagship_grid`, Analysis `room_seam` instantiate premises. | R08–14. T17–19, with whole-job checking and restart files planned. |
| M09 | Analysis `gather_links` and `strip_row` require the M07 balance and denominator relation. | R09–12. T17–19 check exact numerators at each step. [Banks](../formal/Acoustics/Banks.lean) `scaled_lanes`, `bank_step`, `bank_run` and `bank_read` prove rotation and decoded full-field equality under positive scales and nonzero denominators. |
| M10 | Analysis `site_energy`, `edge_energy`, `edge_storage`, `repeat_sum` and M05 `face_bound`. | R13. T17 checks SI units numerically. Incidence, stability and global summation are derived in M10. |
| M11 | Analysis `analysis_equal` applies deterministic functions to M08's equal ordered samples. | R13. T18 checks one complex bin. Polynomial arithmetic, display intervals and media encoding require application tests. |
| M12 | Physical `flagship_cost` checks the exact counts for stated dimensions, steps, layers and width. | R09–12, T19. Other bit bounds and live allocations follow M12 and measured context counters. |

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

Use the [README commands](../README.md) and [T01–07, T17–19](verification.md)
from the project root. Captures use Linux x86-64, Intel Core i7-1165G7,
one low-priority CPU, GCC 15.2.0 and the public static installation.
The new output files preserve the complete original T01–07 lines as
prefixes. E01–04 below refer to the original AC2-only snapshot
`4ff8602eb3a70e89bd191e259408875e74079cec`. E05–08 cover the revision.

- **E01–04, historical** · 27 theorems and five AC2 jobs passed, including
  Clang, GCC, reference sanitizers and an exported build. See the
  initial review below. The original reports remain in Git history.
- **E05** · T01 passed. [Trust report](evidence/axioms.txt), 51 theorems,
  SHA-256 `27335691d0443176c7516f7702bcd255c29eac26b8d898a8b83654c5e99ce192`.
  Clean Lean 4.36.0 build and audit, bundled Std only. The permitted
  foundational axioms are listed in T01. No C compiler or I/O proof.
- **E06** · T02–07, T17–18 passed. [Small cases](evidence/check.txt),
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

## Independent specification review · 2026-12-31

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

To verify the reviewed snapshot in a clean exported copy, omit this
final review section including the blank line before its heading. From
the project root compute the SHA-256 of the ordered file digest list
with GNU tools.

```sh
find . -name .lake -prune -o -name build -prune -o -type f -print0 |
  LC_ALL=C sort -z | xargs -0 sha256sum | sha256sum
```
