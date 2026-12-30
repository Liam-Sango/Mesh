# Build and verify the manual

The source checkout contains a complete Markdown edition under `docs/`. Start at [the manual](../index.md). The HTML edition uses the same pages and adds offline search, a contents panel and links to the example sources. No documentation package is required to compile a consumer application.

## Read or build offline

The HTML builder requires Python 3.10 or later and `markdown-it-py>=4.4.0,<5`.
From the repository root, run `python3 -m pip install -r tools/manual/requirements.txt`
in the Python environment used by Make or CMake. Only the HTML manual needs
this renderer. The builder reads local files only. Use either build system.

```sh
make -j1 docs
```

Open `build/make/docs/html/index.html`. To generate the site with CMake, use a native build with Python available at configure time.

```sh
cmake -S . -B build/manual-cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/manual-cmake --target mesh_manual -j1
```

Open `build/manual-cmake/docs/html/index.html`. Keep the HTML directory together when moving it. Search uses a local index and works from disk. Press `/` to focus search or Escape to dismiss results. No server is required.

## Authoritative inputs

| Content | Input and verification |
| --- | --- |
| Public functions and descriptors | The declaration and its immediately preceding `/** ... */` contract in `include/mesh/` supply the reference. The inventory check rejects missing contracts and duplicate declarations. |
| Public types | Header declarations and the comment immediately above each typedef. The reference includes public callback structure definitions. Review field explanations separately in [configuration](../reference/types/configuration.md). |
| Requests | The compiled `mesh_registry_dump` supplies actual routes. `tools/mesh_request_schemas.py` describes their accepted attributes. |
| Route indexes | `tools/mesh_route_index.py` reads the unindexed module tables through a static `mesh_route_dump` build. Run `make -j1 route-index-check` to verify the checked-in tables. |
| Specialist explanations | `tools/specialists.json` contains mathematics, operation contracts, kernel, representative test, fixture and benchmark metadata. `tools/manual_specialists.json` holds the task, tradeoff and boundary check. |
| Example helpers | `tools/mesh_registry_docs.py` shares descriptor checks and helper generation with the test corpus. Verify mathematical answers independently. |
| Typed import table | `tools/mesh_manual.py` combines example descriptors with alternate types and selector mappings. Check every accepted descriptor size and the stored value against the owning importer. |
| Tested results | `tools/manual_results.json` records the operand domains, output format, result domain and guarantee from successful registration fixtures for each implementation. |
| Prepared results | `tools/manual_comparisons.json` stores the differences from independent test signatures, with hashes binding both inventories. The [refresh procedure](#compare-prepared-signatures) checks complete reports. |
| Configuration | The registry dump's `--defaults` mode reads the compiled budget and checks the policy assumptions. The generator compares all eleven numeric limits with the configuration table. |
| Compatibility | `tools/mesh_manual.py` joins nominal and observed outputs with registered input format IDs and operand slots. It cannot prove dynamic compatibility. |
| Explanations and tutorials | Edit the handwritten Markdown. Run the referenced C examples and check expected outputs against the underlying mathematics. |

## Regenerate after a change

Use a fresh native build when declarations, registrations or compiler settings change. For changed descriptions, regenerate the contract header first so the compiled
registry contains the revised strings. For new or changed result variants,
follow [the replay procedure](#refresh-tested-results) before generating pages.
For a new specialist use the [first replay](#first-replay-for-a-new-specialist)
instead. Regenerate the linkage test before checking a changed public API.
From the repository root run the following in order.

```sh
python3 tools/mesh_registry_docs.py --contracts-only
python3 tools/check_abi.py --generate
make -j1 route-index
make -j1 registry-docs
python3 tools/mesh_api_docs.py
make -j1 docs-check
make -j1 test
```

Review generated differences. The registry tool also tracks `include/internal/registry/contracts.h`. A change to the operation contracts can affect library behavior. Treat such a change as a library change and follow the [specialist checklist](implementing-specialists.md). For prose-only changes, verify the header stays unchanged. Do not edit generated reference files directly.

`docs-check` compares registered signatures, type inventories and generated content, then checks local links, reachability from the manual index and the source map. For a prose edit, run the source-tree link and reachability checks directly with `python3 tools/mesh_api_docs.py --check-installed .`. In a native CMake test build with `MESH_SANITIZE` and `MESH_COVERAGE` both disabled, `installed_consumer` compiles consumer examples and checks the installed manual links when Python is available. The [test guide](testing.md) covers registration replay. Link checks cannot verify the meaning of a sentence, the tightness of a cost bound or a promised thread-safety guarantee. Review those against the relevant implementation and tests.

## First replay for a new specialist

Complete the [implementation checklist](implementing-specialists.md#connect-a-new-built-in-id).
Update the [registration benchmarks](implementing-specialists.md#extend-the-registration-benchmarks)
before the audit. It reads the benchmark inventory and per-pin oracle counts
independently of the manual.
The layout and installed-consumer tests require the generated specialist page
and coverage row. Generate their inputs in a fresh native build before the
first full verification. The initial run below defers only these two tests.
Use a host with every registration available. Stop on failure and inspect the
independent numerical checks before accepting any snapshot changes.

```sh
python3 tools/mesh_registry_docs.py --contracts-only
python3 tools/check_abi.py --generate
make -j1 route-index
cmake -S . -B build/first -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_SHARED_LIBS=ON -DMESH_CHECK_REGISTRATIONS=ON -DMESH_BUILD_BENCHMARKS=ON
cmake --build build/first -j1
cmake --build build/first --target mesh_registry_dump -j1
build/first/mesh_registry_dump > build/first/registry.txt
ctest --test-dir build/first -j1 -V -E '^(source_layout|installed_consumer)$' > build/first/initial.txt
python3 tools/mesh_registration_checks.py build/first/registry.txt \
  build/first/initial.txt --require-oracles --refresh-manual-results
make -j1 BUILD_DIR=build/first-audit benchmark-audit
python3 tools/mesh_manual_evidence.py build/first-audit/audit --refresh
python3 tools/mesh_registry_docs.py build/first/mesh_registry_dump
python3 tools/mesh_api_docs.py
make -j1 docs-check
ctest --test-dir build/first -j1 -V > build/first/complete.txt
python3 tools/mesh_registration_checks.py build/first/registry.txt \
  build/first/complete.txt --require-oracles --matrix build/first/matrix.json
python3 benchmarks/inventory/catalogue.py --registry build/first/registry.txt \
  --matrix build/first/matrix.json
```

Use only the unfiltered second run for verification. Check the new specialist
in isolation and run the full benchmark suite before interpreting performance.

## Refresh tested results

When changing operation descriptions in the catalogue or route overrides,
run `python3 tools/mesh_registry_docs.py --contracts-only` **before** rebuilding.
This updates the strings that `mesh_registry_describe` exposes. Inspect the
header diff and rebuild the dump and test binaries together.

Follow [the replay procedure](testing.md#verify-the-result-tables). If new
fixtures or an intentional change explain a result mismatch, inspect their
numerical checks first. Only then replace the snapshot on a host where every
registration is available. Prepare the matching registration reports
as described [below](#compare-prepared-signatures) before refreshing.

```sh
python3 tools/mesh_registration_checks.py build/replay/registry.txt \
  build/replay/replay.txt --require-oracles --refresh-manual-results
python3 tools/mesh_manual_evidence.py build/replay-audit/audit --refresh
python3 tools/mesh_registry_docs.py build/replay/mesh_registry_dump
python3 tools/mesh_api_docs.py
make -j1 docs-check
```

Review the snapshot and Markdown differences together. Rows omit timing,
memory, test order and duplicate observations. They describe examples, not
an exhaustive type system. Document encoding and attribute exceptions in the
route descriptions even if several cases share the same domain signature.
Normal verification compares the snapshot without rewriting it.

## Compare prepared signatures

The independent tests and the prepared benchmark programs choose inputs
for different purposes. Keep a signature in the test inventory only when
supported by the test replay. A new benchmark example can extend the
operation page without becoming an independent test receipt.

To refresh after changing fixture coverage, use a completed
[registration audit](../performance/benchmarking.md) of the same source
and fixture revisions. For a new capture choose an unused build directory.

```sh
make -j1 BUILD_DIR=build/replay-audit benchmark-audit
python3 tools/mesh_manual_evidence.py build/replay-audit/audit
```

The second command verifies an existing snapshot. It validates the full
`v1.json`, `guaranteed.json` and `incremental.json` reports and checks the
per-pin observation counts against `benchmarks/registrations/oracle_counts.json`.
All three reports must match on library and fixture binaries, prepared
shapes, variants, recorded input fingerprints and observed result signatures.
The checker compares every registered ID against the test inventory.
If the test snapshot has just
changed, expect a mismatch until the reviewed comparison is refreshed.
Use `--refresh` only for an intentional update, then inspect the source
JSON differences and regenerate the operation and format tables.
Retain raw reports with the corresponding build records. Neither timing
nor machine-specific payloads belong in the portable snapshot.
Normal documentation builds need only the checked-in files.

## Shipping documentation

CMake installs the Markdown edition, release notes, MIT License and linked examples. HTML is a separate optional build output. The research manuscript and historical verification reports are kept separately from the library and its installed manual.

## Regenerate linkage checks and inventories

After changing the public API or header list, run
`python3 tools/check_abi.py --generate` and review the generated C++ consumer.
After changing specialist metadata or reference pins, the `--contracts-only`
step also regenerates the private registry ID list and both test and benchmark
manifests. Commit the generated files alongside their inputs so ordinary
library builds can continue without Python.

## Maintain runnable examples

Add a C program in a task directory under `examples/`. Give it a unique
basename and a deterministic check that runs even with `NDEBUG`. Add one
tab-separated row to the [catalogue](../../examples/catalogue.tsv) with the
relative path, comma-separated specialist IDs, calculation and check.
Use `-` for a host extension without a built-in specialist. Keep each group
together. List the families actually used, including both sides of a comparison.

Run `make -j1 registry-docs` to update the [task index](../tutorials/examples.md)
and links on the specialist pages. Run `make -j1 check-examples docs-check`
to execute the clients and validate the inventory, generated pages and links.
The catalogue describes family coverage. The separate registry corpus and
benchmarks address individual implementations.
