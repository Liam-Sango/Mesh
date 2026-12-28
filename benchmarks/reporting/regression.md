# Paired timing regression checks

Capture quick or full reports from the two builds on the same host with
the same compiler, build flags, CPU affinity, and specialist or operation
selection. Use one explicit build label to identify the compiler and flags.
Set `MESH_BENCH_REVISION` to the full commit hash and `MESH_BENCH_DIRTY` to
0 or 1 for each prebuilt executable when known. The runner records its own
checkout independently and leaves unprovided build revisions unknown.
Run the two builds close together within each pair. Alternate which build
runs first across pairs to reduce bias from drift in host load. Use the
same `--precise` setting for every capture.

```sh
export MESH_BENCH_BUILD='cc -O2 -std=c11'
python3 benchmarks/run.py --quick --precise --specialist S09 \
  --binary build/baseline/mesh_benchmark --json build/baseline/pair1.json
python3 benchmarks/run.py --quick --precise --specialist S09 \
  --binary build/candidate/mesh_benchmark --json build/candidate/pair1.json
python3 benchmarks/run.py --quick --precise --specialist S09 \
  --binary build/candidate/mesh_benchmark --json build/candidate/pair2.json
python3 benchmarks/run.py --quick --precise --specialist S09 \
  --binary build/baseline/mesh_benchmark --json build/baseline/pair2.json
python3 benchmarks/compare.py \
  --baseline build/baseline/pair1.json build/baseline/pair2.json \
  --candidate build/candidate/pair1.json build/candidate/pair2.json \
  --min-slowdown-percent 15 --json build/comparison.json
```

The comparator pairs files by list position and requires at least two
independent captures on each side. It checks matching fixture fingerprints,
outputs, route descriptions, repeated metric identities, clock modes, and
environment fields. Binary hashes, revisions and dirty states may differ
between the two cohorts. Each cohort must describe one build identity.
Repeated capture timestamps and raw sample vectors are rejected.

## Reading the result

Each pair compares medians from seven normalized observations. A conservative
ratio divides the candidate's lower estimate by the baseline's upper
estimate. Each estimate expands from its median by the larger of three
median absolute deviations or one clock-floor unit per job. Contiguous
batches divide the floor by the median iteration count. Individual phase
timers retain the full floor. A run with a median batch interval or
individual phase at or below ten times the measured clock floor cannot
support a timing slowdown.

A Mesh metric triggers a timing regression only when the conservative
ratio exceeds the configured threshold in every pair. An unconfirmed
slowdown means one or more median ratios exceeded the threshold and the
paired evidence did not consistently clear the noise guard. This screen
measures repeatability across the actual pairs.

The JSON includes each compared metric and pair, medians, dispersion,
clock checks, conservative ratios, build provenance and changed resource
or boundary records. Reference metrics are controls. Repeated slowdowns
there can reflect reference code or host effects and appear in the summary
without failing the Mesh timing gate. Resource and boundary differences
remain available when timings are inconclusive. An operation-selected
comparison checks the complete saved fixture grid and assesses the
selected rows.

The comparator exits 0 when comparable reports contain no repeatable
Mesh slowdown. Exit 1 identifies a repeatable slowdown. Exit 2 identifies
invalid or mismatched evidence, or zero Mesh metrics usable in every pair.
A valid comparison writes JSON even when its timing is inconclusive.
