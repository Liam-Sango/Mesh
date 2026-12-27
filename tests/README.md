# Testing Mesh as a C library

Run from the source root. The full corpus uses Python 3 to generate the same
C calls shown in the offline registry. All checks execute against the local
library. A C++ compiler enables the public C++ header check.

```sh
make -j1 test
make -j1 corpus SPECIALIST=S15

cmake -S . -B build/check -DCMAKE_BUILD_TYPE=Release -DMESH_WARNINGS_AS_ERRORS=ON
cmake --build build/check -j1
ctest --test-dir build/check -j1 --output-on-failure
ctest --test-dir build/check -L resources --output-on-failure
ctest --test-dir build/check -R '^corpus_S15$' --output-on-failure
```

Make runs the C suites, corpus, example applications and layout check.
Python-enabled CTest also checks the layout and exposes each specialist
corpus case separately. Native builds without sanitizers exercise an
installed consumer. Without Python, CMake skips the generated corpus and Python
checks. Use a Python-enabled build for release checks.

| Directory | What belongs here |
| --- | --- |
| unit | Isolated arithmetic, value handling and context invariants |
| specialists | Algorithm checks with small independent answers, grouped by related operations |
| integration | Public API, planner, extension, portability and multi-step workflows |
| regression | A reproducer and an assertion for each previously observed defect |
| resources | Work limits, allocation accounting and behavior as logical input grows |
| harness | Contract runner and optional registration replay |
| fixtures | Reusable inputs, expected answers and the ID-to-implementation map |

## Adding a contract

1. Set the fixture in `tools/specialists.json` and the exact pin in
   `tools/mesh_registry_docs.py`. Include the fixture in `harness/corpus.c`.
   Run `python3 tools/mesh_inventory.py` from the root to refresh the manifests.
2. Call the generated helper with small deterministic inputs. Derive the
   expected answer independently and assert the decoded result. Release all
   objects. The runner checks that the declared implementation actually ran.
3. The runner also checks missing operands and foreign contexts. Add specific
   malformed inputs and boundary cases in a focused `*_test.c` under the
   appropriate suite. Both build systems discover these files automatically.
4. Check the individual ID and the complete suite. Selecting one ID runs the
   mathematical fixture it shares with related IDs and checks refusals for
   the selected ID. The complete run visits each shared fixture twice in separate contexts,
   first using the published family IDs and then the exact pins. Only the
   pinned pass records implementation evidence.
5. Run `python3 tools/check_layout.py` to compare the test and benchmark
   manifests against the library and registry. Configure with
   `-DMESH_CHECK_REGISTRATIONS=ON` to replay successful calls under fault
   injection and tight budgets. Keep this separate from performance runs.

The [benchmark suite](../benchmarks/README.md) measures scaling and cost.
Timing fluctuations never decide whether a mathematical test passes.
