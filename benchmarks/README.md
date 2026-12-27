# Specialist benchmarks

These development tools stay outside the installed C library. Run from the
source root with Python 3 and a C11 compiler. Use a fresh build directory
when changing compiler flags so all methods use the same optimization level.

```sh
make -j1 BUILD_DIR=build/perf CFLAGS='-O2 -std=c11 -Wall -Wextra -Wpedantic' benchmark-quick
make -j1 BUILD_DIR=build/perf CFLAGS='-O2 -std=c11 -Wall -Wextra -Wpedantic' benchmark-full SPECIALIST=S15 JSON=build/perf/S15.json

cmake -S . -B build/perf-cmake -DCMAKE_BUILD_TYPE=Release -DMESH_BUILD_BENCHMARKS=ON
cmake --build build/perf-cmake --target mesh_benchmark -j1
python3 benchmarks/run.py --binary build/perf-cmake/mesh_benchmark --full
```

Use `--quick` for one deterministic seed at each size or `--full` for three.
Both include additional fixed infeasibility cases. Add `--specialist S15` to
select one ID. The runner prints a table and writes JSON next to the binary
unless given `--json FILE`. A failed calculation or invalid report exits
with an error before writing results. Run on an idle host for timing studies.

## Reading a report

Each ID in `specialists.def` selects one workload family. Paired IDs share
setup code and select separate operations. The C fixtures compare a pinned
call and normal routing against two conventional implementations on the
same input, requested result and per-case work and live-byte ceilings.
The ceilings are sized to admit the compared methods. The fixtures verify
answers and probe tighter limits. Work units follow `mesh.work.v1` and do
not measure elapsed time.

* `specialists.S15.cases` contains input dimensions, seed, output evidence,
  resource caps and measurements. `references` gives the two conventional
  methods in table order. `boundaries` keeps tighter-limit probes separate.
* Times are microseconds. Repeated measurements have a median, minimum and
  maximum over seven samples. Construction costs reported as numbers are
  single samples. `checked_trial` includes the fixture's setup and verification
  inside each trial. `job` measures the job directly. For `phases` the table
  sums phase medians, an estimate of job time. Compare within a case using
  the detailed fields. The table ranges span sizes and seeds.
* The table shows maximum routed live bytes. Mesh peaks use context accounting.
  Reference fields named `upper_bytes` or `bytes_upper` are bounds. A shared
  `reference_upper_bytes` applies to both methods. These figures exclude
  process overhead and may exclude caller-owned inputs. They cannot establish
  a process memory or universal speed advantage.

For the extended historical sweeps, run the C binary without arguments.
The [quick resource snapshot](../docs/benchmark-results.md) reports a
separate sweep. Historical excerpts and the full transcript checksum are in `results-linux-x86_64.txt`.
The JSON runner always measures the current binary.

To add a specialist, place its equal-budget fixture in `specialists/`,
include it in `suite.c` and add its ID, slug, function and variant in
`tools/specialists.json`. Refresh `specialists.def` from the repository root
with `python3 tools/mesh_inventory.py`. The inventory's `sweep` declares the
size field (`scale`), distinct `sizes` and expected `limits` for each case.
List `encodings` when the runner reports alternate representations. For fixed
infeasible cases, list one `infeasible_seeds` entry per size in size order.
The parser requires every seed, size and encoding combination exactly once,
with matching tighter probes. Share setup via `support/`. Include at least two sizes,
independent reference checks and a tighter-limit probe. Verify quick, full
and isolated runs before interpreting the results.
