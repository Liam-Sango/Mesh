# G3 specification and evidence record

[Project](../README.md) · [Operations](operations.md) · [Acceptance](verification.md) · [Theorems](proofs.md)

**Mesh Inference, IN.** Investigate exact probabilities, the most
probable explanation, reliability and changes in risk as observations
and mechanisms change. Specification and executable reference only.
No application candidate has been assigned.

## Identity

Use `Liam-Sango/Mesh` revision `901a2f9951897fe2abc451be94e1ccdb9ab973e4`,
Mesh 1.0.0 with all built-ins, static Release and v1 accounting. The
framework is `demonstrations/framework/` at
the same revision. E01–03 used Mesh at
`92008130a1eb6cc5c4d55c3a468fef0f7d0df285` and the framework at
`45edc52466cd9f0dda48f5cdee3761c3a3bee8f4`. Keep the immutable handoff
commit outside the files it identifies. Everything for this package
is under `demonstrations/inference/`. The [architecture](architecture.md)
sets supported platforms, formats, build modes, dependencies and resource
ceilings. Only the reference and formal package are implemented.

## Requirement coverage

IDs below use the IN prefix. [Product](product.md) defines F01–16,
[mathematics](mathematics.md) M01–09 and [specialists](specialists.md)
R01–15. [Proofs](proofs.md) maps each formal claim to declarations,
assumptions, inputs and routes. [Verification](verification.md) defines
all T IDs, commands, controls, matching rules and limits. The coverage table below includes T01–08 and T24. The
[operation index](operations.md) links T23 and the expanded T01 to
all applicable rows and identifies the remaining engineering tasks. All application tests T09–22
are **planned**.

| Requirement | Observable criterion and route | Specification evidence | Application checks |
| --- | --- | --- | --- |
| F01–03 | Preserve original joint, validate CPTs, factor scopes, DAG and editable records. M01–04, R01–07, R10 | T01–03, T05–06 on supplied models | T09–13, T15, T19 |
| F04 | Domain, ordering and row identity. M01, M09, R01–04, R11 | T01–02, T05 ternary and tied rows, T24 state labels | T11–13 |
| F05 | Slot replacement, retraction, zero mass and recovery. M02, M05, R06–08, R12 | T01, T04, T07, T24 | T09–10, T12, T14, T16 |
| F06–07 | Ordered joint and conditional queries. M01–04, R05–11 | T01–05, T07, T24 | T09–14, T18 |
| F08 | Globally optimal complete assignment and ties. M06, R13 | T01–03, host maxima and pinned weights | T09–10, T12, T21 |
| F09–10 | Event probabilities, scores, exact candidate changes. M02, M07–08, R08–09, R14 | T01, T03–05 | T09–12, T15 |
| F11 | Reuse unchanged regions, invalidate affected observations. M05, R12 | T01, T04 | T10, T14, T22 |
| F12 | Require a new certificate after structural changes. M03–05, R01–05 | T01, T05–06, T08 and T24 controls | T11, T13–16 |
| F13–14 | Correct visualization labels, checkpoint and trace. M05, R14 | T01 mathematical observations only | T10, T16, T19 |
| F15 | Report capacity, accuracy, time, memory and limitations. M09, R01–15 | T01–08 counts and counters only | T09–11, T17–18, T21–22 |
| F16 | A01–05 library lifecycle, builds, docs and independent embedding | Exported reference uses installed Mesh. ABI, file and platform behavior require integration tests | T16, T19–20 |

## GR3 · Current evidence and review scope

**IN-O06 / IN-F06–07.** At `6a651cf` the S53 scalar comparison stopped
before division. T23 now reads and normalizes live cutset totals and
masked cells, including impossible evidence and a pin inside the cut.
T03 takes the winning S52 weight and actual T04 evidence numerator.
The three regression programs remain independent of any application.

- **IN-E08 · T01 passed.** Clean Lean 4.36.0, 190 checked declarations
  including `conditioned_readout`. E06 prefix retained.
  [Audit](evidence/axioms.txt) SHA-256
  `1cb5296ebfaa10524c283f0c6998384bde0470c9a6fb1f18f047c795ceb64062`.
- **IN-E09 · T02–08, T23–24 passed.** [Operations](evidence/operations.txt)
  SHA-256 `437b319537f3e749200147d89b3af374f880d32e4dbc9611a0cb835ca82008a3`
  supersedes E05. E02 and E07 remain byte-identical. Reproduce with
  the README commands. GCC 15.2, Clang 21.1.8, bounded GCC repeats
  and GCC ASan/UBSan clients all matched on Linux with installed
  static Mesh. Leak detection off. The three bounded processes peaked
  at 8,212, 7,936 and 8,112 KiB in check, operations and migration order.

### GR8 independent decision · 2027-01-02

**Ready** for the G3 specification at
`aefc13e27a730da1647e3b59beab2b8121b3a9d0`. Independent Astra at
Extra High reproduced 190 Lean reports and E02, E07 and E09 from
the clean `00a87c7` export. Bounded GCC 15.2 and ASan/UBSan client
repeats matched on the shared Linux host with leak detection off
and the static library uninstrumented. Independent rational checks
recovered the zero-mass refusal, the cut singleton with mass 768
and probabilities $2/3,1/3$, and the posterior $8192/26273$.
This closes the IN-O06 readout gap.

The reviewer also found that the workspace ledger missed the largest
two-row residual bag. The author corrected it to 11 sweep cells,
nine upward cells and 18 indices. The reviewer rechecked those
allocations and the O09 pin cost of 2,416 units per job. The
$2^{57}/224$ ratio concerns input slots only.

## Evidence

Reproduce from the project root with the [README](../README.md) and
T01–08 instructions. All data is generated deterministically by the
project. The host for this capture was Linux x86-64, Intel Core i7-1165G7,
one low-priority CPU. Rebuilt Mesh from the stated revision and installed
it under the ignored build directory.

- **IN-E01 · T01 passed.** [Trust report](evidence/axioms.txt), SHA-256
  `f8038dc4f302764a26a2b6c8b16a9daf94b52827eb0f2f26e287446752cf06b4`.
  This historical digest covers the first 137 lines of the expanded report.
  Clean Lean 4.36.0 and Lake build. All 137 named theorems in 16
  modules audited. Only the allowed foundations in T01.
- **IN-E02 · T02–08 passed.** [Capture](evidence/check.txt), SHA-256
  `5762d56b24ad3b6cef6e83f8f51e8a5cc42bb6614c7f3e24d5a6132fea9254e0`.
  GCC 15.2.0 and Clang 21.1.8, `-O2 -Werror` plus the Makefile flags.
  Exact matches including the independent enumeration, four- and 57-axis maxima,
  signed scores and soft evidence, zero branch, regional update stream, redundancy,
  widths, disconnected bags, refusal and recovery. R02–11 were pinned
  or imported as documented. R12–13 used host operations. No implicit
  conversions, plan or hidden fallback.
- **IN-E03 · Reproduction passed.** Separate clean copies of `formal/`
  and `reference/` excluding the build and Lake cache. Both compilers
  and a GCC reference ASan/UBSan build with `ASAN_OPTIONS=detect_leaks=0`
  matched E02. The installed static library itself was uninstrumented.
  Context live bytes returned to entry and both contexts closed.
  The bounded GCC command in T02 took 0.12 s and peaked at 7,852 KiB.
  This is a single combined regression check, without a timing verdict.

| Claim | Status and boundary |
| --- | --- |
| Preservation | Supported for the mathematical model under the declared invariants, plus the specific reference inputs. Whole-application behavior remains planned. |
| C01 | Supported, derived for Radial57. $2^{57}/224$ coefficient ratio, 1 EiB and 1,792 bytes at equal eight-byte width. R05 has 444 logical cache cells plus two root slots per channel. E02 observed a base context peak of 87,404 bytes in exact Q. |
| C02 | Proposed. Complete cold elapsed, prepared elapsed, throughput and process-memory comparisons still require T21. |
| C03 | Proposed. E02 reached 1,024 variables with a remote observation. T18 matched capacity is unknown. No maximum inferred. |
| C04 | Supported on T04 for 57 reused regional tables out of 72 uses including initialization. No inference about time saved. |

## Assignment

Assignment requires independent specification review and a named
owner-approved snapshot. Only after all six specification packages have completed
review and the owner explicitly authorizes implementation, assign one
Astra engineer at Extra High this directory alone. Deliver F01–16,
A01–05 and T09–22. Retain all reference checks, original exact law,
controls and comparator decisions. Return any proposed dependency,
library, measurement, workload or mathematical change for an explicit
decision. Keep verification limitations visible. Require a separate
fresh Astra reviewer at Extra High to reproduce the complete application
before acceptance. This record authorizes no merge, push or publication.

## Revised specification checks

E04–05 refer to `702542155e6f12db209bb62183081861a66667b6`.
Use the first 178 lines of the expanded audit to reproduce E04.

- **IN-E04 · T01 passed.** [Trust report](evidence/axioms.txt), SHA-256
  `bd78a23b87aa4917cc643ea7229616606a54d930d12311145659b9b6276518c3`.
  Clean Lean 4.36.0, Lake 5.0.0-src+611c117 and bundled Std, 46 build
  jobs. Compared sorted named theorems to the audit entries. All 178
  declarations in 21 modules were covered and only T01 foundations occur.
- **IN-E05 · T02–08 and T23 passed.** historical capture at `6a651cf`,
  SHA-256 `1680f2d7e34550f4d7501700e161154356559f7abfacd68df43f4d2f9b9bdf91`.
  E02 reproduced byte for byte, including the Radial57 headline. In an
  exported copy under a temporary directory, GCC 15.2.0, Clang 21.1.8
  and GCC ASan plus UBSan reproduced both captures against installed
  static Mesh 1.0.0. Same sanitizer limitations as E03. Bounded GCC
  reruns of `check` and `operations` took 0.23 s and 0.01 s with process
  peaks 8,116 and 8,028 KiB respectively. These are diagnostic results,
  separate from the context counters and all application claims.

- **IN-E06 · T01 passed after corrections.** [Extended audit](evidence/axioms.txt),
  SHA-256 `fb2cfb9e17996ff405396e968b1b6af837dbb7c073a9c5437df578ad17f42648`.
  Clean Lean 4.36.0, Lake 5.0.0-src+611c117, 48 build jobs. All 189
  declarations in 22 modules matched the audit. E04 prefix unchanged.
  The 11 new theorems use only T01 foundations.
- **IN-E07 · T24 passed.** [Label and mass capture](evidence/migration.txt),
  SHA-256 `bad78bf3a16ba32f951cfdb5890932200038e35f73b10664cf0b4821a6d4f6ac`.
  In a clean reference copy, GCC 15.2.0, Clang 21.1.8 and GCC with
  ASan and UBSan reproduced T24 and the unchanged E02 and E05 captures.
  Static Release Mesh 1.0.0, same instrumentation boundary as E03.
  A separate T24 run with `ASAN_OPTIONS=detect_leaks=1` outside tracing
  matched the capture. Bounded GCC measurements for `migration`, `check`
  and `operations` were respectively 0.02 s and 8,080 KiB, 0.24 s
  and 8,256 KiB, 0.04 s and 8,120 KiB. The T24 context peaked at
  8,640 bytes. These combined diagnostic runs imply no timing advantage.

Use the [README](../README.md) commands for the C targets and the
[verification protocol](verification.md) for the bounded and instrumented
variants. For E04–07 copy only `formal/` without `.lake/` and `reference/`
into a clean directory. Set `PKG_CONFIG_PATH` to the installed package
directory and `LEAN_NUM_THREADS=1`. Run each build and test serially on
one low-priority CPU. Check theorem coverage from the exported root.

```sh
sed -n 's/^theorem \([^ ]*\).*/#print axioms Inference.\1/p' formal/Inference/*.lean | sort > build/wanted
grep '^#print axioms' formal/Audit.lean | sort > build/actual
diff -u build/wanted build/actual
```

| Finding | Revision and impact | Author correction | Recheck |
| --- | --- | --- | --- |
| G3-R1 | Original G3 lacked complete evidence for operations across bags, edits and decisions. Blocks revised handoff. | T23 and E04–05 exercise O01–12 with independent comparisons, including ties, impossible evidence and topology changes. | Verified on recheck |
| G3-R2 | Original G3 lacked a comparative operation ledger. Blocks revised handoff. | O13, Work proofs and T23 expose storage, intermediates, work and unfavorable cases. | Verified on recheck |
| IN-O04 · M02 | The earlier fixtures did not exercise division by a nonunit base mass. | E06–07, T24. Divide independent R06 exports to get 29/20. Check the separate subset posterior 17/29 and zero-likelihood branch. | Verified on recheck |
| IN-O08 · A03 | Earlier edits retained a hard observation but did not migrate a soft vector through a permutation of state labels. | E06–07, T24. Validate labels, migrate all components, check all active rows, reject five edits and recover unchanged results. | Verified on recheck |

**Ready for an owner decision, 2026-12-31.** An independent Astra
reviewer at Extra High requested changes to
`702542155e6f12db209bb62183081861a66667b6`. The specification authors
resolved the two remaining gaps in T24 at
`04e813330326811eaea5d1d1ebdabb3158d9c827`. The reviewer verified
both corrections on a clean export using the shared host and installed
static Mesh 1.0.0. All 189 Lean declarations and all three GCC 15.2.0
captures matched E06 and E02, E05, E07 respectively, including bounded
C reruns. The independent recheck used GCC. The wider compiler and
instrumentation checks for this revision were performed by the authors.

In particular the actual masses $10/3$ and $29/6$ gave $29/20$ before
and after relabeling. Positional reuse would give $22/6$ for the
second mass. The reviewer confirmed the event probability $17/29$,
the five rollback checks, the zero evidence case and the 88 versus 142
arithmetic comparison. No blocking findings remain.
No application work authorized.

## Historical independent specification review

**Ready for specification handoff, 2026-12-31.** An independent Astra
reviewer at Extra High assessed the original package
`f01543b0fc318a1fb0c3cbdec76224db361eac73ea7a1652228be265450a3c40`.
The specification author resolved the findings below. The reviewer
rechecked the revised package
`7a06e7aefc5d4eaee8961457aeddaea9be94c333de05fa883305356ab2f39c52`
and reported no remaining blockers.

| ID and requirement | Original finding | Author correction independently verified |
| --- | --- | --- |
| IN-SR01 · F09–11, M07 | Proof blocker. The pair algebra expanded its own terms without establishing the scored answer over the original worlds. | `signed_result`, `score_mean` and `score_sequence` connect validated schedules to those worlds and ordered reads. T02 checks negative scores and likelihood edits. R08 requires complete scored preparation on changes. |
| IN-SR02 · F05, F11, A03 | Reproduction blocker. T04 states 6 and 7 differ in two slots. Separate commands would expose a different intermediate state. | Atomic replacement and patch commands define validation, rollback, dirty sets and a single cursor step. T04 and T14 specify successful and rejected batches. |
| IN-SR03 · F15, M09 | Accounting error. The logical count omitted two allocated root slots from the native cache. | `root_slots` and `radial_allocation` confirm 446 cells without statistics and 892 with one. The reviewer checked S52 allocation. The coefficient count is independent. |
| IN-SR04 · F01, F08, F15 | Proof coverage blocker. Positive mass needed to imply an attainable positive optimum. The silent sum reduction could not justify a complete explanation. The normalization and resource arguments needed explicit bounds. | `explain_possible`, `full_explanation`, `bayes_normalized` and the Allocation bounds cover these obligations. T03 checks both root-conditioned winners. The full optimum has posterior $8192/26273$. |

The reviewer used a clean copy on the shared Linux host and the same
installed static library. The Lean build and all 137 trust entries
matched E01. GCC, Clang and GCC ASan with UBSan reproduced E02 byte
for byte under the instrumentation limits of E03. The bounded GCC run
took 0.11 s and peaked at 8,172 KiB. Independent exact calculations
confirmed the signed and soft evidence checks, the nine posteriors,
57 regional hits and the full explanation. These are specification
checks only. Application approval, implementation, cross-platform
verification and comparative performance remain open.

To reproduce the historical digest at `9270c643a50a0460aa897e49221144b9eaa373c6`, omit
this final review section including the blank line before its heading.
Keep the preceding newline. From that copy's root use GNU tools.

```sh
find . -name .lake -prune -o -name build -prune -o -type f -print0 |
  LC_ALL=C sort -z | xargs -0 sha256sum | sha256sum
```
