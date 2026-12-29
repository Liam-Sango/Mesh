# Run a reproducible comparison

Run these development tools from the source root with Python 3.10 or later and a C11
compiler. Use a fresh optimized build and keep the compiler, flags, floating-
point settings and linkage fixed when comparing changes. The [benchmark
index](index.md) helps choose the measurement scope.

## Run a family comparison

The family suite tests a pinned Mesh path, normal routing and two conventional
methods chosen for the workload. Read each case's `references` and
`contracts` for the algorithms and assumptions. A case can time a pipeline
that uses multiple registrations. The suite checks the observation under
common ceilings and probes tighter limits.

```sh
cmake -S . -B build/perf -DCMAKE_BUILD_TYPE=Release -DMESH_BUILD_BENCHMARKS=ON
cmake --build build/perf --target mesh_benchmark -j1
python3 benchmarks/run.py --binary build/perf/mesh_benchmark --quick \
  --specialist S20 --json build/perf/s20.json
```

Omit `--specialist S20` for all 100 families. Quick uses one deterministic
seed per ordinary scale. `--full` uses three. Both include fixed
infeasibility cases. On a multi-configuration generator, add
`--config Release` at build time and supply the executable in that
configuration's directory.

```sh
make -j1 BUILD_DIR=build/perf-make CFLAGS='-O2 -std=c11 -Wall -Wextra -Wpedantic' \
  benchmark-full SPECIALIST=S20 JSON=build/perf-make/s20-full.json
```

For a quick Make run use `benchmark-quick`. If selecting a pin or operation
with `--operation` in a family run, check `selection.rows` for the measured
pipelines. Use an isolated registration to time that call on its own.

## Run an isolated registration

Build the optional fixtures into the optimized tree. The path passed to
`--binary` locates sibling `mesh_pin_*` executables. A registration run
uses those executables and does not require the family executable itself.

```sh
cmake --build build/perf --target mesh_pin_benchmarks -j1
python3 benchmarks/run.py --registrations --binary build/perf/mesh_benchmark \
  --operation S08.add.left.v1 --json build/perf/add-left.json
```

Use `--operation count.add` for all implementations of that operation or
omit the filter for all 394 registrations. The suite checks a successful
pinned call against an independent oracle and verifies prepared-call replays.
The three paired reference levels can vary an input dimension, context
size, workload length or values within a fixed width. Read the design and
reference scope for the selected pin.

Set `--work-cap`, `--byte-cap` and `--output-cap` for the fixed-budget
trial. Set `--time-cap-ns 100000` for a 100 microsecond completion deadline
on the separate byte-limited trial. For the experimental accounting model,
run separate captures with `--work-policy guaranteed` and
`--work-policy incremental`. The default registration capture uses v1.
See `benchmarks/registrations/README.md` in the source checkout for other
build targets, trial definitions and fixture maintenance.

## Run capacity and lifecycle workloads

After building the family executable, use a fixed pair of limits over the
full grid to measure which sampled cases complete. Run the workflow suite
to include setup, first execution and reuse.

```sh
python3 benchmarks/run.py --binary build/perf/mesh_benchmark --capacity --specialist S18 \
  --work-cap 1000000 --byte-cap 1048576 --json build/perf/s18-capacity.json
python3 benchmarks/run.py --binary build/perf/mesh_benchmark --workflows \
  --json build/perf/workflows.json
```

Read the S18 fixed attempts under `reach.S18.series`. The common
calibration uses separate limits. The largest passing sample establishes
observed capacity for that case. Compare workflow totals at the expected
reuse count. Use `--validated-scale` for the continuous grid, which varies
size and structure under two allowances and records successful runs and
refusals. See `benchmarks/README.md` in the source checkout for fixture
definitions.

Use `--scaling` for calibrated timing across the ordinary full grid or
`--quick --precise` to calibrate the quick grid. Inspect the raw samples
and clock-floor flags before using a timing ratio.

## Audit complete coverage

Run the audit in a fresh Make build. The target creates a new audit
directory and checks the full family report against the compiled registry,
captures every registration under v1 and both v2 policies, and checks
resource admission and public v2 lifecycle evidence.

```sh
make -j1 BUILD_DIR=build/audit-run CFLAGS='-O2 -std=c11' benchmark-audit
```

Find the full family report, three prepared reports, resource reports,
lifecycle data and final `contracts.json` in `build/audit-run/audit/`.
A fixed-budget refusal can be a recorded outcome. Read the audit
procedure in `benchmarks/README.md` for coverage and success criteria. Use
[guarded qualification](qualification.md) for a prepared-call throughput decision.

## Keep the reports

Use a unique `--json` path for each capture. The default is beside the
benchmark executable, for example `quick-S20.json` or
`registrations.json`. Check the exit status before using a report because
an older file can remain after a failed run. For direct Python runs, set
`MESH_BENCH_BUILD` to the actual compiler and flags. Set
`MESH_BENCH_REVISION` and `MESH_BENCH_DIRTY` (`0` or `1`) when you know
the compiled source identity. Record the host, power settings, workload
and build inputs with the JSON.

[Interpret the report](interpreting-results.md) · [Measure resources](resource-measurement.md)
