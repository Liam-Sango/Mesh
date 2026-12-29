# Diagnose a failed call

Start with the returned `MeshApiStatus`. With a live context, take a diagnostic snapshot before another call can replace it. The [recovery guide](guides/error-recovery.md) gives the next step for each status and explains what survives a failed call. For resource refusals, use [budget measurements](guides/resource-budgets.md) and, on v2, the [work diagnostic](guides/work-accounting.md#read-headroom-and-consumption).

## Interpret a concrete failure

If the first `field.materialize_tile` request fails, check both policy
switches before changing the memory ceiling. The default policy requires
compact routes. Set `allow_dense = true` and `compact_only = false` if the
application accepts a dense tile. If the result then exceeds the context’s
remaining output allowance, the call can still return `MESH_BUDGET`. See
the [one-byte refusal test](tutorials/fields.md#check-refusal-before-publication).

## Reduce the problem

1. Repeat a small import and inspect the resulting format and domain.
2. Compare the [registered signature](reference/operations/index.md) with every operand and attribute. Remove a pin if you expected the planner to convert inputs.
3. Check whether the request succeeds on its own. If the full graph fails, inspect intermediate growth and which nodes the caller observes.
4. For successfully compiled plans, inspect `mesh_plan_explain`. A failed compilation has no new plan to explain.
5. Verify the decoded value against a small independent example before scaling.

For a linker error, check that the application links `Mesh::mesh` or places the static archive after the consuming object files, with `-lm` where required. For a loader error, verify the shared library search path on the target system.

[Status and ownership contracts](reference/errors.md) · [Safe cleanup](guides/memory-management.md)
