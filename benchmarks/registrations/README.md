# Benchmark an implementation

The registration suite measures all 394 public implementation IDs, including
the three shared core operations. Each ID has its own pinned observations.
Use this suite to investigate a particular implementation, compare the same
call between builds, or inspect its work and memory requirements. For an
end-to-end application decision, also run the [family and workflow suites](../README.md).
The library and installed package contain no benchmark instrumentation.

## Build and select

Use a fresh optimized build and run from the repository root. These targets
compile separate executables for the independent oracle programs and the
additional scale grids. The initial build takes longer than an ordinary
family benchmark. Later captures can reuse the binaries.

```sh
make -j1 BUILD_DIR=build/pins CFLAGS='-std=c11 -O2 -Wall -Wextra -Wpedantic' benchmark-pin-build
python3 benchmarks/run.py --registrations --binary build/pins/benchmarks/mesh_benchmark \
  --json build/pins/all.json
python3 benchmarks/run.py --registrations --binary build/pins/benchmarks/mesh_benchmark \
  --operation count.add --work-cap 50000 --byte-cap 65536 --output-cap 65536 \
  --json build/pins/add.json
```

`--binary` locates the directory of the native executables. Registration
runs launch sibling `mesh_pin_*` programs. The family executable itself is
unnecessary for this mode. Use `--specialist S08` or `--specialist core` to
select an owner. `--operation` accepts a registered operation name or an
exact implementation ID such as `S08.add.left.v1`. Combining both filters
takes their intersection. The whole oracle program still executes to preserve
its assertions and cleanup. Only selected pins enter the report.

```sh
cmake -S . -B build/pins-cmake -DCMAKE_BUILD_TYPE=Release -DMESH_BUILD_BENCHMARKS=ON
cmake --build build/pins-cmake --target mesh_pin_checks -j1
python3 benchmarks/run.py --registrations --binary build/pins-cmake/mesh_benchmark \
  --json build/pins-cmake/all.json
```

CMake needs Python 3 for these targets. Use `mesh_pin_benchmarks` to build
without the checks. On multi-configuration generators select Release and
pass the executable path in the active configuration directory. Make also
offers `benchmark-registrations`, `benchmark-registration-test` and
`benchmark-registration-regression`. Supply the same compiler and optimization
settings whenever reusing a build. Use `JSON=...`, `SPECIALIST=...`,
`OPERATION=...`, `WORK_CAP=...`, `BYTE_CAP=...` and `OUTPUT_CAP=...` as needed.

## What the report establishes

The runner invokes the [native probe](probe.md) and requires a successful
fixture process, an exact pin measurement and the expected independent
oracle receipt, including its ordered operand and result domains. A receipt
describes the fixture's correctness checks. Its check count is unrelated
to the number of timed samples. The original result goes to the independent
oracle. An additional untimed replay checks the output as far as its
representation permits. Read `comparison` for the actual verification scope.
An opaque result can have a metadata-only replay check. The suite does not
decode every timed repetition.

A `mesh.registration-benchmark.v1` report includes the following fields.

| Field | Meaning |
| --- | --- |
| `selection`, `budget` | Requested owner, operation and per-call caps |
| `binaries` | Native executable hashes and clock calibration per source |
| `registrations[pin].registration` | Compiled contract inventory entry, including the separate quick/full role |
| `registrations[pin].sources` | Oracle receipts, observations and any conventional reference records |
| `analysis.operations` | Operation name to selected implementations |
| `analysis.profiles[pin]` | Oracle work range, peak additional storage, fixed-limit outcomes, optional grid curve |
| `provenance` | Runner checkout, environment, invocation and any supplied build identity |

Calibration is always enabled. Timing covers a public call on prepared
operands and disposal of its result. Import, construction of the caller's
inputs, comparison against the oracle and measuring allocations are outside
the timed batches. Read the seven elapsed totals together with their batch
counts. A short call can remain near the clock floor. Follow the
[paired comparison procedure](regression.md) before drawing conclusions about
a change. The runner reads
`mesh_pin_link.txt` from the build directory and fingerprints the configured
shared library before and after collection. Avoid loader overrides that
substitute another library. Static builds include the code in each executable. Set
`MESH_BENCH_BUILD`, `MESH_BENCH_REVISION` and `MESH_BENCH_DIRTY` for known
compiler flags, full source revision and build-tree state (0 or 1).

### Capacity, memory and output

The runner defaults to 1,000,000 charged work units, 1,048,576 additional live
bytes and 1,048,576 emitted bytes per fixed attempt. The byte cap is added
to the observed baseline residency, which includes the original result that
the oracle will inspect. Subtract `baseline_live_bytes` from `peak_bytes` for
the incremental peak. Use `result.stored_bytes` for the returned object's
storage. Emitted bytes count API emissions, so returning an owned handle can
emit zero bytes. Allocation calls and work are measured separately from time.

Each observation records successful work and live-byte limits alongside
actual refusals one unit below, varying one limit at a time. A fixed attempt
applies all three limits together. The adjacent limits demonstrate that
boundary for the sampled inputs. A planner may conservatively admit less
than would fit based on the measured charge. No monotonic cost model is
assumed across distinct shapes or domains.

### Scaling and reference scope

All registrations have isolated timings. The harness retains distinct
fixture shapes and measures repetition throughput separately. Repeating a
call changes job count. It does not enlarge a mathematical input. Only
explicitly labelled grids produce a largest verified scale and first refused
scale. The largest admitted label is a sampled point, with no extrapolation.
Inspect the dimensions, ranks, logical sizes, verification scopes and output
formats before comparing two methods or alternative implementations.

| Additional physical grids | Implementations | Reference approach |
| --- | ---: | --- |
| [S08 counts and promotions](counts.md) | 23 | Dense signed limbs and exact fractions |
| [S49 fields](fields.md) | 21 | Explicit grid and query calculations |
| [S15 and S18 tensors](tensor_grid.md) | 22 | Row-major dense reductions and transformations |
| [Core, S20 and S21](linear_grid.md) | 12 | Dense vector and matrix arithmetic |
| [S23 and S24](spectral_grid.md) | 17 | Cube enumeration, neighbors and independent contrasts |
| [S32 and S33](discrete_grid.md) | 14 | Exhaustive assignments and independent factor calculations |

These grids contribute 327 timed reference cases over 109 pins. Other pins
use the dimensions available in their independent fixtures. An isolated
timing without a matched conventional measurement establishes no speedup.
The reference may materialize a dense equivalent, use a fixture shortcut,
or start with decoded arrays. Its scope is recorded on the reference row.
The fixed admission probes constrain Mesh. They do not constrain those
conventional loops. The family benchmarks provide separate common-budget
comparisons. A composed job also pays for conversions, preparation, reuse
and extraction. Use `--workflows` to measure those effects and `--stress`
and `--numerical` for numerical quality and budget sweeps.

## Maintaining the inventory

Add the registration and an independent test receipt first. Update
[the inventory](../inventory/README.md) and run
`python3 benchmarks/registrations/sources.py` to refresh `sources.list`.
For a new comparative grid add a standalone source named `*_grid.c`, emit
one reference record per pin and scale and map the supported owners in
`report.py`. Verify the expected pin count, scopes and dimensions.
Run a fresh complete report and check it against the actual registry.

```sh
python3 benchmarks/inventory/catalogue.py --registry-dump build/pins-cmake/mesh_registry_dump \
  --registration-report build/pins-cmake/all.json
```

Build `mesh_registry_dump` first if needed. The inventory check rejects a
filtered report as evidence of complete coverage. The dedicated comparison
tests exercise selection, refusal, corruption and capture reuse.
