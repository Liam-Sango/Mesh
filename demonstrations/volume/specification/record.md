# G1 evidence and assignment record

[Project home](../README.md) · [Product](product.md) · [Verification](verification.md)

**Stage** — Mesh Volume, G1. Independently reviewed, awaiting owner approval.
The application is unassigned and has no implementation verdict.
The user task is to evolve a field, inspect and export scientific
observations and compare equivalent backends under a fixed budget.

## Identity and reproduction

- G0 and Mesh source baseline is `fc0cb60b1a50a555cc7a933b219fdd502a6a93ee`
  in Liam-Sango/Mesh. Framework path is `demonstrations/framework/`.
  Mesh 1.0.0, built-ins enabled, static linkage, default v1 accounting.
  No changes to Mesh are required by the reference.
- Use the Git revision delivering this package and its
  `demonstrations/volume` tree as the initial snapshot. Before assignment
  record the exact approved revision in the assignment authorization.
  A later revision must identify the predecessor and superseded evidence.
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
| M01 | [Field](../formal/Volume/Field.lean) defines `Term`, `outer` and `decode` on supplied factors. Entry is definitional. | R01, T02–T03 compare independent indexing. No dense decomposition theorem. |
| M02 | [Rows](../formal/Volume/Rows.lean) proves `stencil_value` for signed offsets with both boundary mappings. [Field](../formal/Volume/Field.lean) uses dot linearity in `dense_add`, `dense_outer` and `observation`. | R02–R03. T02 aliasing, T03 signed derivative orientation. |
| M03 | [Field](../formal/Volume/Field.lean) proves `step_correct`, `pipeline` and `rank_bound` for finite sequences. [Projection](../formal/Volume/Projection.lean) proves `resume`. [Bounds](../formal/Volume/Bounds.lean) proves `maximum_principle` for substochastic rows. [Example](../formal/Volume/Example.lean) discharges `heat_smooth`, `diffusion`, `pulse_valid`, `pulse_periodic` and `pulse_zero`. | R03–R04, T02–T04. Exact discrete claims only. Replay I/O is T11. |
| M03, periodic case | [Conservation](../formal/Volume/Conservation.lean) proves `next_sum`, `prev_sum`, `heat_total`, `periodic_step` and `periodic_total` for positive axis lengths. | R03–R05. T04 checks the total after both steps. No conservation assumption for zero exterior. |
| M04 | [Field](../formal/Volume/Field.lean) proves `readout`, `depth` and `tile`. [Projection](../formal/Volume/Projection.lean) proves `project_correct`, `projected_tile`, `project_terms` and `total` using ordered coordinates. | R05–R09. T02–T04 cover full small grids and selected large windows. Physical scaling and fractional-coordinate generation need T10. |
| M05 | [Field](../formal/Volume/Field.lean) proves `branches` for finite sums of readouts. | R04 and R05–R09. T03 checks separate derivative components at unit spacing. Assembling the Laplacian and changing spacing need T09. |
| M06 | `maximum_principle` concerns exact bounds. The [error discussion](mathematics.md) is a mathematical estimate, not a formal verification of interval or machine arithmetic. | Mesh enclosure contract and T04 containment. T16 must verify application propagation. |
| M07 | [Bounds](../formal/Volume/Bounds.lean) proves `coefficients`, `banks`, `dense_slots`, `schedule` and `payload_example`. [Projection](../formal/Volume/Projection.lean) proves `axis_bound`, `pass_bound`, `filter_publication` and `projection_publication`. | Scalar slots and tap counts under the stated schedules. Allocation overlap is source-reviewed. Actual context use is measured separately. |

The imported helper theorems and all acceptance declarations are
enumerated in the [axiom audit](../formal/Audit.lean). The [route
table](specialists.md) gives the input, operation and output for each
observed pin. No graph-plan or full-application reuse claim is made.

## Evidence

| ID | Verification | Result |
| --- | --- | --- |
| E01 | T01, Lean 4.36.0, clean `lake build` and `lake env lean Audit.lean` | Passed. [47 declarations](evidence/axioms.txt), digest `1799c0921aa64dd125f62275d6b0635c9c83646ee0aaa310f075104ac51ce4c6`. |
| E02 | T02–T05, `make -C reference check`, GCC and Clang, installed headers and static library | Passed. [Five fixtures](evidence/check.txt), 1,548 exact comparisons, 222 enclosure comparisons and isolated output refusal. Digest `682be071b8d7d275834c249926b9307c4cb5386462377b9481feccd2d24e1140`. |
| E03 | T02–T05, [bounded repeat](../README.md), GCC, one worker | Passed under 128 MiB address-space cap and 10 s timeout. One indicative process run took 0.20 s and peaked at 10,288 KiB RSS across all five fixtures. See E02 for its stdout. |
| E04 | GCC reference built with `CFLAGS="-O1 -g -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"`, `OUT=../build/sanitize` | Passed outside process tracing, leak detection enabled. Instrumentation covers the reference, not every instruction of the separately built library. |
| E05 | T02–T05 with the [checkout installation recipe](../README.md), serial Release build and a fresh prefix | Passed with the E02 output digest. |

A trial with a 4,294,967,295-unit ceiling refused the first mixed
fixture's tile. E02 records 387,843,343,422 charged units across the
successful mixed-zero trial under the wider cap. The cap is not a claim
about minimum admission or physical runtime.

| Claim | Disposition and boundary |
| --- | --- |
| C01 | Supported by derivation M07/E01. 8,589,934,592 dense entries divided by 18,432 supplied coefficients gives 466,033.78×. The 64 GiB versus 144 KiB calculation assumes eight bytes per slot on both sides. |
| C02 | Supported for T04 only. Two real interval passes on the 2048³ logical input met the specified observation checks. Mesh tracked 6,394,630 peak bytes on this build. No conventional 2048³ run was attempted. |
| C03 | Proposed only. End-to-end time, process-memory advantage and maximum feasible scale relative to both optimized comparators require T14 and independent reproduction. |

## Application traceability

Each row is mandatory and **planned**. The product defines acceptance
behavior and [the verification plan](verification.md) defines the checks.
The implementation owner must record the candidate, raw evidence and
individual pass, failure or blocked status before acceptance.

| Requirement | Computation or host duty | Tests |
| --- | --- | --- |
| F01 | Shared workflow, R01–R09 and reporting | T06, T07 |
| F02 | M01, R01, generator and file reader | T07, T08, T12, T15 |
| F03 | M02–M03, R02–R04, state and clock | T07, T08, T11 |
| F04 | M02, R02–R04, custom tap validation | T08, T12, T15 |
| F05 | M04, R06, R08–R09 and output order | T07, T10, T12 |
| F06 | M05, R04, R06, R08–R09 and host combinations | T09, T11, T16 |
| F07 | M04, R05–R09 and quadrature | T07, T10 |
| F08 | M04, R06, R08–R09 and host weights | T10, T16 |
| F09 | M03, replay, file contracts and previews | T11, T12, T15 |
| F10 | All routes and backend attribution | T06, T14, T16 |
| F11 | M07, limits and worker isolation | T07, T12, T14 |
| F12 | Public ownership and independent consumer | T12, T13 |
| F13 | Packaging, documentation and supported platforms | T06, T13, T15 |

## Findings and assignment

**Independent decision, 2026-12-31 — ready for owner review.** An
independent Astra Extra High reviewer checked the initial G1 package and
rechecked the four findings below against the revised documents and
E01–E02. No blocking findings remain. The reviewer used an isolated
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

**Assignment pending.** After the owner's explicit approval of a
snapshot, one dedicated Astra Extra High implementation agent owns only
`demonstrations/volume/`. Follow the [architecture](architecture.md),
complete F01–F13 and T06–T16 and preserve T01–T05 and their independent
oracles. No scope reduction, change to approved math, dependency or
comparison, Mesh library edit or unsupported success claim without a
recorded decision. Supply build and test results and a portable evidence
index. A fresh Astra Extra High reviewer must verify the candidate and
recheck corrections before the owner accepts it. Implementation permission
does not grant publication rights.
