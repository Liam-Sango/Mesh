# Test a change

The source tree includes `tests/README.md` and `benchmarks/README.md` with selection and reporting instructions.

Use separate build directories so old flags and object files cannot leak
between configurations. From the repository root run the following.

```sh
make -j1 BUILD_DIR=build/check-make test
cmake -S . -B build/check -DCMAKE_BUILD_TYPE=Release -DMESH_WARNINGS_AS_ERRORS=ON
cmake --build build/check --parallel 1
ctest --test-dir build/check -j1 --output-on-failure
```

To check one specialist, run `make -j1 test-specialist SPECIALIST=S97`
or `ctest --test-dir build/check -L '^S97$' --output-on-failure`.
The selection includes the isolated reference example, focused tests
and shared workflows. Use `-R '^corpus_S97$'` for the example alone.
Use `make -j1 test-properties` for seeded numerical checks and
`make -j1 test-composition` for graph reuse and rollback.

For a planner edit, run `ctest --test-dir build/check -R api_planner_test
--output-on-failure` during development. For ownership changes, configure a
separate Debug build with `-DMESH_SANITIZE=ON` on a supported toolchain.
Use `-DMESH_CHECK_REGISTRATIONS=ON` to exercise additional failure and budget
cases. The installed consumer test builds examples against the installed
package. Python 3 enables generated registry examples and installed link
checks. A C++ compiler enables the public header check.

For each kernel, compare a small calculation with an independent direct
implementation. Include malformed inputs, resource refusal, cleanup and a
large structured case with an independently checkable result. For planner
changes compare fused and unfused outputs and expose the intermediate as
another output. For memory-sensitive changes compare live storage before and
after a rejected call.

## Verify the result tables

For a native single-configuration build, run these commands from the source
root with Python 3 available. Use a fresh directory. The registration harness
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
  build/replay/replay.txt --require-oracles --matrix build/replay/matrix.json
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
Every observed signature needs a native mathematical check independent
of the generated examples. The checker also rejects losses from the
reviewed case baseline and checks the specialist labels of the programs
that exercise each pin. The matrix associates checks with their tests. One recorded combination
cannot establish coverage of every attribute, shape or arithmetic domain.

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
boundary probes before interpreting times. Alternate build order over
multiple runs and investigate per-specialist differences with
`--specialist S20` or another ID. Measure direct and routed paths separately.
Use the [benchmark guide](../performance/benchmarking.md) and
[report definitions](../performance/interpreting-results.md) to distinguish
context accounting from process memory.

## Verify a private release locally

From a clean Mesh Git checkout, run `python3 tools/verify_release.py --full`
on Linux with Git, GNU Make, CMake,
`cc`, `c++`, `nm` and the Python packages in `tools/manual/requirements.txt`.
Commit the intended inputs first. The tool pins the current commit, rejects
tracked edits and selects package files from that commit. Untracked files,
including matching drafts, are excluded. A source ZIP can build the library
but cannot establish Git provenance for another release.
Omit `--full` for the quick benchmark. Both modes build an extracted source
archive, run the static Make tests, compile individual C11 and C++17 headers,
link all public symbols, and test the shared CMake Release build and installed
package. The shared build also replays registrations with independent checks.
The export test compares the actual shared library against the public headers.

After successful verification, `build/prerelease/` contains the private source
and offline manual ZIP files, SHA-256 checksums, replay log, coverage matrix,
registry and benchmark JSON. Review the contents before sharing. The command
does not contact a remote or publish anything.
