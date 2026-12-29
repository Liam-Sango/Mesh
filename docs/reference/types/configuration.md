# Configuration and policy fields

Use `mesh_config_default()` and `mesh_policy_default()` to initialize complete records. Change only the fields you mean to override. Zero-initializing a config loses the required ABI version and finite defaults. The [declarations](mesh.md) are generated from `mesh/mesh.h`. The defaults below follow `src/api/context.c`.

## MeshConfig and MeshAllocator

`api_version` must match `MESH_API_VERSION` (1). The context copies the budget and allocator table at creation and borrows `allocator.user` until destruction. Provide all three of `alloc`, `realloc`, `free` or leave them all null to select the library allocator. Return suitably aligned storage. A failed `realloc` must preserve the original allocation. Free storage with the matching callback. Check for `MESH_INVALID` on invalid configuration, `MESH_NOMEM` on allocation failure and `MESH_BUDGET` when the context cannot fit.

## MeshBudget

All eleven fields have type `size_t`. Use nonnegative values representable on the target. A zero ceiling gives no allowance for positive charges of that kind. It does not request unlimited resources.

| Field | Default | Meaning and boundary |
| --- | ---: | --- |
| `work_units` | 100,000,000 | Cumulative charged work under `mesh.work.v1`. For v2, `MeshContextConfigV2.work_limit` replaces this field. |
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

## MeshContextConfigV2

`mesh_context_create_v2` selects the experimental model for a new context. Both the model and work policy are fixed for that context’s lifetime.

| Field | Required value or effect |
| --- | --- |
| `version` | `MESH_CONTEXT_CONFIG_V2_VERSION`. This versions the record layout. |
| `config` | A complete `MeshConfig`. Initialize it with `mesh_config_default()` and override the applicable limits and allocator. |
| `work_model` | `MESH_WORK_MODEL_V2`, the identifier `mesh.work.v2`. |
| `work_policy` | `MESH_WORK_GUARANTEED` checks and reserves whole-run work for a plan. `MESH_WORK_INCREMENTAL` admits work in steps and can refuse after earlier steps have executed. |
| `work_limit` | Explicit cumulative limit in v2 units. This `size_t` field overrides `config.budget.work_units`. Context creation itself consumes work, so zero or an insufficient limit returns `MESH_BUDGET`. |

On failure, context creation leaves the destination unchanged. An invalid selector or configuration returns `MESH_INVALID`. Memory admission and allocator failure can return `MESH_BUDGET` and `MESH_NOMEM`, respectively. See [migration and measurement](../../guides/work-accounting.md).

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

## MeshWorkDiagnosticV2

`mesh_context_work_diagnostic_v2` returns this record by value without allocating. Its `version` is `MESH_WORK_DIAGNOSTIC_V2_VERSION`. A null context or a v1 context yields `code == MESH_INVALID`. For a valid v2 context, check the called function’s return value first and read the diagnostic before making another call that could replace it.

| Fields | Interpretation |
| --- | --- |
| `code`, `resource`, `node`, `phase` | Recorded status, limiting resource, graph node and phase. `MESH_RESOURCE_NONE`, `UINT32_MAX` or a null `phase` indicate unavailable detail. Copy borrowed phase text for a durable record. |
| `requested`, `remaining` | Amount needed at the failing check and allowance available there, in the named resource’s units when recorded. A scoped refusal can describe the current scope’s balance. |
| `policy`, `work_limit` | The selected v2 policy and lifetime work ceiling. |
| `charged_delta` | Work consumed since the last outer diagnostic reset. |
| `direct_work`, `scoped_work`, `opaque_work` | Cumulative direct and scoped consumption sum to `MeshAccounting.charged_work`. Opaque fixed callback charges are already included in that sum. |
| `available_work`, `reserved_work` | Freely available capacity and currently held capacity. Their sum with consumed work equals `work_limit`. |
| `peak_reserved_work`, `largest_reservation`, `largest_phase` | Lifetime highs for total outstanding capacity, an individual reservation, and an accepted debit or indivisible kernel reservation. `largest_phase` excludes the whole-plan reservation. |
| `issued_work`, `released_work` | Cumulative capacity issued to root reservations and unused capacity returned from them. Either total can exceed the lifetime limit. Check its corresponding overflow flag for saturation. |
| `resident_bytes`, `owned_live_bytes` | Caller-declared resident bytes and the remaining tracked live storage, including Mesh overhead. Together they equal `MeshAccounting.live_bytes`. |
| `broken_proof` | An admitted work bound or callback contract was exceeded. The operation returns `MESH_INTERNAL`. |
