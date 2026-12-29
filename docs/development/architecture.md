# Library architecture

Start with the [workflow guide](../tutorials/fields.md) to trace a calculation from
typed input to result. The paths below refer to the source checkout.

## Source layout

The shared source list is `cmake/library.sources`. Every listed C file is
compiled into the library. Example applications and development programs
live outside `src/`. Run `python3 tools/check_layout.py` to compare the
manifest, private header locations and [implementation map](coverage.md)
with the files on disk.

| Directory | Ownership |
| --- | --- |
| `include/mesh/` | Installed headers. Start with `mesh.h`, then select an adapter or a typed format. |
| `include/internal/` | Private layouts and interfaces. API layouts live under `api/`. The registry owns route and module declarations. Specialist headers mirror the kernel directories. |
| `src/api/` | Single requests in `call.c`, context lifetime and configuration in `context.c`, diagnostics in `diagnostics.c`, work admission and scopes in `work_ledger.c`, value access in `value.c`, native payload construction in `native.c`, bounded exports in `blob.c`. |
| `src/core/` | Execution accounting, checked numeric primitives, intervals, labelled vectors and the original family registry. |
| `src/registry/` | Built-in module lookup and import dispatch in `modules.c`, route descriptions in `catalogue.c`, context-local registration in `extension.c`. |
| `src/planner/` | Graph mutation in `graph.c`, request ownership in `request.c`, reuse checks in `signatures.c`, route and conversion search in `routes.c`, pattern matching in `fusion.c`, state selection in `frontier.c`, orchestration in `compile.c`, numerical checks in `validation.c`, execution in `execute.c` and plan descriptions in `explain.c`. |
| `src/specialists/` | One primary C file per specialist, grouped by domain. Shared route tables and helpers sit next to their kernels. |
| `src/adapters/` | Typed wrappers around the public request interface. |
| `examples/`, `tests/` | Compilable applications, independent references, failure cases and consumer checks. |
| `tools/`, `benchmarks/` | Offline documentation checks, registry introspection and comparative measurements. |

### Trace a call through the source

For `mesh_vector_dot`, start in `src/adapters/adapters.c` and find the
`function.contract` request. The general call path creates a graph with two
input slots and one requested result. The planner asks candidate modules for
output metadata and resource bounds. Follow `call_impl` in
`src/api/call.c` to see how the temporary graph
is compiled, executed and released.

- For two CP values, `src/specialists/algebra/separated_module.c`
  registers `S15.cp.contract.v1`. The `cp_reduce` kernel in
  `src/specialists/algebra/s15_separated_functions.c` contracts factors locally.
- For two tensor trains, `src/specialists/linear/tensor_module.c`
  dispatches to `mesh_tensor_run_contract` in
  `src/specialists/linear/s18_tensor_train.c`.

The host API stays the same while the input format changes which kernel is eligible.

For an unexpected refusal, identify the phase first. A failure during import
usually points to the schema, storage bounds or malformed input. A planner
refusal calls for checking candidate formats, policy and budget. During
execution, inspect the node in the context diagnostic and its dynamic guards.

## From request to publication

The public call, graph and plan interfaces share the same execution path.
To investigate a difference between a pinned and a routed result, follow
the first step where their inputs or policies diverge.

| Step | Implementation | What to inspect |
| --- | --- | --- |
| Capture | `api/call.c`, `planner/graph.c`, `planner/request.c` | The single-call wrapper borrows handles. The graph copies request data and records dependencies on earlier nodes. |
| Compile | `planner/compile.c`, `planner/signatures.c` | The plan copies requests and output order, marks live dependencies and captures the registry generation and representative input signatures. |
| Select | `planner/routes.c` | Compare the ordered formats, policy and metadata. A pin requires direct inputs. Automatic conversions consume probes and add their own work and storage bounds. |
| Compare alternatives | `planner/frontier.c`, `planner/fusion.c` | Preserve alternatives that expose different live metadata to later operations. The frontier has finite width. Fusion can change which nodes need storage. |
| Admit and run | `planner/execute.c` | Check generation, available resources and inputs. Re-probe conversions and operations against the actual metadata before invoking the selected kernels. |
| Publish | `planner/validation.c`, `planner/execute.c` | Validate published values and stage every reference before writing any caller slot. Release temporary values after their last use. |

Paths in this table start at `src/`. For a route chosen under unexpected
conditions, save the plan explanation and the policy. A successful plan
describes one admissible choice within [search limits](../guides/graphs-and-plans.md#diagnose-a-search-refusal).
A selected fusion that fails during compilation can trigger a retry without
fusion if probes remain. There is no general retry of failed kernels.

### Trace an accounting decision

Start in `src/api/context.c` to see which model and policy the context
uses. `mesh_context_create` uses v1. The versioned
`mesh_context_create_v2` opts into the development ledger. Follow
`src/planner/routes.c` for probes and v2 enrollment,
`src/planner/compile.c` for plan bounds and `src/planner/execute.c` for
run-time admission and publication. The list of enrolled implementation
IDs lives in `include/internal/registry/work_v2.h` and is read by
`src/registry/modules.c`.

`src/api/work_ledger.c` owns work charges, reservations and scope release
for calls through the API. For v2, trace committed debits and held capacity
as distinct quantities. Guaranteed plans check whole-run work capacity.
Incremental execution can refuse before its next funded phase and unwind
through the same output and ownership contract. Read the resource and
phase in `mesh_context_work_diagnostic_v2` and distinguish ordinary
exhaustion from `broken_proof`. Reviewer obligations and applicable
derivations are in [the v2 specification](resource-accounting-v2.md).

### Private interfaces and metadata

The built-in registry uses generated tables in `registry/index.h`. An
operation name or selector maps to slots in the original module order.
The planner examines context-local extensions separately. After changing
route declarations, run `make -j1 route-index` and check the updated tables
against the compiled modules. The explicit payload owner table in
`src/registry/modules.c` determines which module handles a native kind.

Under `include/internal/`, `planner/plan.h` owns the graph, plan, node and
signature layouts. `planner/steps.h` connects planner translation units.
A route visitor receives a transient candidate. Copy what must survive the
visit and respect the lifetime of shared fusion requests.
The first two conversion steps of each operand fit in the node. A longer
path owns a reference to additional storage shared by candidate states.
Retain that storage when copying a path and release it when discarding
a candidate, on failed compilation and on plan destruction.
`registry/routes.h` and `registry/modules.h` describe dispatch, while
`api/metadata.h` defines the internal kinds and layout indices.
Consumers should include installed headers only.

Check the kind before reading a layout slot. Slot zero can mean
`MESH_VECTOR_LENGTH` for a numeric vector or `MESH_RELATION_ROWS` for a
relation. A grouped product can represent many logical axes with one stored
axis group. Never use the logical count as an allocation length for stored
groups. Trace changes through import, probing, signature capture, execution
and destruction. Do not infer label equality from equal dimensions.

### Reuse and rollback

Compilation records structural assumptions and numerical bounds. Most
input slots use copied metadata. Inference model, tree and message slots
retain their representative handles to bind the data and decomposition
to that exact input and prevent address reuse. At run time, an incompatible
signature, changed registry generation or exceeded execution envelope can
produce `MESH_STALE_PLAN`. An admissible shape can still contain a zero
pivot or fail another data-dependent guard. Recompiling unchanged data will
not fix that guard.

Each published position owns a reference. A repeated output or input alias
counts once per position. Failed execution releases staged references and
restores the run's emission counter. Already charged work and historical
peak memory remain visible. See [accounting on failure](../guides/resource-budgets.md#what-a-failed-run-leaves-behind)
and the tests in `tests/integration/api_planner_test.c`.

## Maintaining execution contracts

- In public headers document lifetimes, failure behavior and special input conditions next to the declaration. Regenerate the [API reference](documentation.md) after editing a contract.
- In private headers document what crosses the file boundary. Use a named layout index wherever different kinds assign different meanings to the same slot. Update both producers and consumers, including destructors and plan signature checks.
- Keep a specialist’s resource estimate beside the corresponding algorithm when possible. Explain where the estimate includes temporary storage, coefficient growth and validation. A probe can succeed on a shape even when a later value-dependent check fails.
- When editing a kernel, preserve the order of admission, reservation, execution and cleanup. Release partial results on every failure path. Compare charged work, emitted bytes and peak storage alongside numerical outputs in the benchmark suite.
- Recheck routes and conversions through the public API. A pinned call alone cannot verify automatic selection. Compare the direct and routed cases under identical compiler flags and budgets.

### Reviewing a specialist change

Describe the mathematical object and its axis order at the point where
the representation is defined. For packed payloads, check each region's
alignment and size before allocating. Explain which cells own numeric
limbs, which cells are initialized, and when scratch storage can be reused.
Keep shape validation, numerical traversal and result publication distinct
where each phase has different failure or ownership rules.

For a resource estimate, identify the dimensions of each loop and the
widest intermediate. Distinguish a conservative bound from the events
actually charged on an early exit. Keep independent observation code in
the [registration benchmark](../performance/benchmarking.md).
Exercise exact limits, partial initialization and ordinary cleanup in the
test corpus before comparing the baseline and candidate across all routes.

Run `python3 tools/check_abi.py --cc cc --cxx c++` to compile each public
header twice in its own C and C++ translation units, and each private
interface twice in C. Four registry tables define file-local data and
are compiled only in the context of their owning source.

Use the [contributor checklist](implementing-specialists.md) to select
the affected registry, API, accounting and benchmark checks.

## Build directories

| Path | Contents |
| --- | --- |
| `build/make/lib/` | Static archive from the default Make target |
| `build/make/obj/` | Objects and dependency files, grouped by source directory |
| `build/make/examples/`, `build/make/tests/` | Programs built by `make test` |
| `build/make/tools/`, `build/make/benchmarks/` | Optional registry inspector and comparative benchmark |
| `build/cmake/` | Independent CMake configuration, targets and CTest results |
| `build/mesh-install/` | Local prefix from the README installation example |

`BUILD_DIR` replaces the Make root. Use the same value with `make clean` to
remove that configuration's known products. Other builds and installation
prefixes remain untouched. To change compiler flags, choose a fresh directory
or clean the previous configuration. Keep generated files out of the source
and public include trees.
