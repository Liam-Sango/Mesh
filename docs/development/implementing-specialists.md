# Implement a specialist

Review the [memory safety contract](../security/memory-safety.md) and
[verification checklist](../security/verification.md) before adding storage,
changing borrowed input lifetimes or introducing input-dependent recursion.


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

## Review an accounting change

1. Trace the affected imports, probes, conversions, kernels, validation and
   publication paths. Identify every pin that shares the implementation or
   bound. For an enrollment change, reconcile `include/internal/registry/work_v2.h`
   with the compiled registry.
2. Identify the tariff and loop bounds, checked size arithmetic, widest
   intermediates and overlapping allocations. Keep the probe's estimated
   work, consumption bound, reservation requirement and any incremental
   phase headroom distinct. For v2, document metered events, delegated
   capacity, progress and cleanup against the
   [accounting specification](resource-accounting-v2.md).
3. Check exact fit, one unit below, zero or overflow where applicable, and
   failure after partial work. Confirm unchanged output slots, cleanup,
   retained work and peak history, and rolled-back emissions. Exercise
   aliasing, reuse, conversions and fusion wherever the affected path can
   reach them. Use the static unit tests for internal ledger transitions
   and the public resource, planner and composition checks for observable
   behavior. See the [test matrix](testing.md#choose-tests-for-the-change).
4. Capture v1 and each v2 policy with the same inputs and output guarantee.
   Compare resource deltas within a mode. Run `benchmark-audit` for
   complete inventory, admission and lifecycle checks. Use the
   incremental refusal sweep for affected work gates and the instrumented
   recount when event prices or coverage change. Both are documented in
   `benchmarks/registrations/README.md`. Verify the source-level derivation
   of each changed price or bound alongside the replay.
5. Document intentional changes to deterministic counters, admission or
   route selection. For a prepared-call performance decision, run
   [guarded qualification](../performance/qualification.md) on the
   uninstrumented builds.

## Connect a new built-in ID

A new route in an existing family needs a registered implementation,
request schema, checked description and replay fixture. It does not change
the family count. Give each implementation a unique versioned pin owned by
its family, for example `S52.inference.prepare.v1`.

For new families, insert the rows in `tools/specialists.json` in numeric
order. Use at least two digits, continuing from `S99` to `S100`. The
required set is cumulative through `ACTIVE_WAVE` in `tools/mesh_inventory.py`.
Change it only when the whole batch is ready. S01 through S50 remain
mandatory. B3, for example, adds S61, S62, S63, S65 and S91. Leave gaps
until the corresponding implementation lands. Enumeration positions can
change as gaps fill, so use the returned ID to identify a specialist.

Supply the slug, kernel and test paths, fixture function, benchmark function,
variant and sweep sizes and limits alongside the mathematical description.
For each new family declare the following metadata.

| Field | Meaning | S52 example |
| --- | --- | --- |
| `wave` | Required development batch | `B1` |
| `role` | K for a kernel, C for composition, V for verification | `C` |
| `inputs` | Versioned typed selectors for the primary example | `["inference.tree@1"]` |
| `capabilities` | Versioned services provided by this family | `["inference.messages@1"]` |
| `dependencies` | Services the implementation needs, with exact versions | `["inference.tree@1"]` |
| `guarantee` | Numerical guarantee for the declared operations | `exact` |
| `operations` | Observations with distinct request names and nonempty contracts | `inference.prepare`, `inference.total`, `inference.marginal` |

Dependencies describe implementation reuse. A caller passes the operands
listed on the operation page. For example, S53 can use message computation
internally while accepting a checked tree. The validator resolves dependency
versions and rejects cycles and duplicate providers. Keep the independent
role and capability checks in step with the requirements of each new batch.

- Add the primary kernel under `src/specialists/<area>/sNN_name.c` and
  list it in `cmake/library.sources`. Keep the
  route table alongside its module. For a new module, check dispatch in
  `src/registry/modules.c`. Add the module in dispatch order and map each
  owned payload kind explicitly. Enumeration filters IDs without registered routes.
- For a new payload kind, check its metadata in
  `src/api/value.c`, native ownership, cleanup, and
  `src/planner/signatures.c`. A replacement value
  must satisfy every bound or certificate the planner relied on.
- For a public format or declaration, update the installed header and
  its input, lifetime and failure contracts. Check the selector and
  descriptor mappings, public-header isolation and linkage, generated
  references and the installed consumer using the
  [documentation workflow](documentation.md).
- Update the metadata in `tools/specialists.json` and the task and boundary
  notes in `tools/manual_specialists.json`. Add the example to
  `tools/mesh_registry_docs.py` and describe any new request attributes
  in `tools/mesh_request_schemas.py`.
- Add the mathematical explanation under `docs/mathematics/`. Set the
  reference case's `math` file and include the exact ID as a separate word
  in a level-two heading in that file. Check the generated anchor.
- Assign each new test program and every specialist it exercises in
  `tests/harness/suites.tsv`. Include the family's representative test.
  Use a unique program name across suites. The replay checker requires
  a native mathematical check for each pin and ordered operand/result
  domain combination, even when the generated example covers it.
- Include the fixture in `tests/harness/corpus.c` and the benchmark in
  `benchmarks/workloads.c`. Run `python3 tools/mesh_registry_docs.py --contracts-only`
  to regenerate the registry IDs, fixture and benchmark manifests and contracts.
  Run `make -j1 route-index` to refresh the compiled route lookup tables.
  The layout check expects one entry per specialist in both manifests.
  Add a boundary check and a fixture for each new result variant. Verify
  the answer against an independent calculation. Extend the benchmark
  inventory below before [generating the first result tables](documentation.md#first-replay-for-a-new-specialist)
  and following [the test guide](testing.md).

## Extend the registration benchmarks

1. Add each pin in compiled order to `benchmarks/inventory/registrations.json`.
   Record its exact contract, independent oracle receipt and family
   benchmark coverage. Update `benchmarks/inventory/workloads.json` for
   new or changed family workloads. Connect each new ID to a successful
   pinned call with ordered operand and result domain receipts. For
   changed oracle shapes, reconcile `benchmarks/registrations/oracle_counts.json`
   with distinct prepared observations. Run
   `python3 benchmarks/registrations/sources.py` to refresh the shared
   Make and CMake list.
2. Add or update the pin's design in `benchmarks/registrations/comparisons.json`.
   Each implementation needs a checked conventional method and three
   comparison levels with memory-admission trials. For a new grid source
   update the owner mapping in `benchmarks/registrations/report.py`. For
   new payload kinds check the typed fingerprint traversal in
   `benchmarks/registrations/probe_payload.h`.
3. For an inventory change, reconcile the v2 enrollment list and count
   checks in the catalogue, work contracts and registration integration
   tests with the new registry. Run `python3 benchmarks/inventory/catalogue.py`
   and `make -j1 benchmark-registration-test`. Use a complete
   [audit](../performance/benchmarking.md#audit-complete-coverage) to
   check the unfiltered capture against the compiled registry.
   Run the family report check when its workloads or report tooling change.

The inventory section of `benchmarks/registrations/README.md` has the
full command with the compiled registry dump.
