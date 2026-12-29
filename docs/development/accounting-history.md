# Work accounting development history

These captures describe the exact development builds and prepared cases used at the time. Dates refer to the commits that recorded the results. See the [current implementation status and v2 specification](resource-accounting-v2.md) for how to interpret them.

## 2026-12-28 · Motivation for the v2 specification (`3302652`)

The source baseline comprises 394 registrations across 100 specialists and three shared core implementations. The historical development capture recorded a modified working tree based on `292b6bd` before the source baseline was committed. Treat it as motivation only. Of 2,737 prepared calls (1,555 oracle and 1,182 grid observations), all passed the incremental 1 MiB memory trial. With one million work units and 1 MiB each for additional live memory and output, 709 refused. Of these, 157 charged at most one million on successful replay. All 552 higher-charge calls used reservations. Only five of those had more than one million direct charges plus explicit inner debits. The remaining balance includes unmetered loops. These observations cannot establish a safe discount. The default and high-capacity prepared-call trials refused 139 and 37 respectively.

## 2026-12-28 · First v2 prepared-call capture (`66d4a23`)

The first x86-64 GCC development capture used a modified checkout based on `3302652`. Both policies completed all 2,737 unrestricted prepared calls across 394 registrations. The constrained profile allowed one million work units, 1 MiB above resident live storage and 1 MiB of output. All isolated memory and output trials fit. The following counts describe this capture only.

| Policy | Constrained successes | Work refusals | Refused with unrestricted charge within limit | Default refusals | High-capacity refusals |
| --- | ---: | ---: | ---: | ---: | ---: |
| Guaranteed | 2,029 | 708 | 705 | 139 | 37 |
| Incremental | 2,159 | 578 | 575 | 107 | 33 |

For 455 calls across 137 registrations, the largest reported phase exceeded one million units. This includes kernel reservations. Releasing unused capacity after completion cannot make those phases start at that limit. Smaller safe phases require identifying the work before each possible exit, metering it and testing rollback. The successful replay charge alone cannot establish a smaller bound.

The public context run covered 1,182 grid calls per policy in 807 contexts. The other 1,555 prepared observations used the original oracle setup. Only 101 observations had exports for every operand. In 920 observations the comparison included at least one metadata-only check. These checks leave gaps in payload verification even where the original fixture has an independent mathematical oracle.

The first four alternating v1 pairs against `13ede75` flagged 18 repeatable slowdowns, including 11 factor-graph cases. All resource record changes concerned timing deadlines. Follow-up measurements after optimizing mode checks still flagged short legacy calls.

## 2026-12-28 · Metered probes and fault injection (`c57a642`)

The next GCC x86-64 development capture used a modified checkout based on `66d4a23`. Both policies completed the unrestricted prepared inventory. The public context runs covered all three sizes for every registration. The combined and isolated trials used the same limits as the first capture.

| Policy | Constrained successes | Work refusals | Refused with unrestricted charge within limit | Default refusals | High-capacity refusals |
| --- | ---: | ---: | ---: | ---: | ---: |
| Guaranteed | 2,029 | 708 | 705 | 139 | 37 |
| Incremental | 2,225 | 512 | 509 | 105 | 32 |

On the incremental runs, 389 observations across 121 registrations had a phase above one million units. This figure includes indivisible reservations. The corresponding guaranteed runs had 455 across 137 registrations. The difference in observed charges across policies includes differences in metering and cannot quantify a computational speedup.

The follow-up fault experiment exercised 276,850 gates on all 2,016 cases with at most 4,096 charged units and at most 256 gates. A second pass added 23,589 gates on one case for each of the 45 remaining registrations. All 300,439 injected refusals passed. This covers at least one complete observed gate sequence per registration. The 676 other prepared cases had no exhaustive injection run.

See the [enrollment derivation](resource-accounting-v2.md#enrollment-price) for the lookup and exact-limit checks.

Native modules can supply a context-aware probe. The planner uses it for both selection and execution. The S49 field adapters also forward the probe to the nested tensor operation. The field bound includes both the execution reprobe and the runtime dispatch scan. S76, S77 and S79 can proceed incrementally when total work overflows and all required storage, indices and individual steps remain representable. Metered native probes reserve `SIZE_MAX` as a marker for unavailable total work under this policy. A representable sum of finite bounds and a fixed extension declaration of `SIZE_MAX` retain their ordinary meaning.

The incremental refusal experiment replays a successful prefix, then supplies one unit too little at a single gate. It checks the refusal, resource diagnostics, cleanup, output atomicity and retained prefix charges. The [benchmark procedure](../performance/benchmarking.md) and `benchmarks/registrations/README.md` describe how to reproduce the measurements. This experiment cannot detect an omitted event. The runtime has both fully split paths and paths with indivisible kernel estimates. Some transfer loops still have different metering coverage between policies. Complete tariff recounts and input-independent proofs of capacity remain outstanding.

The i386 test build uses GCC with `-m32 -msse2 -mfpmath=sse`. A 32-bit work field cannot hold a ceiling above 4,294,967,295 units. The library tests exercise checked overflow and distinguish unrepresentable input attributes from overflow in a derived bound. The i386 Make tests passed. Eight of the 25 public grid programs stopped at a range or budget refusal under each policy. Each run recorded 1,020 successful calls across 378 registrations, with all three sizes completed for 292. A program can stop before attempting later registrations. Treat the missing observations as unverified. Keep those attempts visible in comparisons across word sizes.

Four alternating v1 pairs compared the follow-up checkout with `13ede75`. All eight captures recorded 2,028 constrained successes and 709 refusals. Only deadline classifications changed in the resource comparison. Of 2,737 pinned timings, 693 stayed within the 15% threshold, 2,041 were inconclusive and three triggered the repeatable slowdown rule. The targeted reruns below used another four alternating pairs on the same binaries. Host contention varied during capture. Preserve both results when assessing readiness.

| Pinned implementation | Case | Full run median change | Targeted median change | Targeted verdict |
| --- | --- | ---: | ---: | --- |
| `S17.kronecker.trace.v1` | `f4e397c93a2547a8` | +92.8% | +9.3% | Within threshold |
| `S18.tt.expectation.v1` | `808717d68deae330` | +44.9% | +0.7% | Within threshold |
| `S49.field.cp.project.v1` | Small grid | +44.3% | +6.5% | Inconclusive |

No targeted rerun reproduced a repeatable slowdown. The registry-wide performance gate remains open.

## 2026-12-28 · Policy agreement and i386 lifecycle (`3712be9`)

The GCC x86-64 follow-up based on `c57a642` covered all 394 registrations.
Each policy completed 2,737 unrestricted prepared observations and all 1,182
public grid calls. All prepared operands had typed fingerprints. No prepared
result relied on metadata alone. A sanitizer run of the benchmark probe
covered the incremental inventory after correcting a grouped-product stride
error in the verifier. Fingerprints detect differences in encoded fields.
They do not replace independent mathematical oracles.

The two policies agreed on the prepared charges, ordered debit fingerprints,
comparison counters and public grid call charges. Constrained refusals
remained at 708 guaranteed and 512 incremental. On the incremental path
300,439 injected refusals passed across 2,061 cases, including at least one
case per implementation. The other 676 cases received adjacent limit checks
without exhaustive fault injection.

Both policies passed all 2,737 adjacent-limit checks. See the [fixed-stream boundary derivation](resource-accounting-v2.md#fixed-stream-boundary).

On i386 each policy attempted all 1,182 named cases. Of those, 1,163 passed
through result checking and teardown, 14 refused during dispatch and five
refused during a subsequent oracle operation. Sixteen refusals involved
arithmetic range and three involved the tensor fixture work cap of
1,073,741,823 units. Isolated retries retain the original operands and
limits. They start fresh contexts and cannot stand in for a successful
aggregate lifecycle. The 32-bit v2 continuous polynomial sampling probe now
reports overflow in derived bounds as arithmetic range.

The independent event recount and worst-case capacity review remain open.
The root-gate calculation cannot expose a missing debit, establish that a
composite price matches its implementation or prove a bound for unseen
operands. Keep the proof field pending until those checks are complete.

### Paired v1 comparisons against `13ede75`

Two v1 comparisons used the same candidate and baseline libraries with
the earlier fixture objects, four alternating pairs per comparison and a
15% threshold. The baseline was `13ede75`. On the first run, 660 timings
were within threshold, 2,071 were inconclusive and six met the repeatable
slowdown rule. A second run on another core during lower host load recorded
986 within threshold, 1,747 inconclusive and four repeatable slowdowns.
Every resource difference was a deadline classification. Neither run
establishes parity. The table lists all flagged Mesh cases with median
changes from separate four-pair reruns of the affected families.

| Run | Implementation | Fixture | Full | Focused | Focused verdict |
| --- | --- | --- | ---: | ---: | --- |
| 1 | S36.csr.witness_path.v1 | 908f4d0582cd23eb | +50.5% | +9.5% | Within threshold |
| 1 | S39.stats.merge.v1 | 9b7ad28f19c34090 | +21.1% | +2.8% | Within threshold |
| 1 | S61.histogram.min.v1 | 137862774aeee368 | +50.8% | +22.1% | Inconclusive |
| 1 | S61.histogram.min.v1 | a1e42eed5446a06f | +19.9% | +8.9% | Inconclusive |
| 1 | S81.rounding.error.v1 | 9a5e9ef251e34887 | +20.3% | +23.7% | Inconclusive |
| 1 | S95.matroid.graphic_independent.v1 | ca17905bfea863b8 | +18.6% | +10.5% | Within threshold |
| 2 | S33.factor_graph.evaluate.v1 | 95152ee479ec00f7 | +19.2% | +7.1% | Within threshold |
| 2 | S52.inference.marginal.v1 | ce8cd1741bc217cd | +27.0% | +15.0% | Inconclusive |
| 2 | S61.histogram.argmax.v1 | c534b36d40be3772 | +20.7% | −5.5% | Inconclusive |
| 2 | S61.histogram.max.v1 | b7ee42c50b1733a8 | +20.0% | −8.6% | Inconclusive |

The verdict uses all pairs with their uncertainty margins. A median below
15% cannot clear an inconclusive comparison. Preserve all original flags
and inconclusive rows for an isolated-host run before claiming parity.

## 2026-12-28 · Admission and recount (`8b5db2b` and `729a578`)

The S13 intersection and S47 Rayleigh probes received corrected bounds. For the two-axis Rayleigh example with weights 1/65537 and 1/65539, the earlier 31-bit allowance was too small for the 33-bit denominator. The common scalar estimate also changed for rational operands of 26 through 31 bits, with the same debit tariffs.

On GCC x86-64 each policy completed 2,737 unrestricted calls covering all
394 registrations. All 1,555 oracle and 1,182 grid observations fit the
memory-only trial. With the original budgets, the outcomes were as follows.

| Policy | Constrained successes | Work refusals | Within charge limit but refused | Default refusals | High-capacity refusals |
| --- | ---: | ---: | ---: | ---: | ---: |
| Guaranteed | 2,044 | 693 | 690 | 114 | 23 |
| Incremental | 2,252 | 485 | 482 | 78 | 16 |

In the preceding verification run, the public lifecycle ran all 1,182 grid cases under both policies on both
x86-64 and i386. Every grid program finished its aggregate run, including
the result checks and context teardown. The 14 dispatch and five follow-up
refusals reported in the earlier i386 capture no longer occurred. The
inputs and limits stayed fixed. This covers the published scales only.

The unrestricted recount matched 31,578,338 charged units per policy.
Integer arithmetic and limb passes accounted for 15,800,049 independently
repriced units and enrollment accounted for another 135,389.
The remaining 15,642,900 units matched 2,836,892 structural debit
visits. Both policies have zero unmatched units and zero unmatched
visits after enrollment. The totals concern unrestricted prepared calls.
They exclude import, export, lifecycle and injected refusal paths.

The earlier incremental sweep passed 273,472 refusal injections on 1,990 small
cases and 24,465 supplemental injections. Every registration had at least
one fully swept case. The remaining cases retain their adjacent work
limit checks. Selection and limits are described in the
source tree under `benchmarks/registrations/README.md`.

### Paired v1 performance

The v1 comparison used four alternating pairs against `3712be9`. The strict
comparator rejected 73 changed shape hashes. The new integrality flag
participates in hashing univariate, continuous CP and piecewise metadata.
A separate replay of the candidate fixtures calculated both hashes while
varying only this flag in the hash input. All 73 differences were reproduced.
A supplemental comparison joined those pairs by the reproduced hashes.
It required equality of the other fixture fields and oracle receipts.
This is a diagnostic comparison. The original strict comparison remains
unresolved.

Of 2,737 Mesh measurements, 648 stayed within the 15% threshold and 2,089
were inconclusive. Among the 73 remapped cases these counts were six and
67. No Mesh measurement met the repeatable slowdown criterion. The medium
S13 product count reference initially slowed by 82.8%. Four new alternating
pairs gave a 6.9% decrease, within threshold. Load and CPU throttling
varied during the captures. These results cannot establish performance
parity. The fixed v1 profile retained 2,028 successes and 709 refusals.
The common scalar floor changed the unrestricted v1 work and reservation
counts on 54 fixtures per pair, with no status changes.
