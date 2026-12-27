# Diagnose a failed call

Save the returned `MeshApiStatus` first. After a failure with a valid context, inspect `mesh_context_diagnostic(ctx)` before another mutating call. Copy any strings needed for a log. A diagnostic can provide the graph node, operation, implementation and message. Some validation failures return only a status. Check the returned code even if a previous diagnostic remains.

| Status | First investigation |
| --- | --- |
| `MESH_INVALID` | Descriptor type and byte size, borrowed arrays, axis order, duplicate attributes, foreign handles or remaining live handles at destruction |
| `MESH_UNSUPPORTED` | Versioned selector, export target, domain or unavailable variant |
| `MESH_NO_ROUTE` | Operation spelling, operand order, conversion eligibility, result constraints and `search_limit` |
| `MESH_BUDGET` | Compare usage before and after the failed phase. Consider coefficient width, rank and terms as well as bytes. |
| `MESH_GUARANTEE` | Environment, requested precision, enclosure width or an unprovable guard such as a nonzero pivot |
| `MESH_RANGE` | Arithmetic overflow, checked dimensions or narrowing into a scalar accessor |
| `MESH_NOMEM` | Host allocator failure. Increasing a Mesh cap alone cannot supply memory. |
| `MESH_STALE_PLAN` | Input signature, changed registry or output validation envelope. Recompile from representative values. |
| `MESH_BUFFER_SMALL` | Allocate at least `mesh_plan_output_count(plan)` result slots. |
| `MESH_INTERNAL` | Stop relying on this call. Preserve the smallest reproducer, library version, policy, diagnostic and input description. |

## Interpret a concrete failure

If the first `field.materialize_tile` request fails, check both policy
switches before changing the memory ceiling. The default policy requires
compact routes. Set `allow_dense = true` and `compact_only = false` if the
application accepts a dense tile. If the result then exceeds the context’s
remaining output allowance, the call can still return `MESH_BUDGET`. See
the [one-byte refusal test](tutorials/fields.md#check-refusal-before-publication).

A diagnostic node equal to `UINT32_MAX` can mean that no graph node was
identified. The message, operation ID and implementation ID can be null.
Use `mesh_status_string(status)` for a fallback message.

## Reduce the problem

1. Repeat a small import and inspect the resulting format and domain.
2. Compare the [registered signature](reference/operations/index.md) with every operand and attribute. Remove a pin if you expected the planner to convert inputs.
3. Check whether the request succeeds on its own. If the full graph fails, inspect intermediate growth and which nodes the caller observes.
4. For successfully compiled plans, inspect `mesh_plan_explain`. A failed compilation has no new plan to explain.
5. Verify the decoded value against a small independent example before scaling.

For a linker error, check that the application links `Mesh::mesh` or places the static archive after the consuming object files, with `-lm` where required. For a loader error, verify the shared library search path on the target system.

[Status contracts](reference/errors.md) · [Resource limits](guides/resource-budgets.md) · [Safe cleanup](guides/memory-management.md)
