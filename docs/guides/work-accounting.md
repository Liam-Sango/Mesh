# Measure work and choose a work policy

`mesh_context_create` uses `mesh.work.v1` with a default lifetime ceiling of 100,000,000 units. Work is shared by imports, planning, execution and exports in that context. Take `mesh_context_usage(ctx)` snapshots around the phase you want to measure and subtract `charged_work`. Compare budgets and charges using the same model, policy, library build, input and route. Work units describe library accounting and have no fixed conversion to time or to units of another model.

## How v1 admits work

A successful admission check verifies headroom. The check itself sets aside no units. A plan checks its run estimate after planning and checks again on execution because intervening calls may spend work. Individual v1 kernels can prepay an allowance. Their covered work draws from that allowance, and a debit beyond it fails even when the context has spare capacity. The full prepaid work ceiling stays charged after the kernel returns. It can cover loops with no separate debit for each visit, so the difference between the prepaid ceiling and recorded internal debits cannot be interpreted as refundable work.

## Select an experimental v2 policy

Use `mesh_context_create_v2` to evaluate `mesh.work.v2` in a fresh context. Select the policy for the workload.

| Policy | When work is admitted | What a caller can observe |
| --- | --- | --- |
| `MESH_WORK_GUARANTEED` | Compilation checks the selected plan’s whole-run work bound after planning. Each run checks the current balance and reserves that bound before execution. | A plan can require more starting work than it eventually consumes. Memory limits, numerical guards and allocator failures still apply. |
| `MESH_WORK_INCREMENTAL` | Compilation checks for one unit of entry work after planning. Execution admits bounded steps as it proceeds. Some paths require one indivisible kernel reservation. | A compiled plan may charge earlier steps and return `MESH_BUDGET` at a later step. Recover by starting the call again under suitable resources. |

Both policies release unused v2 reservations when their scopes end. Consumed work remains charged. Calls produce results only after success. The current build’s coverage and remaining proof work are described in the [development accounting notes](../development/resource-accounting-v2.md#implementation-status).

For example, [`mesh_sampler_draw`](../reference/api/mesh.md#mesh_sampler_draw) checks the bound for the full bit limit before reading the first bit. V1 prepays that bound. Both v2 policies reserve it, even when the draw ultimately needs only a few bits. If the draw exhausts its bits, [replay the prefix](error-recovery.md#preserve-state-for-a-retry).

```c
MeshContextConfigV2 config = {
    .version = MESH_CONTEXT_CONFIG_V2_VERSION,
    .config = mesh_config_default(),
    .work_model = MESH_WORK_MODEL_V2,
    .work_policy = MESH_WORK_INCREMENTAL,
    .work_limit = 1000000
};
MeshContext *ctx = NULL;
MeshApiStatus status = mesh_context_create_v2(&config, &ctx);
if (status == MESH_OK) {
    MeshWorkDiagnosticV2 initial = mesh_context_work_diagnostic_v2(ctx);
    /* Record initial.available_work before importing operands. */
    (void)initial;
    mesh_context_destroy(ctx);
}
```

`work_limit` overrides `config.budget.work_units`. The other budget fields still apply, and context allocation and initialization spend some of the v2 work limit. A zero v2 work limit therefore returns `MESH_BUDGET` without creating a context. A failed creation provides only the returned status.

## Read headroom and consumption

Read `mesh_context_work_diagnostic_v2(ctx)` immediately after a trial call. The query uses no allocations. Preserve the call’s actual return code and copy the diagnostic’s borrowed phase text before a subsequent mutating call. Read these parts of the snapshot together.

- `resource`, `requested` and `remaining` identify the failing check when detail is available. For a work refusal they measure the request and available balance at that check. After unwinding reservations, `available_work` can be higher than the balance at the failure location.
- `charged_delta` measures work since the outer diagnostic reset. Use two `mesh_context_usage` snapshots for a chosen application phase. `direct_work + scoped_work` is lifetime consumption. `opaque_work` is included in that total and records trusted fixed charges such as fixed-price v2 extension probes.
- `reserved_work` is currently held capacity. `released_work` counts unused root capacity returned cumulatively. Multiple calls can reserve the same freed capacity, so check `issued_work_overflow` and `released_work_overflow` before using the totals.
- `largest_phase` records the largest accepted debit or indivisible kernel reservation since context creation. It excludes the whole-plan reservation. A run can still need greater starting headroom because of its earlier charges. `largest_reservation` includes whole-plan reservations.

For example, with a limit of 100 and 20 units already charged, reserving 60 leaves 20 freely available. A scoped debit of 12 brings consumption to 32 and reduces the reserved balance to 48. Closing the scope returns 48 units, raising freely available work to 68. The 12-unit debit stays in consumption.

For a work refusal with `MESH_BUDGET`, check the attempted operation’s `requested` and `remaining` against the context’s lifetime usage and current policy. For `MESH_INTERNAL` with `broken_proof`, save the inputs, library build, route, phase and diagnostic for investigation. A larger context limit cannot correct the admitted bound for that phase. A plan explanation is a separate charged operation, so capture it before a deliberate refusal or via a comparable plan in a fresh context. See the [field reference](../reference/types/configuration.md#meshworkdiagnosticv2) and [recovery guide](error-recovery.md).

## Migrate a workload trial

1. Record the v1 library build, requested policy, concrete input, selected route or pin, and outputs for representative inputs. Measure import, compile, run, and observation costs separately.
2. Create a fresh v2 context with one policy, an explicit work limit, and the same non-work limits. Register custom formats and operations through the [v2 callback API](extensions.md#experimental-v2-callbacks) using an explicit v2 pricing contract. Then import inputs again, recreate the graph, and compile a new plan. Handles stay tied to their original context.
3. Verify that the new context selects the expected routes and meets the original result and precision requirements. Route availability depends on v2 enrollment, and a pin still needs matching operands and compatible policy and bounds. Carry out the same observations and cleanup in both trials.
4. Repeat in a fresh context with the other policy if both are relevant. Establish work limits from measured calls across representative sizes and context lifetimes, including failures and repeated execution. Keep the model, policy, and build in the measurement record.

[Resource limits and memory admission](resource-budgets.md) · [V2 specification](../development/resource-accounting-v2.md) · [Historical captures](../development/accounting-history.md)

Runnable example — [Compare the three accounting modes and reproduce a work refusal](../../examples/resources/work_policies.c).
