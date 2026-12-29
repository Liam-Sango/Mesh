# Run a reproducible comparison

Use the development benchmark when deciding whether to factor a workload around Mesh. Run from the source root with a C11 compiler and Python 3. Use a separate optimized build for performance work. The runner is excluded from the installed runtime.

[See a checked resource snapshot](../benchmark-results.md) before running your own comparison.

## Time one registered implementation

Build the optional registration fixtures in an optimized tree. This example
selects every implementation of count addition and checks its independent
oracle. Omit the operation filter for all 394 registrations.

```sh
cmake -S . -B build/pins -DCMAKE_BUILD_TYPE=Release -DMESH_BUILD_BENCHMARKS=ON
cmake --build build/pins --target mesh_pin_checks -j1
python3 benchmarks/run.py --registrations --binary build/pins/mesh_benchmark \
  --operation count.add --json build/pins/add.json
```

The binary path locates the fixture directory. For one implementation use
`--operation S08.add.left.v1`. Set `--work-cap`, `--byte-cap` and
`--output-cap` to probe the same limits across Mesh calls. Use `--time-cap-ns 100000`
for a 100 microsecond completion deadline on the separate byte-limited
trial of each method. A successful reference
run and a refusal at your chosen limits can coexist. See
`benchmarks/registrations/README.md` for the grid definitions and paired runs.

For an unfiltered audit, run `make -j1 BUILD_DIR=build/audit-run CFLAGS='-O2 -std=c11' benchmark-audit`
in a fresh source build. The audit checks the compiled registry, full family
workloads, all 394 registration grids and both v2 policies. See
`benchmarks/README.md` in the checkout for output files and repeat runs.
The conventional byte trial covers declared kernel storage. Mesh uses
incremental live memory and its admission checks. Neither measures total
process memory. A single capture cannot establish a speed advantage.

## Run a single specialist

```sh
cmake -S . -B build/perf -DCMAKE_BUILD_TYPE=Release -DMESH_BUILD_BENCHMARKS=ON
cmake --build build/perf --target mesh_benchmark -j1
python3 benchmarks/run.py --binary build/perf/mesh_benchmark --quick --specialist S20 --json build/perf/s20.json
```

On a multi-configuration generator select Release at build time and supply the actual executable path. Omit `--specialist S20` to cover all registered specialists. Use `--full` for three deterministic seeds at each ordinary scale. Quick uses one. Additional fixed infeasibility cases are intentional.

## Run the suite with Make

```sh
make -j1 BUILD_DIR=build/perf-make CFLAGS='-O2 -std=c11 -Wall -Wextra -Wpedantic' benchmark-quick
make -j1 BUILD_DIR=build/perf-make CFLAGS='-O2 -std=c11 -Wall -Wextra -Wpedantic' benchmark-full JSON=build/perf-make/results.json
```

Add `SPECIALIST=S20` to either target to isolate the same family. Use one compiler and optimization level throughout a comparison. A raw run of the C executable without arguments also exercises extended development sweeps. It produces a different format.

## Understand the experiment

The benchmark compares a pinned Mesh call, normal routing and two conventional methods selected for the task. Baselines vary by specialist. Inspect `references` instead of assuming that the second method is always dense. The fixture chooses common work and live-byte ceilings for each case and checks the requested answer. Tighter probes exercise refusal behavior. These ceilings vary by input shape and are not a universal hardware budget.

## Keep the report

The Python runner writes JSON after validation. Without `--json`, it writes
beside the benchmark executable. The filename combines the mode with the
selected ID or `all`, for example `quick-S20.json` or `full-all.json`.
A later run with the same output path replaces that report.

Check the process exit status before reading a file from an earlier run. Archive the JSON with source revision, compiler and flags, host, power settings and workload notes. Repeat timing runs on a quiet machine.

[Interpret a report](interpreting-results.md) · [Design an application measurement](methodology.md)

## Measure admission and plan reuse

Use `--validated-scale` in place of `--quick` to run the continuous
calculation grid. It varies both input size and mathematical structure at
two work allowances. The separate JSON schema records refusals as well as
successful first and repeated executions. It includes a compiled graph
from `contraction.point` to `implicit.directional`. Reported work and peak
bytes cover both executions up to decoding. See the development benchmark
README for fixture definitions and timing scope.

## Fit a calculation to a budget

Use a fixed pair of limits across the full grid to see which sizes still produce
the requested output. For example, after the CMake build above, run

```sh
python3 benchmarks/run.py --binary build/perf/mesh_benchmark --capacity --specialist S18 \
  --work-cap 1000000 --byte-cap 1048576 --json build/perf/s18-capacity.json
python3 benchmarks/run.py --binary build/perf/mesh_benchmark --workflows --json build/perf/workflows.json
```

Read the fixed attempts under `reach.S18.series`. The common calibration
record is measured with separate limits. A successful final point leaves
the largest possible input unknown. To investigate reuse, inspect setup,
first use and repeated execution in the workflow report and compare the
amortized totals at your expected call count.

Use `--scaling` to collect calibrated samples over the ordinary full grid or
`--precise` to calibrate a quick run. For comparisons between builds, retain
at least two independent pairs. Supply `MESH_BENCH_BUILD` with compiler and
flags, and optionally set `MESH_BENCH_REVISION` and `MESH_BENCH_DIRTY` (0 or 1)
for the binary under test. The runner records its own checkout separately.

## Qualify prepared calls across builds

Use the source checkout’s `benchmarks/registrations/regression.md` for
the Linux qualification plan. The `benchmark-qualify` target pairs builds,
checks host conditions and reports simultaneous intervals for the median
slowdown across selected fixtures. Its diagnostic plan cannot establish
preservation. Keep the raw reports, rejection logs, native controls and
resource reviews with the final decision.

Qualification first tests statistical inference and runs paired physical
controls across five workload classes. The source guide
`benchmarks/registrations/physical-controls.md` defines the power target,
sample sizes and acceptance criteria. A control failure blocks standard
and release measurements. It leaves the performance of the selected
library builds unresolved.

For long campaigns, choose a group size before collecting data and retain
the complete evidence directory. Repeat the qualification command with
`--resume` (Make `RESUME=1`) to verify the checkpoint and continue. The
sampling budget and statistical family apply across groups. The separate
Linux `benchmark-interference` target measures the effect of activity on
the sibling hardware thread using synthetic workloads. It leaves the
qualification thresholds unchanged.
