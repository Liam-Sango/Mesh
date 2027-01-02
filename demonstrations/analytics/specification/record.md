# Mesh Analytics · G6 decision record

G6 specifies editable analytical queries preserving every record and
the complete ordered observation sequence. This directory contains
the specification, Lean proofs and bounded C witnesses. The GR6
corrections passed independent recheck. The 2027-01-01 review
applies to its named historical revision only. Owner approval,
application assignment, integration and publication remain pending.

| Identity | Decision |
| --- | --- |
| Contract | Stage G0 in `demonstrations/framework` at `901a2f9951897fe2abc451be94e1ccdb9ab973e4`. The decisions needed for export are restated locally. |
| GR6 source | Corrections to `6a651cfbe7f21d2ecd98d6236577bf18cd40ece5` on `development`. The containing revision identifies the updated sources. Earlier evidence remains in the original revision. |
| Baseline | `development` at `e105e33c2fe53c4991a7b5c980d87b3ed2ea28f5`. Mesh 1.0.0 source and headers last changed at `c76bc9d2043ff6d7c03d28a6e1cda6d357a746d8`. All built-ins, CMake Release, static, testing, examples and benchmarks off, no experimental model. |
| Environment | x86-64 Linux, GCC 15.2.0, Clang 21.1.8, Lean 4.36.0 and bundled Std, no external Lean dependencies. Project and included data MIT. |
| Scope | [Product F01–24 and A–E](product.md), [engineering contract](architecture.md), [mathematics M01–16](mathematics.md) including [relations](relations.md) and [scenarios](scenarios.md). |
| Trace | [O01–25, reverse feature map and cost ledger](operations.md), [proof declarations](proofs.md), [routes R0–10](specialists.md), [T0–9 and commands](verification.md). All application tests T6–9 planned. |

## Evidence index

The commit identifies all source and configuration files. The
[manifest](evidence/SHA256SUMS) identifies inputs and retained output
independently. Paths start at the project root. The verification recipe
defines the command, envelope, data and exact acceptance rule for each.

| ID | Check | Observed in the specification reference |
| --- | --- | --- |
| E0 | [Build](evidence/build.txt) and [trust audit](evidence/axioms.txt) | T0 passed. Eight modules and all 174 named theorems. |
| E1 | [records](evidence/records.txt) | T1 passed. All three joined groups, 4/7, [−12,10], ID split and merge, rejected same-age cache, transactional reload, 17 tax settings at three cutoffs. Nullable cache and AVG comparison cases below. Actual activity 352 records, 260 payloads. |
| E2 | [joins](evidence/joins.txt) | T2 passed. Tiny tuple frequencies agree. Four S14 endpoints agree with one billion matches, product sum 191,998,859,783. |
| E3 | [scenarios](evidence/scenarios.txt) | T3 passed. Price total 23,999,880,000, tangent sum 72,000,000, tick 5 and three inverse refusals. Exact fractional covariance. |
| E4 | [routes](evidence/routes.txt) | T4 passed. S15, S33 and S60 agree before and after restriction. One-byte cap refused cleanly. |
| E5 | [flagship](evidence/flagship.txt) | T5 passed. 291,600,000 eligible rows, tariff numerator 10,140,565,381,440,000. Last net 3,291,804,504,736,000. 1,000 price pairs, 10,000 corrections and full final membership checked. Separate G=100 sparse run gives last net 15,148,714,240,000. |
| E6 | [Process envelope](evidence/process.txt) | GCC references passed. Largest combined reference peak 53,804 KiB on this host. Plain Clang clients and GCC ASan/UBSan clients reproduced all five stdout files. Mesh itself was an uninstrumented static release build. Leak detection disabled. |

## Claim decisions at author check

| Claim | Scope | Disposition |
| --- | --- | --- |
| Preservation | Exact slot, typed value, query, decision, correction and readout laws within M01–15. Full C implementation remains outside the theorem. | Passed T0–5. Product acceptance planned. |
| C01 | 20,480,000,000 versus 6,400,000 bytes, equal 64-byte payloads, Retail320 only | Mandatory **3,200×** passed by derivation and E5. M05 accounts for counts, membership and the 2,800× alternate boundary. |
| C02 | Direct versus 160-class tariff evaluations, 256 settings | Supported derived count after preparation. E5 checks all values. |
| C03–05 | Aggregate pair sums, incremental maintenance, compiled price work | Supported for the separate schedules in O18, O13, O15. No measured speed ratio. |
| Application memory and capacity | Process peaks and largest validated size under common limits | Proposed. T8 planned. |
| Elapsed and throughput | Separate paired cold and prepared bounds on each T7 workload | Unverified. T7 planned. No database engine performance conclusion. |

## Independent findings and corrections

On 2027-01-01 a non-author Astra reviewer at Extra High returned
**changes required** on `7b0e7a0cff301cb3967845eb9ab9403460eb2f1a`.
The reviewer exported the commit separately, regenerated the activity
file, verified the ten original checksums, all 148 initial theorem
reports and five GCC outputs, and independently recomputed Retail320
and the join. The initial snapshot and its evidence remain in local
Git. The author owns the following corrections. Independent recheck is
recorded against the subsequent source revision.

| Finding | Severity, affected operation and contrary observation | Correction and regression evidence |
| --- | --- | --- |
| G6-R1 | Blocking F03/F18 O14. Reloading another table of the same age returned the previous total. Author reproduced 3 instead of 5, reviewer 25 instead of 99. | Cache identity includes live store and a fresh local incarnation. E1 rejects both cross-store and same-age tokens. S `on_restore` covers even equal ages. |
| G6-R2 | Blocking F02 O01. A negative present category passed the CSV reader. | Require nonnegative key or NULL. E1 also rejects missing quantity, missing day and invalid Boolean. Check all decoded slots against saved raw input. |
| G6-R3 | Blocking F09/F14 O12. The tax path conflated an absent taxable basis with zero. | Track positive present count, return NULL on empty and all-missing projections and zero on known zero. E1 repeats all cutoffs and rates. T `nullable_tax` proves the branch. |
| G6-R4 | Blocking E O17. The rounded inverse refusal did not exercise a derivative request. | E3 tests four forbidden requests with explicit reason and no output before the admitted sweep. P `guarded` and `refused` establish the branch. |
| G6-R5 | Clarification M01–02/M13 and T8. A bag alone loses slot order. The sparse SQL report needs defined behavior on missing bins. | S `initial`, `recover`, `advance` and `readout` now explicitly take the retained directory into account. M06 and T8 distinguish absent SQL groups and internal zeros. E6 identifies the instrumented compiler. |

## Independent recheck · 2027-01-01

**Ready for specification handoff** at
`4c2d642470973ca93b2c7a3434dee75c2c0e447d` under G0
`9fee3df7ca249d49d946bb1910a9eede53f4ab1f`. The same independent
Astra reviewer at Extra High, with no implementation role, closed
G6-R1 through G6-R5. The reviewer inspected a fresh export without
modifying the checkout. This decision entry follows the reviewed
commit so that it can identify that commit exactly.

* T0 passed all ten manifest entries and 157 Lean audits. Only the
  three allowed foundations appeared. Stored-directory entry, recovery,
  step and readout now include the retained references.
* T1–5 passed under GCC 15.2. Plain Clang 21.1.8 and GCC ASan/UBSan
  also passed on the two changed clients, `records` and `scenarios`.
  All nine stdout captures matched the retained evidence byte for byte.
  The reviewer used a separate export on the shared host and the same
  installed static Mesh 1.0.0. The library itself was uninstrumented
  and leak detection was disabled.
* The reviewer retested the 25-cent token after restoring a same-age
  99-cent snapshot and the invalid −5 category. Both were rejected.
  Empty and missing tax bases remained NULL, a known zero remained
  numeric and all four unsupported derivative cases withheld output
  with their specified reason. The T8 empty-bin distinction was checked.
* Independent arithmetic reproduced C01, the retail totals and
  the 191,998,859,783 joined product sum. The reviewer's timed Make
  invocation for the flagship used 17.18 CPU seconds and 53,948 KiB
  peak. This is a separate reproduction envelope. It includes Make
  and cannot be used as an application performance comparison.

## GR6 author corrections · 2027-01-02

The specification author addressed these findings against the GR6
source identified above. Recheck each item against the revised source
and the [updated ten-file manifest](evidence/SHA256SUMS). T0 used a
fresh copy of the Lean sources with one worker. T1–5 used the installed
static Mesh, CPU 2 at nice 19 and the commands and flags in
[verification](verification.md). This is author evidence. The
independent decision follows the findings.

| Finding | Severity and contrary evidence | Correction and recheck target |
| --- | --- | --- |
| GR6-1 | Blocking M14, O24. Projecting AVG from [1] and [1,1] gave two DISTINCT pairs, (1,1) and (2,2), and SQL FALSE. | Keep the original pair for export and compare its exact value. Q `consumers` and `compare_avg` connect aggregate projection, checked products, join, distinct and ordering. The reproducer now returns one value and TRUE. E1 checks eight actual S21 averages, all join predicates, both NULL orders, secondary ties and refusals. |
| GR6-2 | Blocking M06, O25. The T8 G=100 query required every bin to have a positive count and constructed two entries even for zero coefficients. | R2 omits each zero independently. E5 checks 151 coefficients and 256 settings against a cyclic raw scan and a fresh grouped pass, with 128,000 dense cells and 20,480 ordered SQL rows. K `annual_rows` covers both readouts. |
| GR6-3 | M06, M13, O14. A cached sum alone made missing and known zero indistinguishable. | Cache present count and basis together. S `cached_basis` and E1 check NULL, known zero, edits, stale rejection and equal-age reload. |
| GR6-4 | T7 W1. Serializing every final slot as AN2 could exceed the 1 GiB report cap. | Keep the complete table live through full streamed validation. Time publication, report output and cleanup. Record and exclude the read-only validation interval from gated time. AN2 export has a separate boundary. T7 stays planned. |

## GR8 independent decision · 2027-01-02

**Ready** for the G6 specification at
`aefc13e27a730da1647e3b59beab2b8121b3a9d0`. Independent Astra at
Extra High reproduced the ten hashes, activity generation, all 174
Lean reports and all five GCC 15.2 captures on a clean export with
shared static Mesh. The reviewer independently recomputed the retail,
price, sparse and billion-pair join totals. Separate review probes
checked 47,432 average comparisons against 128-bit arithmetic,
cancellation to a known zero followed by deletion, and every ID
after the 10,000 corrections. These probes supplement E1–5.
The reviewer did not repeat Clang or sanitizer runs.

GR6-1–4 are closed for the specification. C01 gives 3,200× for
equal 64-byte payloads and 2,800× against packed 56-byte flat tuples.
W1 validation, application timing and capacity tests remain planned.

## Assignment

The initial R2 experiment bound a varying-width discount input and
encountered a stale plan. The author changed basis to payable points
with the corresponding negative intercept, proved K `prepared`, and
reran every setting and the incompatible-shape case. This correction
does not weaken the recorded stale response. Full snapshots, flat
ingestion costs, DuckDB performance and commercial data remain outside
the reference result.

After independent review of all G1–G6 packages, the owner may approve
a named revision for implementation. Assign one dedicated Astra engineer
at Extra High the `demonstrations/analytics/` directory alone. Start by
reproducing T0–5. Deliver F01–24, A–E, all T6–9 results, both build
systems, three use modes, public C contracts, documentation and raw
evidence. Follow the dependency and license limits in architecture.
Return changes of equations, precision, workload, comparator, mandatory
routes, dependency or budget to the owner. A separate non-author reviewer
must reproduce the candidate. No assignment or publication is implied.
