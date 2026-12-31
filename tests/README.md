# Testing Mesh as a C library

Run from the repository root. Tests are development programs and do not add
dependencies to Mesh consumers. Use a C11 compiler, Python 3.10 or later, and Make or CMake
3.20 or newer. A C++ compiler enables the C++ header check in CMake. Use fresh
build directories when changing compilers, flags or instrumentation.

## Choose a test

| Purpose | Make | CTest after building |
| --- | --- | --- |
| Fast reference and unit checks | `make -j1 test-quick` | `ctest -L '^(unit\|corpus)$'` |
| One reference example | `make -j1 corpus SPECIALIST=S97` | `ctest -R '^corpus_S97$'` |
| Complete S97 selection | `make -j1 test-specialist SPECIALIST=S97` | `ctest -L '^S97$'` |
| All normal checks | `make -j1 test` | `ctest -j1 --output-on-failure` |
| Mathematical properties | `make -j1 test-properties` | `ctest -L '^properties$'` |
| Multi-operation workflows | `make -j1 test-composition` | `ctest -L '^composition$'` |
| Fixed-input public API fuzz smoke | `make -j1 test-fuzz` | `ctest -L '^fuzz$'` |
| Public input contracts and comparison grids | `make -j1 test-inputs` | See [input verification](../docs/development/testing.md#verify-public-input-families) |
| Extended verification | `make -j1 test-full` | See the [verification guide](../docs/development/testing.md) |

For CTest use the build directory or add `--test-dir build/check` after
configuring and building from the source root.

```sh
cmake -S . -B build/check -DCMAKE_BUILD_TYPE=Release -DMESH_WARNINGS_AS_ERRORS=ON
cmake --build build/check -j1
ctest --test-dir build/check -N -L '^S10$'
ctest --test-dir build/check -j1 -L '^S10$' --output-on-failure
```

Use anchored label expressions. An unanchored S10 also matches S100.
`python3 tools/mesh_test_inventory.py --select S97` lists the focused C tests
and matching [public clients](../examples/README.md) used by Make. CTest
includes matching clients when examples are enabled. Run `make -j1 check-examples`
or use the CTest label `^examples$` for all clients.
Selections include the reference case and every assigned focused, property,
resource and workflow program. Cross-specialist programs run in full so
their setup, downstream observations and cleanup are preserved. The reference
runner alone selects exactly one entry point. Some examples need supporting
operations to prepare inputs or decode results.

Make also supports `test-unit`, `test-specialists`, `test-integration`,
`test-regression`, `test-resources`, `test-compatibility`, `test-fuzz` and
`test-stress`. The integration target includes composition. CMake adds public
header and installed-consumer checks where supported. Python-free CMake builds
retain the native suites and worked C clients, and skip the generated registry
corpus and Python checks.
Use a Python-enabled build for a release.

## How the evidence fits together

- `fixtures/specialists.def` selects a distinct mathematical example per family
  from S01 through S100. The harness runs the published helper first by family
  and then by exact implementation in fresh contexts. With
  `MESH_CHECK_REGISTRATIONS=ON`, the aggregate CTest corpus reports receipts from
  exact implementation calls. Missing operands and foreign ownership are
  checked separately.
- `specialists/` contains C tests that call the public API without the example
  generator. Larger programs collect related private cases in a directory
  beside the driver. Reusable numerical helpers live in headers.
- `harness/suites.tsv` assigns C programs to their families. The `core` tag
  identifies library-wide invariants. The selection test compares the actual
  CTest graph to the assignments used by Make.
- `harness/baseline.tsv` records 870 case names with minimum check counts
  from commit `4be3b87`, covering 394 registrations and 687 ordered domain
  signatures. `--require-oracles` checks the baseline and ensures every
  replayed signature has a native mathematical check independent of the
  generated examples. Two wide stress cases (S76 and S77) apply only to
  targets with more than 32 bits in `size_t`. A receipt is an
  assertion by the test author. Review the independent computation before
  accepting one. Counts do not measure input diversity.
- `unit/` covers contexts, registry, arithmetic and the execution core.
  `integration/` covers the planner, extensions, public interfaces, adapters,
  portability and tooling. `regression/` holds defect reproducers.
- `properties/` compares deterministic generated cases with small independent
  computations. On failure, retain the printed seed and iteration, rerun the
  named test and reduce the input to a permanent regression.
- `composition/` checks reused graphs, intermediate results, failure atomicity
  and recovery. The contraction-to-sensitivity test also exercises the work
  budget needed by the two-node plan.
- `resources/` exercises work, live storage and growth. `stress/` exercises
  repeated execution on independent contexts from multiple threads.
  `fuzz/` checks bounded descriptors and lifecycle sequences. See the
  [optional libFuzzer instructions](fuzz/README.md).
- `compatibility/` checks the public declaration and registry snapshot
  independently of the current inventory. The compiled ABI and consumer
  checks complement this source comparison. A declaration snapshot cannot
  establish binary compatibility on every target.

## Verification profiles

The full run uses Release in `build/make/full/` by default. The sanitizer
and gcov runs use Debug in `build/make/sanitize/` and `build/make/coverage/`.
The optimized sanitizer run uses RelWithDebInfo in `build/make/optimized/`.
The inputs profile runs Debug in `build/make/inputs/` and adds `input-grids.json`.
All five retain `input-coverage.md`, `input-coverage.json`, `registry.txt`, `replay.txt`, `matrix.json`,
`memory-coverage.md` and `memory-coverage.json` in their profile directory.
See the [focused platform checks](../docs/development/testing.md#run-focused-platform-checks)
for separate concurrency, uninitialized memory, alignment and Windows runs.

```sh
make -j1 test-inputs
make -j1 test-full
make -j1 test-sanitize
make -j1 test-optimized
make -j1 test-coverage
```

Use a supported ASan/UBSan compiler for sanitizers. Use GCC and matching gcov
with a single-configuration generator for coverage. Read `coverage.txt` for
per-file summaries and `coverage/` for line and branch reports. Coverage
counters reset on each profile run. Instrumented builds omit the external
installed consumer. Keep performance runs in an uninstrumented build using
the [benchmark suite](../benchmarks/README.md).

### Reproduce a functional regression

The properties suite includes three deterministic rational calculations
in `vt_representations_test`. Direct trapezoid sums, enumeration of
labelled samples and enumeration of subsets check 555 results. Only
the directly checked final operations earn new oracle receipts.
`vt_layouts_test` checks the descriptor alternatives for ambiguous
import selectors. The composition program `vt_plan_composition_test`
runs 16 signed series products through the subset transform under
each of three accounting policies. It checks the intermediate product
and both independently owned final results.

The [input reports](../docs/development/testing.md#read-the-evidence)
distinguish interface inventory, functional execution and reference checks.
The [fixed-input smoke program](fuzz/README.md) has a separate scope.

## Check packed storage on 32-bit x86

On a GCC host with multilib and support for 32-bit executables, use a
separate build for the stricter eight-byte scalar alignment. Compile both
the consumer and the library with the same flags. The three programs
exercise factor tables after an odd elimination count, weighted DAG edges
and frontier weights. Alignment violations trap at the access site.

```sh
set -e
dir=build/strict32
flags="-std=c11 -O1 -m32 -msse2 -mfpmath=sse -malign-double"
flags="$flags -fsanitize=alignment -fsanitize-undefined-trap-on-error"
for name in factor_graph dag circuit; do
    program="$dir/tests/specialists/${name}_test"
    make -j1 CC=gcc BUILD_DIR="$dir" LDFLAGS=-m32 CFLAGS="$flags" "$program"
    "$program"
done
```

## Add or change a case

See the [contributor guide](../CONTRIBUTING.md) for pull requests and the
[security policy](../SECURITY.md) for reporting suspected vulnerabilities privately.

1. Add the native `*_test.c` driver or extend its related cases. Keep driver
   names unique. Assign the program in `harness/suites.tsv`, separating the
   name and space-separated labels by a tab. Both build systems discover
   drivers one directory below `tests/`.
2. Derive the expected observation independently. Check the actual domain,
   result, refusal status and resource ownership as appropriate. For a
   new pin or domain combination, exercise the exact pin and emit a
   `registration_oracle` receipt only after the corresponding checks pass.
   Reuse `harness/check.h` for status diagnostics.
3. For a new family, add a unique fixture in `tools/specialists.json`, its
   reference pin in `tools/mesh_registry_docs.py` and the fixture function
   under `fixtures/`. Include it in `harness/corpus.c` and regenerate with
   `python3 tools/mesh_inventory.py`.
4. Run the focused selection followed by the full profile. Review the matrix,
   source layout and documentation. Historical baselines are review inputs.
   Never regenerate them from a failing candidate to make a change pass.
