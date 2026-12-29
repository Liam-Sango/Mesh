# Recover from a failed Mesh call

Save the returned `MeshApiStatus`. If a live context is available, read `mesh_context_diagnostic(ctx)` immediately and copy any message, operation ID or implementation ID you need to keep. On v2, also take an allocation-free `mesh_context_work_diagnostic_v2(ctx)` snapshot. Some validation paths only return a status, so a diagnostic can be empty or describe a previous call. Use `mesh_status_string(status)` for a fallback description. A diagnostic node of `UINT32_MAX` means no graph node was identified.

## Choose the next action

| Status | Recovery |
| --- | --- |
| `MESH_INVALID` | Check required arguments, descriptor type and byte size, nonempty attribute keys, ordered axes, and context ownership. For destruction, release all live values, graphs, plans and blobs, then retry. An operation-specific guard can also reject a validly formed request. |
| `MESH_UNSUPPORTED` | Check the selector, domain or variant against the typed format reference. Use the extension registration API for the context’s work model. |
| `MESH_NO_ROUTE` | Compare the request with registered operand order, formats, attributes and numerical policy. A pin requires direct format matches. Check candidate, state and conversion limits when the diagnostic indicates incomplete search. |
| `MESH_BUDGET` | Find the resource that blocked admission. Compare work and output counters with the lifetime caps. Check live storage including host residency, structural ceilings and the size of indivisible stages. Release unused live objects for memory headroom. For a larger fixed context limit, recreate the context, inputs and plan. |
| `MESH_RANGE` | Check coefficient or result magnitude, dimensions and index widths, and the destination scalar type. Where supported, choose an accessor or export that can represent the result. |
| `MESH_GUARANTEE` | Check requested precision, tolerance, arithmetic environment and data-dependent certificates such as a nonzero pivot. Change the mathematical contract only if the application can accept it. |
| `MESH_NOMEM` | Check host memory and the configured allocator. After recovery, allow for any charged work left by the failed attempt. |
| `MESH_STALE_PLAN` | Check each input for a null handle or a different context. Supply the original inference or Schur handle where identity is required. Recompile for changed signatures or after successful extension registration. |
| `MESH_BUFFER_SMALL` | For `mesh_plan_run`, check the array against `mesh_plan_output_count(plan)`. If it has enough slots, look for a failing `circuit.sample` node in the diagnostic. Bit exhaustion in that node or in `mesh_sampler_draw` requires replaying the draw. |
| `MESH_INTERNAL` | Save the smallest reproducer, the library build, plan or pin, inputs and diagnostics. On v2, `broken_proof` identifies an admitted work allowance or callback contract that was exceeded. |

See the [status and ownership reference](../reference/errors.md), [resource ceilings](resource-budgets.md) and [search refusal guide](graphs-and-plans.md#diagnose-a-search-refusal).

## Preserve state for a retry

A failed handle-producing call preserves the caller’s output slots. Keep ownership of any previous contents. During a failed plan run Mesh releases staged results and temporary references and restores the emitted byte counter to its pre-run value. Charged work and peak memory remain visible. An export refused after a successful run leaves that result available for a different supported target or smaller region. Releasing blobs and values recovers live bytes while past charges remain in their lifetime counters.

For an exhausted draw, replay the complete prefix from bit zero, including bits used by rejected candidates, then append independent fair bits. Discarding exhausted draws and restarting on a fresh stream can bias sampling.

- For [`mesh_sampler_draw`](../reference/api/mesh.md#mesh_sampler_draw), record successful callback reads as they happen. Increase `bit_limit` if it blocked the draw. The callback’s reads and other external effects remain observable after failure.
- For [`circuit.sample`](../reference/operations/circuit.sample.md), supply the extended `bits` list in a new request. A graph copies its attributes, so rebuild the graph with the new request and recompile before retrying a plan. Editing the caller’s original list leaves the compiled draw unchanged.

For a work-limited v2 run, a fresh attempt starts from the beginning and may need to pay the same prefix charges again. Consult the [work diagnostic](work-accounting.md#read-headroom-and-consumption) before deciding whether the same context has capacity left.
