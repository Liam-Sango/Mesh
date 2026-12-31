# Test a change

Use the source checkout's `tests/README.md` to find what each suite
exercises. Commands below run from the source root. CTest selectors apply
after configuring and building the corresponding targets.

Use separate build directories so old flags and object files cannot leak
between configurations. From the repository root run the following.

```sh
make -j1 BUILD_DIR=build/check-make test
cmake -S . -B build/check -DCMAKE_BUILD_TYPE=Release -DMESH_WARNINGS_AS_ERRORS=ON
cmake --build build/check --parallel 1
ctest --test-dir build/check -j1 --output-on-failure
```

## Choose tests for the change

| Change or question | Make from the source root | CTest selector or CMake target |
| --- | --- | --- |
| Fast reference and unit checks | `make -j1 test-quick` | `-L '^(unit\|corpus)$'` |
| Runnable clients and catalogue | `make -j1 check-examples` | `-L '^examples$'` with `MESH_BUILD_EXAMPLES=ON` |
| One specialist, including assigned shared tests | `make -j1 test-specialist SPECIALIST=S97` | `-L '^S97$'` |
| One reference workflow | `make -j1 corpus SPECIALIST=S97` | `-R '^corpus_S97$'` |
| Numerical properties | `make -j1 test-properties` | `-L '^properties$'` |
| Composition, planner and rollback | `make -j1 test-integration` | `-L '^integration$'` or `-R '^api_planner_test$'` for the focused planner program |
| Ledger and resource checks | `make -j1 test-unit test-resources` | `-L '^(unit\|resources)$'` in a static build for internal ledger tests |
| Compatibility and installed headers | `make -j1 test-compatibility docs-check` | `-L '^compatibility$'` and `-L '^headers$'` |
| Benchmark report and registration tooling | `make -j1 benchmark-test benchmark-registration-test` | `-R '^benchmark_report$'` and the build target `mesh_pin_checks`, with `MESH_BUILD_BENCHMARKS=ON` and Python 3.10 or later |

Anchor specialist labels so S10 does not also select S100. A shared
workflow runs in full, including its setup and cleanup. Python 3.10 or later enables
the generated corpus and installed link checks. A C++ compiler enables
the C++ public header check. In a native, uninstrumented CMake build,
`installed_consumer` builds examples against the installed package.

For each kernel, compare a small calculation with an independent direct
implementation. Include malformed inputs, resource refusal, cleanup and a
large structured case with an independently checkable result. For planner
changes compare fused and unfused outputs and expose the intermediate as
another output. For memory-sensitive changes compare live storage before and
after a rejected call.

## Run the verification profiles

| Make target | Configuration and evidence |
| --- | --- |
| `make -j1 test-inputs` | Debug registration replay with public input evidence and the functional comparison grids |
| `make -j1 test-full` | Release CMake build with registration replay and warning checks |
| `make -j1 test-sanitize` | Debug build with ASan and UBSan on a supported GNU-compatible toolchain. Use for ownership, partial initialization and cleanup. |
| `make -j1 test-optimized` | RelWithDebInfo build with ASan and UBSan, leak detection on supported hosts and full registration replay. Excludes benchmark targets. |
| `make -j1 test-coverage` | Debug build with GCC and matching gcov. Use a single-configuration generator. Read `coverage.txt` and `coverage/`. |

Each profile writes `registry.txt`, `replay.txt`, `matrix.json` and
[memory coverage reports](../security/verification.md#reading-the-reports) under
its own subdirectory of `BUILD_DIR`. The sanitizer and coverage builds
omit the external installed-consumer test. Use an uninstrumented optimized
build for performance measurements. A change in the benchmark harness also
needs the optional benchmark checks in the matrix above.

## Verify public input families

Run `make -j1 test-inputs` on a native host with all built-ins available.
The profile shares the core CTest suite with the other registration profiles.
It then builds the optional `mesh_functional_grids` target and runs each
of the 25 fixture programs serially. The comparison routines are shared
with the benchmarks. A separate test observer records actual operand
formats and domains, the pinned operation and the result metadata.
The test accepts evidence only after the program exits successfully and
its ordered calls match the three reviewed reference points per pin.

The runner selects the next grid by the number of operand formats still
unconfirmed, breaking ties by grid name. Every grid must run. The 1,182
points cover 394 registrations, including conversions and core operations.
Inspect the `kind` and `axis` fields before interpreting them. In this
catalogue 343 registrations vary input size, 25 vary context, 19 vary
workload and seven use a fixed-width design. A grid pass establishes
agreement with the fixture's mathematical checks at those points.
Timing and resource comparisons remain in the benchmark suite.

### Read the evidence

Use the following reports under `build/make/inputs/` with the registry,
replay log and matrix from that run.

- `input-coverage.json` maps public declarations, selector alternatives,
  request schemas, nominal producers and consumers, export targets and
  registration witnesses. A declared link alone does not demonstrate
  that a pair of calls composes. Availability and the reason for any
  unavailable registration appear separately.
- `input-coverage.md` summarizes the inventory and gives a suggested
  replay order. Each step adds previously unseen contract tests, transfer
  combinations, ordered operand and result domains, or native oracle
  cases. This ranking never removes a test from the suite.
- `input-grids.json` records grid order, newly observed operand formats,
  the reference design and the common input and result metadata across
  all three scales. It records SHA-256 digests of the input inventory,
  registration matrix and JSON memory report to detect stale comparisons.
  Only the inputs profile generates this report.

All five registration profiles require the first two reports. The inventory
covers 51 headers, 190 public functions, 97 typed selectors and 105
descriptor alternatives. Eight selectors have two alternatives each.
The layout program imports both explicitly and checks metadata and cleanup.
When the scalar and vector field descriptors have equal size, the vector
case records the explicit vector selector. A declaration count does not
measure public function execution. These functional checks do not measure
source branches or coverage-guided fuzzing.

### Compare two native builds

Use separate directories on the same ABI and the same source revision.
The scheduled verification workflow uses GCC and Clang on Linux.

```sh
CC=gcc make -j1 BUILD_DIR=build/gcc test-inputs
CC=clang make -j1 BUILD_DIR=build/clang test-inputs
python3 tools/mesh_input_coverage.py build/gcc/inputs build/clang/inputs
```

The comparison checks replay signatures, mathematical receipts, layout
and transfer evidence, request schemas and grid metadata. Each executable
checks its own answers. The comparison excludes timings, storage costs
and raw binary representations. When a case differs, repeat its CTest
program in each build and compare the first differing receipt. For example,
use `ctest --test-dir build/gcc/inputs -V -R '^vt_representations_test$'`.
Keep the seed, target word size and case number with any deterministic
regression. The rational representation test uses a fresh work budget
per case. On 32-bit hosts it exercises up to three piecewise cells
instead of five so both integration directions fit the available budget.

## Run focused platform checks

Use a separate build directory for each toolchain. Run the following
commands on Linux with Python 3.10 or later and with GCC, Clang or x86
multilib installed as required by the selected profile.

```sh
CC=gcc python3 tools/mesh_verification.py thread build/thread
CC=clang python3 tools/mesh_verification.py memory build/memory
CC=gcc python3 tools/mesh_verification.py strict32 build/strict32-cmake
```

The thread profile uses ThreadSanitizer with independent contexts. The
memory profile uses MemorySanitizer with origin tracking. Use a compatible
Clang runtime and instrumented dependencies where required. Strict32
requires a host able to run i386 executables. It builds the C library
and its C clients with the same x86 alignment settings and traps
alignment errors. The thread profile runs the portability and plan reuse
programs. The other profiles include the 100 reference examples and
selected lifecycle tests. Their exact membership is in
`tools/mesh_verification.py`.

On Windows, use an x64 MSVC developer shell with the AddressSanitizer
component, its runtime on PATH, Python 3.10 or later and Ninja installed.
In PowerShell run

```powershell
$env:CMAKE_GENERATOR = "Ninja"
$env:CC = "cl"
python tools/mesh_verification.py windows-address build/windows-address
```

Inspect `verification.log` in each build directory. A missing sanitizer
runtime or skipped test cannot produce a passing profile. These focused
runs complement the full registration replay. The weekly exhaustive
workflow runs them separately and retains their logs. Use workflow
dispatch for a manual run on a hosted revision. For full source archive
verification and native packages, use the separate
[release workflow](release-process.md#select-a-revision).

## Verify the result tables

For a native single-configuration build, run these commands from the source
root with Python 3.10 or later available. Use a fresh directory. The registration harness
instruments the tests. The library itself uses the normal execution path.

```sh
cmake -S . -B build/replay -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_SHARED_LIBS=ON -DMESH_CHECK_REGISTRATIONS=ON \
  -DMESH_BUILD_BENCHMARKS=ON -DMESH_WARNINGS_AS_ERRORS=ON
cmake --build build/replay -j1
cmake --build build/replay --target mesh_registry_dump -j1
build/replay/mesh_registry_dump > build/replay/registry.txt
ctest --test-dir build/replay -j1 -V > build/replay/replay.txt
python3 tools/mesh_registration_checks.py build/replay/registry.txt \
  build/replay/replay.txt --require-oracles --require-inputs --matrix build/replay/matrix.json
python3 tools/mesh_registry_docs.py build/replay/mesh_registry_dump --check
python3 tools/mesh_api_docs.py --check
```

Stop on any command failure. The checker needs the complete verbose run,
including the final CTest summary. On multi-configuration generators use
`--config Release` when building, `-C Release` with CTest and the corresponding
executable paths. Repeat with `BUILD_SHARED_LIBS=OFF` in another directory
for a static consumer check.

The checker compares successful pinned fixtures with the compiled registry,
requires the requested mathematical check receipts and verifies the observed
input domains, output format, result domain and numerical guarantee against
`tools/manual_results.json`. Several tests can exercise the same combination.
Every pin and ordered operand/result domain combination needs a native
mathematical check independent of the generated examples. The oracle
receipt matches these domains. Format and guarantee come from the
separate replay row. The checker also rejects losses from the
reviewed case baseline and checks the specialist labels of the programs
that exercise each pin. The matrix associates checks with their tests. One recorded combination
cannot establish coverage of every attribute, shape or arithmetic domain.

For each implementation, `memory_contract` totals the fixture, guard,
allocation failure, adjacent budget and ownership checks. Look up a
specialist in `specialist_memory_coverage` to find its registrations,
including conversions. Shared core registrations have their own
`core_memory_coverage` entry. See [interpreting the memory checks](../security/verification.md#registration-evidence)
for the scope of this evidence and the coverage profile's source report.

For a changed result, check the source, schema, fixture and expected numerical
answer before [refreshing the reference](documentation.md#refresh-tested-results).
The planner integration suite checks failed publication and the zero-state
limit. The extension suite checks both tolerance flags on an intermediate.
The process suite checks modular recurrence outputs against direct iteration.

## Compare two builds

Use separate optimized builds of both revisions with identical compiler,
flags, linkage and floating-point settings. Keep registration and example
checks passing in each. On each revision run the following from its own root.

```sh
python3 benchmarks/run.py --binary build/replay/mesh_benchmark \
  --full --json build/replay/full.json
```

Keep each report with its revision and toolchain details. Match cases by ID,
scale, seed and variant. Compare answer checks, status, resource bounds and
boundary probes before interpreting times. Independently repeat comparisons
in alternating build order for exploratory timing. Use an isolated capture
for a pin and [guarded qualification](../performance/qualification.md) for
a prepared-call throughput decision. The [benchmark guide](../performance/index.md)
describes the evidence available for family workloads, prepared calls and
application lifecycles.

## Verify a release candidate locally

From a clean Mesh Git checkout, run `python3 tools/verify_release.py --full`
on Linux with Python 3.10 or later, Git, GNU Make, CMake 3.20 or later,
`cc`, `c++`, `nm` and the Python packages in `tools/manual/requirements.txt`.
Commit the intended inputs first. The tool pins the current commit, rejects
tracked edits and selects package files from that commit. Untracked files,
including matching drafts, are excluded. A source ZIP can build the library
but cannot establish Git provenance for another release.
On Linux with glibc the full check requires the local RC.1 tag for the [linked consumer](compatibility.md#enforcing-the-baseline). Omit `--full` for the quick benchmark. Both modes build an extracted source
archive, run the static Make tests, compile individual C11 and C++17 headers,
link all public symbols, and test the shared CMake Release build and installed
package. The shared build also replays registrations with independent checks.
The export test compares the actual shared library against the public headers.

After successful verification, the selected output directory contains a source ZIP and matching
tarball, offline manual ZIP, SHA-256 checksums, replay log, coverage matrix,
registry and benchmark JSON. Review the contents before sharing. The command
does not contact a remote or publish anything.

### Identify the candidate

Each successful run creates its own directory under `build/prerelease/` for
candidates or `build/release/` for stable versions. Its name contains the version, the first twelve commit digits and a
unique run ID. Use that directory as a unit. Old files at the top level
may describe earlier implementations. Check the full commit in
`manifest.json` against `git rev-parse HEAD`. Compare every recorded
SHA-256 and byte count to the corresponding file before using the bundle.
The manifest records the host, build settings, tools, verified inventories,
test results and limitations. The checksums detect mismatches. They do
not authenticate the author.

The verifier exercises the extracted source, installed projects and
benchmark correctness. Run the sanitizer and coverage profiles separately
on the same commit. Keep raw logs private because they can contain local
paths and machine details. Check that benchmark configuration, input
encoding, guarantee and resource ceilings match any published claim.
A successful bundle does not qualify performance across revisions.

### Check a host project

From the source root, run these with CMake and Python available.

```sh
python3 tests/integration/embedded_consumer_test.py --shared OFF
python3 tests/integration/embedded_consumer_test.py --shared ON
```

The host uses `add_subdirectory`, links a real application and verifies that
Mesh leaves the host's tests and installation independent. The separate
`installed_consumer` test builds the standalone client project from an
installation, plus adapter, registry and C++ checks where available.

### Decide whether to distribute

1. Freeze the candidate on a clean commit. Review the branch history,
   author and committer addresses, MIT License and intended visibility.
   Keep generated archives, local evidence, credentials and machine settings
   outside the tracked tree.
2. Check the declared toolchains against the [platform matrix](../getting-started/platforms.md).
   Confirm every applicable build, test and numerical replay. Record
   unsupported configurations separately. Review uncovered error paths.
3. Compare the compiled registry and exports with the [compatibility policy](compatibility.md).
   Validate the complete manual, runnable catalogue and the packaged sources.
4. Review unresolved findings and the exact artifacts with an independent
   reviewer. Keep publishing and tagging separate from verification.
