# Mesh Analytics · G6 decision record

G6 specifies editable analytical queries preserving every record and
the complete ordered observation sequence. This directory contains
the specification, Lean proofs and bounded C witnesses. Independent specification review returned **ready** on 2027-01-01
for `4c2d642470973ca93b2c7a3434dee75c2c0e447d`. Owner approval,
application assignment, integration and publication remain pending.

| Identity | Decision |
| --- | --- |
| Contract | Stage G0 in `demonstrations/framework` at `9fee3df7ca249d49d946bb1910a9eede53f4ab1f`. The decisions needed for export are restated locally. |
| Baseline | `development` at `e105e33c2fe53c4991a7b5c980d87b3ed2ea28f5`. Mesh 1.0.0 source and headers last changed at `c76bc9d2043ff6d7c03d28a6e1cda6d357a746d8`. All built-ins, CMake Release, static, testing, examples and benchmarks off, no experimental model. |
| Environment | x86-64 Linux, GCC 15.2.0, Clang 21.1.8, Lean 4.36.0 and bundled Std, no external Lean dependencies. Project and included data MIT. |
| Scope | [Product F01–24 and A–E](product.md), [engineering contract](architecture.md), [mathematics M01–16](mathematics.md) including [relations](relations.md) and [scenarios](scenarios.md). |
| Trace | [O01–23, reverse feature map and cost ledger](operations.md), [proof declarations](proofs.md), [routes R0–10](specialists.md), [T0–9 and commands](verification.md). All application tests T6–9 planned. |

## Evidence index

The commit identifies all source and configuration files. The
[manifest](evidence/SHA256SUMS) identifies inputs and retained output
independently. Paths start at the project root. The verification recipe
defines the command, envelope, data and exact acceptance rule for each.

| ID | Check | Observed in the specification reference |
| --- | --- | --- |
| E0 | [Build](evidence/build.txt) and [trust audit](evidence/axioms.txt) | T0 passed. Seven modules and all 157 named theorems. |
| E1 | [records](evidence/records.txt) | T1 passed. All three joined groups, 4/7, [−12,10], ID split and merge, rejected same-age cache, transactional reload, 17 tax settings at three cutoffs. Actual activity 352 records, 260 payloads. |
| E2 | [joins](evidence/joins.txt) | T2 passed. Tiny tuple frequencies agree. Four S14 endpoints agree with one billion matches, product sum 191,998,859,783. |
| E3 | [scenarios](evidence/scenarios.txt) | T3 passed. Price total 23,999,880,000, tangent sum 72,000,000, tick 5 and three inverse refusals. Exact fractional covariance. |
| E4 | [routes](evidence/routes.txt) | T4 passed. S15, S33 and S60 agree before and after restriction. One-byte cap refused cleanly. |
| E5 | [flagship](evidence/flagship.txt) | T5 passed. 291,600,000 eligible rows, tariff numerator 10,140,565,381,440,000. Last net 3,291,804,504,736,000. 1,000 price pairs, 10,000 corrections and full final membership checked. |
| E6 | [Process envelope](evidence/process.txt) | GCC references passed. Largest combined reference peak 53,912 KiB on this host. Plain Clang clients and address/undefined-behavior instrumented GCC clients reproduced the five stdout files. Mesh itself was an uninstrumented static release build. Leak detection disabled. |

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
