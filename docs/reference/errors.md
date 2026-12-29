# Status codes and ownership

[Recovery guide](../guides/error-recovery.md) · [Memory management](../guides/memory-management.md)


| Status or object | Contract |
| --- | --- |
| `MESH_OK` | The requested operation succeeded. Follow the producing function’s output ownership contract. |
| `MESH_INVALID` | An argument, descriptor, attribute, context, shape, or operation-specific data guard failed. Check the typed header and diagnostic. |
| `MESH_UNSUPPORTED` | The selector, domain, operation variant, or requested API is unsupported. Registry descriptions use this status for unknown IDs. The v1 extension registration functions return it on a v2 context. |
| `MESH_NO_ROUTE` | The planner found no eligible route within the permitted search. Inspect the diagnostic for format mismatch, a missing registration, or `search_limit`. |
| `MESH_BUDGET` | A checked work, live-byte, output, coefficient, rank, term, or other resource bound exceeded the available allowance. Conservative admission can refuse before executing a kernel. |
| `MESH_RANGE` | A checked extent, arithmetic result, index, or numeric conversion falls outside the supported range. Use the format-specific contract to identify the limit. |
| `MESH_GUARANTEE` | The requested precision, interval tolerance, or a proof obligation such as a certified nonzero pivot could not be met. |
| `MESH_NOMEM` | The allocator could not supply storage. Tracked budget admission and allocator success are separate checks. |
| `MESH_STALE_PLAN` | The registry generation, input signature or identity, or an intermediate result envelope no longer matches the compiled plan. Recompile with representative inputs from the same context. |
| `MESH_BUFFER_SMALL` | Check the output capacity against `mesh_plan_output_count(plan)` first. A plan with enough slots can still propagate this status from an S59 `circuit.sample` node. For that route or `mesh_sampler_draw`, replay the full bit prefix and append independent fair bits to continue the same draw. |
| `MESH_INTERNAL` | An internal kernel or library invariant failed. A v2 reservation or callback overrun can report `broken_proof`. Preserve the failing phase, status and diagnostic when reporting it. |
| Value | `mesh_value_import`, `mesh_call`, `mesh_call_specialist`, `mesh_sampler_draw`, `mesh_tuple_get`, `mesh_value_retain`, adapters and plan output slots acquire one reference. Call `mesh_value_release` once for each reference. A successful alias can have the same pointer as an input, and repeated plan output nodes still acquire one reference per slot. |
| Graph and plan | Release graphs with `mesh_graph_release` and plans with `mesh_plan_release`. Graphs copy request attributes and output node lists. Plans own their compiled metadata and can outlive the graph. Run a plan with inputs belonging to its creating context. |
| Blob and native output | Start a blob at `{0}`. `mesh_plan_explain`, `mesh_registry_describe`, and `mesh_value_export` return blobs released by `mesh_blob_release` on the creating context. These calls charge emitted bytes. `mesh_value_get_i64` and `mesh_value_get_interval` write caller storage and charge emitted bytes. |
| Borrowed data | Registry IDs and value metadata strings are borrowed. Keep the owning context or value live. Treat diagnostic strings as valid until replaced by another call. `mesh_status_string` and `mesh_version` return static strings. |
| Context and callbacks | Release values, graphs, plans and blobs before context destruction. The context borrows allocator and extension user data, plus extension signature and documentation strings, through destruction. A sampler borrows its bit callback and user data for the draw. Use extension metadata views, scratch storage and payload destinations only within their documented callback lifetimes. |
| Failure and accounting | A failed handle-producing call leaves the caller’s destination intact. Release a pre-existing output before reusing its storage, or hold its reference separately until replacement succeeds. Failed plan runs publish no result slots. Planning and admitted work can remain charged. Releasing a value or blob reduces live storage without refunding emitted bytes. |

## Retry and cleanup

A failed call or plan run leaves result handles untouched. A failed plan run restores emitted bytes, while charged work and historical peak storage persist. A successful run transfers one reference per output position, including duplicate outputs. See [recovery by status](../guides/error-recovery.md), [work accounting](../guides/work-accounting.md) and [planner refusals](../guides/graphs-and-plans.md#diagnose-a-search-refusal).
