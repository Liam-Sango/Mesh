# Configuration and policy fields

Use `mesh_config_default()` and `mesh_policy_default()` to initialize complete records. Change only the fields you mean to override. Zero-initializing a config loses the required ABI version and finite defaults. The [declarations](mesh.md) are generated from `mesh/mesh.h`. The defaults below follow `src/api/context.c`.

## MeshConfig and MeshAllocator

`api_version` must match `MESH_API_VERSION` (1). `budget` is copied into the context at creation. `allocator.user` is passed to each callback. Keep that state alive until destruction. Provide all three of `alloc`, `realloc`, `free` or leave them all null. Check for `MESH_INVALID` on invalid configuration, `MESH_NOMEM` on allocation failure and `MESH_BUDGET` when the context cannot fit.

## MeshBudget

All eleven fields have type `size_t`. Use nonnegative values representable on the target. A zero ceiling gives no allowance for positive charges of that kind. It does not request unlimited resources.

| Field | Default | Meaning and boundary |
| --- | ---: | --- |
| `work_units` | 100,000,000 | Cumulative charged work under `mesh.work.v1`. With zero, charged work cannot proceed. |
| `live_bytes` | 268,435,456 | Simultaneously tracked bytes, including context overhead. A zero limit cannot hold a context. |
| `output_bytes` | 16,777,216 | Cumulative charged output bytes. An output operation may fail after the computation succeeds. |
| `resident_bytes` | 0 | Host bytes already resident, charged against live storage. Zero declares none. Mesh does not own them. |
| `max_coefficient_bits` | 1,048,576 | Upper width of individual coefficients. A conservative bound can exceed the actual result. |
| `max_terms` | 1,000,000 | Structural term ceiling. Products and expansions can multiply term counts. |
| `max_rank` | 256 | Rank bound, including intermediate ranks. Zero excludes values with positive rank bounds. |
| `max_context_bits` | 16 | Mathematical context-width bound, for example shared Boolean controls. Independent of the number of C contexts. |
| `max_plan_candidates` | 256 | Limits candidate exploration in unpinned planning. Zero prevents automatic probes. A pinned call bypasses both candidate and state limits. |
| `max_conversion_depth` | 2 | Automatic conversion steps per operand, additionally bounded internally. Zero disables inserted conversions. Explicit requests remain possible. |
| `max_plan_states` | 8 | Width of the multi-operation frontier, capped by the candidate limit. Zero blocks unpinned route selection. Use 1 with a positive candidate allowance to retain one state. |

A resource or structural bound can lead to `MESH_BUDGET`. A search limit can leave the planner without an eligible route. Inspect the diagnostic and [search behavior](../../guides/graphs-and-plans.md) before attributing a failure to the kernel.

## MeshPolicy

| Field | Default | Effect |
| --- | --- | --- |
| `precision` | `MESH_PRECISION_EXACT` | Exact, enclosed or IEEE64 policy. A route still has to support the requested guarantee. |
| `compact_only` | true | Exclude routes marked dense. |
| `allow_dense` | false | Set true and clear `compact_only` to permit materialization. Both switches matter. |
| `prefer_memory` | false | Compare work before memory by default. True gives memory priority in route cost comparisons. |
| `use_abs_tolerance`, `use_rel_tolerance` | false | Enable the corresponding width checks. |
| `abs_tolerance`, `rel_tolerance` | 0 | Enabled values must be finite and nonnegative. An enabled zero contributes no allowance. See [interval widths](../../guides/precision.md). |
| `result_format` | `NULL` | One requested stored format for every published output. The plan copies this string. Leave it null when graph outputs have different formats. |
| `disable_fusion` | false | True excludes supported graph fusions, useful for comparison. |

## Metadata and accounting

`MeshValueInfo` describes the stored value. Use `format_id` and `semantic_kind` to identify it, `domain` and `guarantee` to choose an accessor, and `stored_bytes` to inspect storage. Check `bounds_known` and `logical_axis_count_known` before interpreting bounds or logical axes. `MeshAxisGroup` describes consecutive labels starting at `id_base`, with `count` axes of a common `arity`.

`MeshAccounting` reports cumulative `charged_work` and `emitted_bytes`, current `live_bytes`, high-water `peak_bytes` and a borrowed `work_model` identifier. The peak covers the lifetime of the context. A wrapper’s `stored_bytes` can exclude values it retains, so use the context counters to assess total live storage. See [resource budgets](../../guides/resource-budgets.md).
