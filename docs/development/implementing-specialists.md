# Implement a specialist

## Preserve the execution contract

- **Inputs.** Validate lengths, pointer/count pairs, domains and axis labels
  before reading arrays. Check size arithmetic before allocating. A graph
  owns its request strings and lists. A plan makes its own copy so the caller
  can release the graph.
- **Planning.** Dependencies point to earlier nodes. Mark all requested outputs
  before deciding which intermediates can disappear. Probe candidate operations
  using metadata and account for intermediate storage, scratch space and results.
- **Execution.** Recheck the input signature and runtime guards. Use context
  allocation helpers for tracked memory. Construct outputs privately until all
  required checks pass. On failure release partial results and preserve the
  caller's output slots. Already charged work remains charged.
- **Numerics.** Keep exact, enclosed and IEEE64 policies distinct. Preserve the
  build's floating-point flags. Fast-math transformations can invalidate
  interval bounds. Test interval containment and width as separate properties.

For a custom operation, first consider the [extension interface](../guides/extensions.md)
and its [working test](../../tests/integration/extension_test.c). For a built-in route,
review the owning module's import, probe, execution, export and cleanup paths
together. For a new translation unit, add its path to
`cmake/library.sources`. Both build systems read it. A new specialist also
needs a registry entry, an indexed source file, a typed schema and a test. Keep public
schema and compatibility changes explicit in the [release notes](../../RELEASE_NOTES.md).

## Change a specialist

1. Locate its ID in the [implementation map](coverage.md). Read its format header,
   schema guards and representative test before changing the calculation.
2. Keep implementation-specific helpers local to the specialist. Put shared
   declarations in a private module header and keep route ordering in the
   dispatcher. Several IDs can use one payload layout. Prefer file-local
   helpers. Use `MESH_PRIVATE` for helpers shared across the new module
   boundaries. GCC and Clang on non-Windows platforms hide these symbols
   from dynamic linking. Only declarations in installed headers are public.
3. Keep metadata estimates in step with execution. Account for coefficient
   growth, conversion scratch space, retained values and output extraction.
4. Compare a small result to an independent calculation. Test a malformed
   input, a budget just below the requirement and successful cleanup.
5. Check the registry and API references. A routine moved between source
   files should leave the callable route descriptions unchanged.

## Connect a new built-in ID

A new route in an existing family needs a registered implementation,
request schema, checked description and replay fixture. It does not change
the family count. For a new family, append the next ID in numeric order
to `tools/specialists.json`. Use at least two digits, continuing from
`S99` to `S100`. Supply the slug, kernel and test paths, fixture function,
benchmark function, variant and sweep sizes and limits alongside the mathematical description.

- Add the primary kernel under `src/specialists/<area>/sNN_name.c` and
  list it in `cmake/library.sources`. Keep the
  route table alongside its module. For a new module, check dispatch in
  `src/registry/modules.c`. Enumeration filters IDs
  without registered routes.
- For a new payload kind, check its metadata in
  `src/api/value.c`, native ownership, cleanup, and
  `src/planner/signatures.c`. A replacement value
  must satisfy every bound or certificate the planner relied on.
- Update the metadata in `tools/specialists.json` and the task and boundary
  notes in `tools/manual_specialists.json`. Add the example to
  `tools/mesh_registry_docs.py` and describe any new request attributes
  in `tools/mesh_request_schemas.py`.
- Add the mathematical explanation under `docs/mathematics/`. Set the
  reference case's `math` file and include the exact ID as a separate word
  in a level-two heading in that file. Check the generated anchor.
- Include the fixture in `tests/harness/corpus.c` and the benchmark in
  `benchmarks/suite.c`. Run `python3 tools/mesh_registry_docs.py --contracts-only`
  to regenerate the registry IDs, fixture and benchmark manifests and contracts.
  The layout check expects one entry per specialist in both manifests.
  Add a boundary check and a fixture for each new result variant. Verify
  the answer against an independent calculation, then [generate the first result tables](documentation.md#first-replay-for-a-new-specialist) and run [the test guide](testing.md).
