# Verification and experiment protocol

## Reproduce current checks

Use a clean project directory, Linux x86-64, Lean 4.36.0, GCC 15.2,
GNU Make, pkg-config and an installed release static Mesh 1.0.0 with
all built-ins. See [record](record.md) for pins. Run from the project root.
Nothing in the proof package or C references requires another project.

```sh
set -eu
sha256sum -c specification/evidence/SHA256SUMS
pkg-config --modversion mesh
mkdir -p build
(cd formal && LEAN_NUM_THREADS=1 lake build && lake env lean Audit.lean > ../build/axioms.txt)
diff -u specification/evidence/axioms.txt build/axioms.txt
make -s -C reference compile
for name in records joins scenarios routes flagship
do
    make -s -C reference "$name" > "build/$name.txt"
    diff -u "specification/evidence/$name.txt" "build/$name.txt"
done
```

Run `lake build` without a preexisting `formal/.lake`. Check
[the report](proofs.md) for each theorem. Build order and duration can
vary. For other C builds set `CC=clang-21 OUT=../build/clang` on both
make commands. For GCC instrumented clients set
`OUT=../build/san CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie"`
on both with `ASAN_OPTIONS=quarantine_size_mb=8:detect_leaks=0:halt_on_error=1`
and `UBSAN_OPTIONS=halt_on_error=1` exported. These instrument the
reference clients only. Keep a fresh output tree per configuration.
Check live context balances. Compare stdout on the pinned build.
Accounting can vary on other systems, retain any differences.

Use one low-priority CPU worker, 180 CPU seconds, 512 MiB RSS and
1 MiB stdout per reference, excluding compiler and Lean. Fixed inputs,
no seeds. Normal reference process observations used GNU time
`-f "elapsed_s=%e user_s=%U sys_s=%S peak_KiB=%M status=%x"` around
each already-built executable. Pass `datasets/sales.csv datasets/activity.csv`
to `records`. All others take no arguments. These runs include validation,
context and teardown. The recorded values are envelope checks only.
Mesh budgets are in [specialists](specialists.md). No instrumented
time is used to assess performance.

| Test | Required case and independent comparison | Result |
| --- | --- | --- |
| T0 | Clean build and all theorem dependencies under the allowed foundations | Passed E0 |
| T1 | Typed report, all aggregates, absent versus zero taxable amount through edits and equal-age restore, invalid category and missing fields, tie orders, same-age cache refusal and original ID reconstruction. Independently enumerate raw occurrences. Check all seven activity sums. Verify O24 including both overflow directions. | Passed E1 |
| T2 | Compare complete tiny pair frequencies and all four large endpoints with the indexed join. Left record i uses key i mod 1000 and value 1+i mod 23. Right j uses floor(j/1000) and 1+3j mod 31. One million rows per side. | Passed E2 |
| T3 | Compare all price values and symmetric differences, duplicate grid, exact inverse, rounded, discrete and changing-membership refusals, both moments and all masks to direct expansion. | Passed E3 |
| T4 | Compare all three route values against direct joining for both filters. Reject a scalar read under a one-byte output cap without publishing. | Passed E4 |
| T5 | M04 generator, annual scan, M06 joined outputs, 256 discounts, 160 classes, stale recovery, 1,000 price points, 10,000 ordered moves. Recount every net bin at each step. Replay all IDs and recalculate every maintained component at the end. Separately run O25 at T8's G=100 point. | Passed E5 |

T1 constructs the [eight AVG keys](relations.md#fraction-keys) from raw
rows and weighted S21 sums. Test the full self-join predicate matrix
against direct amounts in twelfths, both complete orders, DISTINCT and
COUNT(DISTINCT). A known zero has a positive denominator. Test
nonpositive denominators, both limits of signed 64-bit magnitude and
refusal without changing the destination. Check cached present counts
and amounts together after insertion, replacement, deletion and restore.

T5 verifies each discount against both a fresh grouped pass and the
direct stream's sufficient totals. Its 1,000-point oracle scans all
groups independently using the literal generator weights. It never
claims to have run 320 billion row visits. For every case compare exact
integer components, non-null presence, fractions by value, ID order and
multiplicities. Compare full streams, never only hashes or displayed
digits. No approximation threshold.

The extra O25 reference point uses the ordinary 3,200,000-slot directory.
Check every ID and both incidence maps. Run S21 on the sparse 500×2
response at all 256 settings, which includes every requested prefix.
Compare the internal values, ordered dense rows (including 420 NULL
summaries per setting) and ordered 80-row SQL stream to a separate
cyclic occurrence scan. This checks the sparse calculation only. The
scaling trials and capacity comparison remain planned.

## Provenance and data policy

[Sales](../datasets/sales.csv), retail and the other generated fixtures
are original MIT project data. [Activity](../datasets/activity.csv)
is a real, reproducible file-change dataset from this MIT repository.
Use the first field of each output row in emitted order from
`git diff --numstat --no-renames 22bc7f3897133d550914d73fc057d3634368a421 e105e33c2fe53c4991a7b5c980d87b3ed2ea28f5 -- demonstrations/`
from the repository root. Replace paths by codes for README 0,
acoustics 1, framework 2, gpt 3, inference 4, structures 5, volume 6.
Include zero lines. No names, logs or filtering. The exported CSV is
self-contained. Its 352 rows, 260 keys and 38,992 inserted lines are
an engineering workload. Never transfer Retail320's ratio to real sales.
For a field comparison use a licensed transactional extract with pinned
source, acquisition date, schema, transformation log, dimensions,
redistribution rights, digest and deterministic row order approved
before trials. Record missing access as unverified and never substitute
synthetic observations for measured commercial data.

## Future application checks

All tests below are **planned**. T1–T5 also become regression tests for
the implemented product. Run the following fixed cases on identical
ordered records, actions, information and output destinations.

| Test | Workflow and dimensions | Budget and decision |
| --- | --- | --- |
| T6 | Offline `demo` loads sales and activity, executes their reports, writes and reloads a snapshot, corrects ID zero and emits ordered values, route and resource summary. Run each backend alone, then replay. | 30 s, 512 MiB, 8 MiB output per backend. Must work without DuckDB. Quick timings are indicative. |
| T7 | Required paired workloads W1 Retail320 (Retail320 actions of T5 in that order), W2 billion-pair four-result join (T2), W3 actual activity from CSV, W4 SC1–6 and SC5b, W5 sales edit and reload session. | One CPU, 8 GiB process memory, 32 GiB scratch, 1 GiB output and 1,800 s per trial per backend. Require preservation and gates below. |
| T8 | Scaling and capacity grid below. Include full record export on the small scale, unique rows, failed edit, high fanout and a distinction by ID. | T7 caps. Report all attempts and first observed reuse crossover. No extrapolation. |
| T9 | Three build modes, static and shared, both compilers. Execute external consumer twice, change input and recover from invalid data. Check invalid schema, truncated snapshot, age and allocation limits, cancelled sink, plan rebind, cleanup and independent sessions. | T6 caps per ordinary test. Require all builds, documentation, expected errors, clean diagnostics and subsequent valid output. |

W1 exposes all 500 annual summaries, four tariffs, all 128,000 net
observations, 256 aggregate band tariffs, 2,000 price scalars, each
correction's 500 refreshed net values and the final state. The 1 GiB
output cap covers the serialized reports and run record. The final state
is the queryable table after the last committed edit. Keep it
live and charge its storage through validation. Before teardown,
stream all 320,000,000 IDs from that same table and compare every payload
and slot status with the independently replayed schedule. Check the
maintained summaries and counts too. Consume this validation stream
without materializing or serializing it. A missing ID or mismatch fails
W1. A full AN2 export is a separate operation outside W1, with its own
budget and timing if requested. T6 and W5 still include save and reload.
W2 emits four scalars, plus the separate tiny cases as regression tests.

Preserve the common generator for the supplied-structure comparison.
Also run the common flat-source W1 ingestion trial with all records
supplied in ID order. Charge detection and validation of the structure
to the backend using it. The timed flat stream must include generation
and consumption for each backend. Do not give one side free grouping.

T8 varies N at fixed G=100,000 using 1, 4, 16, 64, 256, 1,600 and
3,200 repetitions per group, IDs cycling through all groups. Also run
N=3,200,000 with G=100, 10,000, 100,000, 800,000 and N. Use M04 payloads
at these indices and an ordinary slot directory. Use the M06 annual
report, omitting empty cells from SQL output while comparing all 500
internal bins, with 1, 2, 4, 16, 64 and 256 settings starting at zero.
At G=100 require the exact O25 counts for the 256-setting run. Check
the dense NULL readout separately at every setting. Request full export
separately on the first point. For capacity use the first grid at 256
settings, then 6,400 and 12,800 repetitions per group. Stop after that
point or an external safety stop. Attempt every point even after
refusals. Report ordered attempts, unattempted ranges, the largest
fully validated success on each side and their ratio only when both
are positive. A successful last point means the limit was not reached.

## Conventional baselines and acceptance

* Implement a straightforward C row scan with an indexed join as a
  transparent direct comparator. Independently implement the practical
  C column baseline with typed contiguous blocks, validity masks,
  predicate pushdown, vectorizable loops, hash aggregates, keyed joins
  and reusable prepared parameters. Allow caching, algebraic rewrites,
  incremental materialized views and ordinary compression. Use it as
  the required G0 baseline on every T7 job. A validation-only reimplementation
  of the identical grouped schedule is diagnostic.
* Require an additional DuckDB 1.4.3 single-thread comparison for the
  retail reports, activity and join using prepared SQL, exact integral
  numerator columns, explicit tie ordering and separate denominators.
  Pin the MIT engine build and query plans in the application manifest.
  Include the same transaction order, imports and final consumption.
  Use a prepared table for prepared comparisons only. Report these
  separate engine measurements alongside the required C gate. Never
  infer process performance from a hypothetical 64-byte row table.
* Use identical optimized release flags (`-O3 -DNDEBUG -ffp-contract=off`
  plus the same ISA policy) for local backends. Record engine build
  flags separately. Limit process trees equally, include spill and
  filesystem costs, isolate one fresh process per backend per trial.
  Record peak RSS in KiB via GNU time on a single process and cgroup
  peak bytes on the complete process tree where available. Report
  shared pages, spill, output, charge peaks and host allocation peaks
  separately. No external devices.

Use CLOCK_MONOTONIC in nanoseconds, record resolution, measure total
directly as well as ingest, grouping, import, compile, run, update,
readout, write and teardown. Cold means a fresh process with ordinary
OS page cache, all input through final close. Prepared means equivalent
preloaded snapshots and prepared queries, then all requested changes,
rebuilds and output through final close. Record setup separately. For
W5 preload the original only, keeping save and restore inside. For short
jobs choose a common batch by doubling until the faster backend reaches
100 ms in a pilot, resetting state each repetition. Freeze before sampling.
Allow one warmup pair then exactly 20 measured pairs per job and phase,
alternating AB and BA. Keep raw timestamps. No selective reruns. A limit,
mismatch, missing route or refused job cannot count as success. Mark a
pair invalid only for documented external interruption or clock failure,
retain it and mark the experiment inconclusive if incomplete.

For W1 time every commit, required report, result write and final table
publication. Record a single start-to-close wall interval and bracket
the read-only validation pass above with two additional timestamps.
Exclude only that validation interval from the gated elapsed time and
throughput denominator. Resume timing before teardown and include final
close. Keep the gross wall interval, validation duration, all timestamps
and whole-process peaks. Apply the trial time cap to gross wall time.
Run other independent diagnostics outside timed work. Use the same
boundary on both backends, including the flat-source case. Any work
required to make the final state queryable belongs before validation.

For each T7 cold and prepared job take the median of the 20 matched
Mesh/column elapsed ratios and of the corresponding throughput ratios,
using completed full tasks per second. Use the interval from the sixth
through fifteenth ordered ratios as a conservative two-sided sign
interval for the median under independent continuous pairs. Keep ties
at their observed values. Require upper elapsed bound ≤1 and lower
throughput bound ≥1 on **each** job. An interval spanning one is
inconclusive. A wholly adverse interval fails. Preserve losses. No
averaging across jobs or using a capacity result to bypass a gate.
Application acceptance requires all gates and full correctness.

## Reports

Write `analytics.run/1` JSON with a unique string run ID, UTC timestamp,
source and dependency revisions, compiler and flags, host, CPU affinity,
clock, command, input digest, generator parameters, operator sequence,
precision, budgets, cache state and method names. One observation per
backend, job, phase, pair and trial order references that ID. Include
requested and executed route strings, dimensions, counts, rebuilds,
elapsed ns, task count, peak bytes and measurement method, work units,
serialized bytes, spill, result path and digest, exact comparison and
status. Use decimal strings for integer measures. Use null plus reason
for unavailable values. Distinguish success, mismatch, refusal, exhausted
budget, timeout, error and unattempted. Comparison rows reference both
observation IDs or a derivation, numerator, denominator, units, direction,
summary, bounds and verdict. Keep raw observations immutable with digests.
Replaying the listed order statistics and capacity rule must regenerate
the readable report.
