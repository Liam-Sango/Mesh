# G2 specification and evidence record

[Home](../README.md) · [Product](product.md) · [Verification](verification.md)

**Mesh Acoustics, AC.** Simulate, inspect and resume a pressure field,
including arrivals across a repeated spatial seam. The specification
and reference passed independent review and await owner approval. The full application
is unassigned and has no performance verdict.

## Snapshot

Use `Liam-Sango/Mesh`, source and G0 baseline
`c8f542164b6acd0a9982ebcd00b9ec434ba0a52b`, framework path
`demonstrations/framework/`. Mesh 1.0.0, built-ins, static Release,
default v1 accounting. The initial specification snapshot is the Git
tree `demonstrations/acoustics/` in the commit adding this record.
Freeze the exact owner-approved revision separately before assignment.
This directory contains the specification, proofs, reference, evidence,
license and reserved application layout. It uses no sibling code.

## Requirements

IDs in this record use the AC prefix. Test definitions and numerical
criteria live in [verification](verification.md). A passed proof or
reference check does not change an application test to passed.

| Requirement | Acceptance | Evidence now | Application checks planned |
| --- | --- | --- | --- |
| F01–02 | Correct physical inputs, time history, forcing, interfaces and propagation | M01–03 and M05, R01–04 and R07, T01–06 | T08–11, T14 |
| F03 | Preserve the entire medium and both layers, refuse invalid folds | M02, R01, T01 and T07 | T11, T13–14 |
| F04–05 | Ordered observations and restart at a completed step | M03–04, R03–06, T01–06 | T08–10, T12–13 |
| F06 | Compare the identical calculation against both efficient and direct conventional methods | M06, T05 slot counts | T09–12, T16 |
| F07 | Library, driver, documentation and three build modes | [A01–04](architecture.md) specified | T09, T13–15 |
| F08 | Recover after resource or input refusal | T07 and reference context cleanup | T11–15 |

## Mathematical and execution evidence

All theorem names are in namespace `Acoustics`. The [entry module](../formal/Acoustics.lean)
imports all obligations. R01–07 are defined in [specialists](specialists.md).
Each proof below passed T01. The [derivation](mathematics.md) defines
units, conventions and the boundaries of the proof.

| Claim | Module, declarations and premises | Correspondence |
| --- | --- | --- |
| M01 | [Wave](../formal/Acoustics/Wave.lean) `balance` checks the rational recurrence. [Example](../formal/Acoustics/Example.lean) `example_tiles`, `pulse_result` and `seam_receiver` witness a nonconstant admissible field. | R07 direct flux and R04, T02. |
| M02 | Wave `inside`, `entry` and `seam` use positive dividing periods and pointwise equality on the full rectangle. `commute` and `propagation` lift all four faces and both time layers. `defect` and Example `single_source` disprove an inconsistent fold. | R01, T02–05, T07. Check entry for each original field including gain. |
| M03 | [Operator](../formal/Acoustics/Operator.lean) `coalesce`, `scaled_row`, `scaled_step`, `factor_pos`, `scaled_run` and `finite_tape` prove exact sparse arithmetic and zero extension beyond the finite tape. | R02–04, T02–06 including repeated column merges and export beyond 64 bits. |
| M04 | Operator `recover` uses M02 and M03. Wave `observations` and `restart` use arbitrary ordered queries and augmented state. | R05–06, T02–06. File and cursor compatibility still need T13. |
| M05 | [Energy](../formal/Acoustics/Energy.lean) `work` uses `balance`. `face_pair`, `split_product` and `face_bound` support the finite symmetric-edge summation on paper. | R07, T08 planned. No continuum convergence theorem. |
| M06 | Example `state_count`, `storage` and `sparse_bound` count both layers and bound nonzeros given per-block counts. | R01–04, T05. Width, peak and timing are distinct. |

## Reproduction

Run the [README commands](../README.md) from the exported project,
then [T01–07](verification.md). Captures use Linux x86-64, Intel Core
i7-1165G7, one CPU, pinned Lean 4.36.0 and generated inputs only.

- **E01** · T01 passed. [Trust report](evidence/axioms.txt), 27 declarations,
  SHA-256 `af95b8829d35a5d84e0ec75c5ca1d43a1226636c10995db40db838b44e4aca69`.
  Only standard foundations from T01.
- **E02** · T02–07 passed. [Reference output](evidence/check.txt),
  SHA-256 `6ec469f818bb5be5221996971e3250806c752d6ab49adc1a21432d7cc50d9406`.
  GCC 15.2.0 and Clang 21.1.8, `-O2 -Werror` in addition to Makefile
  flags. Identical output. All five cases used R02–06 and R07 through
  step ten. T06 continued on R04–06 to step 25.
- **E03** · T02–07 passed within the Linux envelope, GCC binary, 0.03 s
  elapsed and 8,096 KiB reported maximum RSS for the bounded verification
  command. This includes the dense oracle. Reference-only ASan and UBSan
  build with GCC produced E02 exactly. LeakSanitizer also passed with
  `ASAN_OPTIONS=detect_leaks=1` outside process tracing. The sandbox
  tracer prevents that leak check. Static Mesh itself was not instrumented.
  All contexts returned to initial live bytes and closed successfully.
- **E04** · A separate local Release rebuild and installation of Mesh
  using the README commands reproduced E01 and E02 from a clean exported
  project copy, excluding `build/` and `.lake/`.

## Decisions and assignment

| Claim | Status | Scope |
| --- | --- | --- |
| Preservation | Supported for the discrete mathematical model and checked reference instances | T08–16 remain planned for the product. |
| C01 | Supported as a derived slot count | T05 and M06 give 32,768 / 128 = 256 versus full storage, 128 / 128 = 1 versus a native tile. |
| C02 | Proposed | Measured application time, throughput and memory unknown. Require T16 against both comparators. |
| C03 | Proposed | T12 tested capacity still unknown. |

**Independent review, 2026-12-31 — ready for owner review.** An Astra
reviewer at Extra High used a separate clean copy on the shared Linux
host and the supplied static Release installation. All 27 Lean results
matched E01. GCC, Clang and the separate ASan and UBSan build matched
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

**Assignment pending.** No owner decision has been recorded.
Implementation waits for independent review of all G1–G6 packages and
explicit owner approval. Assign a dedicated Astra engineer at Extra High
only this project directory and its approved revision. Deliver F01–08,
A01–04 and T08–16 with the public interfaces and exact dependencies
specified here. Preserve the runnable checks. Obtain a separate decision
for any new dependency, changed mathematics, limits, comparison boundary
or library change. A fresh independent Astra reviewer at Extra High
must reproduce the application evidence before acceptance. No authority
to merge, push or publish is implied.
