# Structures specification and evidence record

[Project](../README.md) · [Requirement definitions](product.md) · [Operations and costs](operations.md) · [Theorems](proofs.md) · [Execution](specialists.md) · [Tests](verification.md)

**ST · G4 Mesh Structures.** Investigate structural changes under load
with complete recovery and a mandatory 601× reduction in repeated
correction arithmetic on the named bridge probe. This package defines
the application before implementation. No application candidate exists.

## Identity

GR4 uses Liam-Sango/Mesh `development` at
`901a2f9951897fe2abc451be94e1ccdb9ab973e4` for G0. The library source
and public headers are unchanged from the earlier framework and Mesh
pin `9fee3df7ca249d49d946bb1910a9eede53f4ab1f`.
The project retains the G0 mathematical completeness requirements and
the owner-selected order Structures, GPT, Analytics. Mesh 1.0.0 static Release,
all built-ins, v1 work accounting. The owner brief calls this project
Mesh Structures under its earlier G2 heading. That brief's engineering
workflow and 601× goal apply here. Keep all implementation work within
`demonstrations/structures/`. A05 defines the dependency and platform
boundary. Freeze an immutable commit outside the content it identifies.

## Coverage

All IDs carry the ST prefix. A feature can require multiple checks.
T01–09 and T21–22 are mandatory executed specification checks. T10–20 are planned
application acceptance checks. No product acceptance follows from a
passing reference. Mappings to individual Lean declarations and trust
boundaries are in [proofs](proofs.md). T21 additionally exercises F01, F05–09,
F11–14, F16–17 and F21. T22 adds the [connected decision
study](decisions.md) for F02–04, F08–14, F17 and F19. See [operations](operations.md) for the inverse
map, including the unprofitable small port.

| Requirements | Preserved behavior and route | Reference | Future application |
| --- | --- | --- | --- |
| F01–03 | Admissible geometry, materials, mass, sections, units. M01–03, R01 | T01–03, T07–09 | T11–13, T19 |
| F04–06 | Axial, bending, frame and torsional responses. M02–03, M07, R01–05 | T01–03, T07 | T10–13 |
| F07–08 | Assembly, support lift, independent interiors, original ordering. M03–06, R01–06 | T01–04, T07–08 | T10–15 |
| F09–10 | Point, distributed, self-weight, multiple load positions and combinations. M03, M08, R01–05, R07 | T01, T03, T07–08 | T11–12, T14–16 |
| F11–13 | Complete field and probe, reactions, balance, member and fibre observations. M02–07, R01–14 | T01–08 | T10–14, T16 |
| F14–16 | Individual and coupled edits, derivative and actual alternatives, stability, stale data and failures. M04–10, R01–14 | T01–09 | T10–17, T19 |
| F17 | Rank actual improvements and per-mass or cost variants. Validate the complete selection. M08–09, M14, R01 | T01, T08, T22 | T11, T14–16, T19 |
| F18–20 | Shape and reported values, checkpoint semantics, deterministic order. M07–09, A03–04, R01 | T01, T07–08 cover underlying calculations. Files and UI require application checks. | T11–12, T15–16, T19 |
| F21 | Count C01, account for setup and limits. M10–12, R01–15 | T01–09 | T11, T13–19 |
| F22 | C library, user workflow, builds and embedding. A01–05 | Installed Mesh reference and standalone proof build. No application ABI yet. | T10, T19–20 |

## Retained evidence

Follow [the README](../README.md) and T01–09 plus T21–22. All models and programs
are local original fixtures. Host Linux x86-64, Intel Core i7-1165G7,
one low-priority core. No accelerator. No network or external benchmark
data. Times of the verification harness are diagnostic only.

- **ST-E01 · T01 passed.** Lean 4.36.0 with bundled Std and pinned Lake.
  189 named theorems across 14 modules. [Trust report](evidence/axioms.txt)
  SHA-256 `654940db5474abba9a998fe2c649c1801a48b9603265f2f78322e9571a03120e`.
  No assumptions beyond the three permitted foundations.
- **ST-E02 · T02 passed.** [Flagship](evidence/flagship.txt) SHA-256
  `eeb31992dec333c6703b0ed0958c25434cf905a8cd28f2b34ebeed08e53c9157`.
  Python 3.14.4 fractions and the C band solver cross-check all 4,096
  cases. Exact certificate header digest
  `22139e2bbef73cc651ccc421435aee39075e83a0bc964988670b01972d43af24`,
  ordered rational check file digest
  `1b163cab4e8f59c07f89dc60e0f68ab8965225389c5eba507305216e6786e6c5`.
  Regenerate these two files with `make -s -C reference large`.
  The C harness runs R07, R10 and R11 on the actual reduced response,
  and R14 on every scalar. The separately prepared exact unit response
  is host work. Process and Mesh peaks have different scopes. The
  bounded GR4 GCC bridge run took 51.03 s and peaked at 7,952 KiB,
  excluding certificate generation and compilation.
- **ST-E03 · T03–09 passed.** [Small harness](evidence/check.txt)
  SHA-256 `20a99b9ea642e61d6399530e1de6c995601044bf73ea3ed8c6ec4b0efdfb22c0`.
  Reused one sparse factor for four RHS values. Verified the complete
  guided, beam, frame, local and coupled responses, 36 load/edit cases,
  singular and budget branches, hierarchy and interval control. Checked
  every direct and adjoint sensitivity against its finite alternative,
  rotated spatial work and reactions, signed stress recovery and ties.
  Inserting the T08 link invalidated both cached entries at equal
  local keys. Full recovery matched independent cuts. Removing it
  rebuilt both entries. GCC 15.2.0, Clang 21.1.8 and GCC ASan/UBSan
  reference builds agree.
  Leak detection disabled under tracing. Static Mesh was uninstrumented.
  The bounded small GCC process took 0.01 s and peaked at 7,920 KiB.
- **ST-E04 · Original clean replay passed at `c2acfe5`.** A separate temporary copy outside
  the repository used the installed static library. Rebuilt the Lean
  package and both references. Both C captures were identical across
  the stated compilers and reference sanitizers. The bounded GCC bridge
  process took 35.70 s and peaked at 8,132 KiB, excluding generation
  and compilation. The run includes checking all exact fractions and
  the independent band comparison. These numbers describe the harness.

- **ST-E05 · T21 passed.** [Connected calculations](evidence/pipeline.txt)
  SHA-256 `8580e74b9d74f8046e1824d7c325628605866d0cbddf34bb0b5cb9538e830ee0`.
  Verified the T07 axes, signed pivot elimination, computed R05 to R07
  translation at 4,096 settings, coupled R05 to R08 and R09 corrections
  and the vector contraction bound. GCC, Clang and reference ASan/UBSan
  agree under the E03 build conditions. Bounded GR4 GCC run took 0.06 s and
  peaked at 8,068 KiB on this host.

- **ST-E06 · T22 passed.** [Replayed ranking](evidence/decisions.txt)
  SHA-256 `7be0af83d415643eb7c5facd56b727636ad20dab642e723112a8e8cea3a85f4e`.
  Physical properties, weighted loads, all nine objective orders,
  stale rejection and restoration passed GCC, Clang and reference
  ASan/UBSan under E03 conditions. At revision 7 the old A and L
  proposals failed the new selection checks. L's rebuilt gain was
  zero. The named path applied B, W and N, preserving B's distinct
  material and allowing negative and zero gain. Missing, ineligible
  and stale IDs incurred no solve. Bounded GCC took 0.07 s and peaked
  at 8,024 KiB.

| Claim | Disposition |
| --- | --- |
| Preservation | Supported for the formal contracts with their explicit premises and fixed calculations. The complete user program requires separate verification. |
| C01 | Required and supported for M11–12. Derived lower bound 95,150,080 / 57,344 on the actual assembled pattern, over 1,659×. No claim about every solver, full-field cost or elapsed time. |
| C02 | Proposed. T18 must test the practical baseline including setup, required output, protected elapsed and throughput. |
| C03 | Proposed. One successful size gives no matched maximum. T17 required. |
| C04 | Supported on T08 for six of sixteen local table uses and eight leaf builds in the nested investigation. The separate link branch has zero hits and a fresh full solve. Measure full application reuse separately. |

## Handoff condition

This package requires independent Astra specification review at Extra
High before assignment. The owner must approve a named snapshot and
all G1–G6 specifications must complete review before application work.
One dedicated Astra engineer at Extra High will own this directory.
Deliver F01–22, A01–05 and T10–20, retain T01–09, T21–22 and all fixed physical,
precision, arithmetic and comparison requirements. Bring any infeasible
obligation, dependency or proposed change to the owner with reproducible
evidence. A separate fresh Astra reviewer at Extra High must verify the
result after implementation. This handoff grants no permission to start
the application, merge, push or publish.

## GR4 corrections and recheck

The two blocking findings apply to the package at
`6a651cfbe7f21d2ecd98d6236577bf18cd40ece5`. The G4 specification
author revised the proofs, C witnesses and operation mappings. Clean
T01 and the four reference runs passed with the shared installed
static library. The GR8 decision below covers the independent recheck.

| Finding | Expected versus observed | Correction and evidence |
| --- | --- | --- |
| ST-GR4-01 · F17, F19, A03, O12, O14, O16 | Revision-only acceptance could apply A after tighter caps or L after its gain fell from $9/2$ to zero. Both must be refused before a solve. | Validate study inputs before ranking and the complete order before acceptance. [M14](decisions.md), T01/E01 and T22/E06 cover unchanged revision, replay and neutral ties. |
| ST-GR4-02 · F07, F14, C04, O06, O14 | A supplied joined matrix bypassed invalidation. Reusing the split at $(6,2)$ leaves residual $(0,-4/5,4/5)$. | Scatter the link into the live model, detect coupling, retire the split and recompute. [M11](mathematics.md), T01/E01 and T08/E03 check coverage, all three coordinates and cold removal. |

Prior captures remain in the base revision. Their SHA-256 digests are
E01 `135c9bf2576028be954f52cdca66135146bd994bc3e455824b77bb48d7a4e86c`,
E03 `0a2e64ffb223878bc57a26210a39952dd70a935f89f9a9e7143bc9a9e02152a7`
and E06 `c9bdcef5c4caa9361e580ffe917f7ca1e9404120cb015745bfc8b99a0b75daa9`.
The GR4 reruns reproduced E02, its two generated file digests and E05
unchanged. C01 retains its repeated arithmetic boundary.

## GR8 follow-up on named decisions

**ST-GR4-03 · F17, A02–03, O12, O16.** The independent review of
`00a87c7cc036d8bfbaab3ba6bbb26713f942af35` identified a blocking
coverage gap. The interface allowed a named eligible choice but T22
and the Lean selection law covered only automatic acceptance. The G4
specification author added the [M14](decisions.md) named search,
freshness and eligibility proofs, cost comparison and connected C
checks. A03 distinguishes `accept best` from `accept id best` when
the literal ID is `best`. T19 retains the command and typed API tests.

The earlier E01 and E06 captures remain in that revision with SHA-256
`46426ef7e648e6f610ffb9bb062df580da28136a01a2feff16dd2adb24907781` and
`f048afb8868da4b5264591c1b84cfda4baa2fa729728f5cd8d4ec9b087cf0755`.
The clean T01 build and audit passed. T22 matched across GCC, Clang and
GCC ASan/UBSan. Unchanged T02–09 and T21 retain the GR4 captures.

## GR8 independent decision · 2027-01-02

**Ready** for the G4 specification at
`6b58626ba11585993f9360c9cf8fa2c785aa7b8b`. Independent Astra at
Extra High rebuilt the proofs and T22 from a clean export. The
189 Lean reports, named decisions and bounded T22 run matched E01
and E06. The same reviewer checked T02–09 and T21 on the unchanged
paths at `41802fe`, including all 4,096 certificate fractions.
The review used GCC 15.2 and the shared static Mesh installation.

The first T02 bridge repeat timed out after 150.03 s on a contended
core with 29.31 CPU seconds used. A diagnostic with a CPU limit alone
matched E02 in 210.17 s elapsed and 47.10 CPU seconds. The independent
rerun under the original 150 s wall and 192 MiB limits passed on
another core in 68.62 s, using 8,016 KiB peak RSS. The diagnostic
does not count towards acceptance.

The reviewer counted 39 ID comparisons and 60 solves in T22. A
separate review driver tried 26 IDs on nine rankings, confirming
63 successful selections, 171 missing or ineligible choices, 702
stale refusals and two empty-order refusals. This closes ST-GR4-01–03.
C01 remains a comparison of repeated probe arithmetic after setup.

## Historical independent review of the operation inventory

**Ready for an owner decision, 2026-12-31.** An independent Astra
reviewer at Extra High requested changes to
`9704586e06946ede43d161f712396916405ac519`. The specification authors
resolved the five blocking findings below. The reviewer rechecked
`ca7614c47761d4c871677f2920155d65060a218c` and the clarifications
to R01, R14, R15 and the historical review note. No blocker remained.

| Finding | Required correction and independent recheck |
| --- | --- |
| ST-REV-01 · O02–12 | Recovery, corrections, differentiation and envelopes consumed expected intermediates. The revised checks pass exported Mesh results forward. The hierarchy computes exact gains from the reduced equations. |
| ST-REV-02 · O01, O03, O12, O14, O16 | Connect physical data, combined loads, actual scores, eligibility, ordered ties, acceptance and replay. The reviewer independently reproduced ten solved alternatives and all nine T22 orders. |
| ST-REV-03 · O13 | Construct the root bracket, refine an unresolved comparison, check both denominator signs and refuse zero crossings. The reviewer verified T09 and T21. M10 states the rational proof boundary. |
| ST-REV-04 · F01, F07, F17, F22 | Specify axes on trusses, stress with no fibres, rank and coding requirements. T21 checks a pivot swap, rank loss and a lifted null mode. |
| ST-REV-05 · O04–09, O15 | Count the extra R04 multiply, recondensation, setup and recovery. The reviewer confirmed the prepared result, the separate 11.61× field schedule and the small loss at 73,787 versus 73,728 operations. |

On a clean export using the shared static Mesh installation the reviewer
reproduced all 174 audited theorems, the certificate and ordered check
file digests, and all four GCC captures. The authors also checked GCC,
Clang and GCC ASan/UBSan. The reviewer did not repeat the second compiler
or sanitizer runs. C01 is a repeated arithmetic result. Cold time,
throughput and process capacity remain application tests.

## Historical independent specification review

The following verdict and digest instructions apply only to the earlier
package at `c2acfe59708acd8165a50a4310071ea2b3fa7655`. The expanded package has a separate review. An independent Astra reviewer
at Extra High evaluated the original engineering brief, G0 and snapshot
`f29df99356c0e2ec70b4d024666a326f923b97b17bd46068a3156867408d0ef2`.
The verdict was changes required. The specification author owned all
six blockers. The reviewer checked the corrections on
`8afb84d3bf0331d8728200bb839559402f0420329156af32f45f18e89b8d66be`
and flagged one remaining rational premise in B03. The final review
covers `6683baf681c1b0303cd9a14f696e1c7ada1c4d4df65fd6421326c345153940e4`.

| ID and requirements | Finding | Resolution and recheck |
| --- | --- | --- |
| ST-B01 · F15, M08, T05, T07 | One switch derivative did not establish all parameter changes. | Coefficient, lift, readout and finite-change identities. Seven independent direct, adjoint and finite checks on a nonunit frame with gravity and prescribed translation. |
| ST-B02 · F05–06, F12–13, M02–03, M07, T07 | Local tip calculations omitted rotated recovery and global checks. | Signed physical tip scaling, force and moment tests by rigid motions, rotated 3D assembly, both bending planes, torque, midspan fibres and work. |
| ST-B03 · M10, T09 | A rational root could not witness an irrational length. Signed interval propagation was incomplete. | The order cut brackets both roots. Four corners and signed endpoint tests cover interval operations. The final `oblique_pair` proves a polynomial identity at every rational endpoint without assuming a rational inverse length. Unit E and A fix both stresses. T09 recovers stresses and encloses both applied forces. |
| ST-B04 · F01–03, F08–10, M11, T10–12 | The guided matrix alone could not determine physical results. | M11 fixes coordinates, joints, moduli, areas, density, axes, restraints, link, prescribed motion, load cases and membership edits. |
| ST-B05 · F10, F17, T08 | Checking one maximum missed tied extrema and candidate eligibility. | T08 checks all six maxima, both minima, caps, denominator signs and failed alternatives. `eligible` and `tied_maxima` cover the complete filtered list. |
| ST-B06 · A03–04, T11, T14 | Repeating full models in checkpoints could exceed the file budget. | Save a deterministic recipe for generated candidates. Retain all requested answers and stream additional independent validation fields under separate accounting. |

The reviewer used a separate clean copy on the shared Linux host and
the same static Mesh installation. Independent reverse-order exact
elimination reproduced the base, solved the edited systems at codes
0, 2047 and 4095 directly, and verified the 4,096 distinct responses
using the independently assembled flexibility. Inspection of S27 and
the original assembled pattern confirmed the repeated operation counts
in M12. The reviewer reproduced the GCC bridge capture and certificate
digests. The final recheck used the unchanged bridge calculation
and evidence, a clean Lean build of the intermediate revision followed
by rebuilding the changed module and entry point, and the revised
small C capture under GCC, Clang and GCC ASan/UBSan. All 129 named
theorems matched the index, audit and trust capture. The reviewer
confirmed all six findings resolved.

The review covers the specification, formal contracts and fixed
references. Owner approval, application work and acceptance measurements
remain separate.

To reproduce the reviewed digest, omit this final section and the blank
line immediately before its heading. Preserve the preceding newline.
Use GNU tools at the root of a clean copy of this project.

```sh
find . -name .lake -prune -o -name build -prune -o -type f -print0 |
  LC_ALL=C sort -z | xargs -0 sha256sum | sha256sum
```
