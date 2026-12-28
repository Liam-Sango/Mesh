# Set and diagnose resource budgets

Start with a representative small input. Measure the cost of import, planning, execution, observation and cleanup. Size a production context for the lifetime of that context, including how many times a plan will run.

```c
MeshConfig cfg = mesh_config_default();
cfg.budget.live_bytes = 64u * 1024u * 1024u;
cfg.budget.resident_bytes = 8u * 1024u * 1024u;
cfg.budget.output_bytes = 1024u * 1024u;
MeshContext *ctx = NULL;
MeshApiStatus status = mesh_context_create(&cfg, &ctx);
```

This reserves 8 MiB of the 64 MiB limit for data owned by the host. Less than 56 MiB remains for values because the context and execution state also need storage. Use `mesh_context_usage(ctx)` only after checking creation succeeded. Destroy the context after releasing its objects.

## Locate the pressure point

| Symptom | Inspect | Try |
| --- | --- | --- |
| Import fails immediately | Descriptor size, initial live bytes, coefficient width | Check units and the largest bound before increasing memory. |
| Compilation fails | Candidate limit, conversions, intermediate rank | Constrain output format, simplify the graph or check compatible direct edges. |
| Later runs fail | Work already charged and bytes already emitted | Size the context for the batch or retire it after a bounded number of requests. |
| Export fails after successful execution | Remaining output allowance and requested shape | Select a smaller region if the caller can use it. |
| Live storage stays high after cleanup | Retained handles, tuple children, explanations and wrapper ownership | Record every acquisition and release. |

At each boundary, compare `charged_work` and `emitted_bytes` from two
`mesh_context_usage(ctx)` snapshots. Their differences describe the phase.
`peak_bytes` is the highest live storage seen since context creation.
Subtracting peaks does not measure a phase’s temporary storage.

## Default work admission and reservations

The default context allows 100,000,000 cumulative work units. Imports,
planning, execution and exports share that allowance. Compiling a plan
checks that a run fits the remaining budget. Each run checks again because
intervening calls may have used some of it. A successful check alone spends
no units. A plan can require more headroom than the eventual charge because
the planner must cover every operand accepted by its signature.

Under `mesh.work.v1`, a kernel can prepay a ceiling. Its internal charges
draw from that ceiling, and an excessive debit fails even when the context
has spare capacity. The whole reservation stays charged on return, including
on failure. Some loops are covered by the fixed reservation without a debit
per iteration. Subtracting internal debits from the reservation therefore
does not measure wasted work or an amount safe to refund.

Bounds and charges can change as algorithms change. For example, a short
rational reduction can use machine-word Euclidean division, while larger
operands require multiprecision division. An imported rational vector whose
canonical entries are all integers can avoid denominator growth in some
plans. A different input may invalidate that proof. Recompile on
`MESH_STALE_PLAN` and remeasure representative workloads after upgrades.

## Evaluate the experimental v2 policies

The development branch also accepts an explicit model, policy and lifetime work allowance. Existing calls to `mesh_context_create` continue to select v1. The separate limit overrides `config.budget.work_units`. Zero is a real limit and cannot fund context creation.

```c
MeshContextConfigV2 cfg2 = {
    .version = MESH_CONTEXT_CONFIG_V2_VERSION,
    .config = mesh_config_default(),
    .work_model = MESH_WORK_MODEL_V2,
    .work_policy = MESH_WORK_INCREMENTAL,
    .work_limit = 1000000
};
MeshContext *trial = NULL;
MeshApiStatus created = mesh_context_create_v2(&cfg2, &trial);
if (created == MESH_OK) {
    MeshWorkDiagnosticV2 initial = mesh_context_work_diagnostic_v2(trial);
    /* Inspect initial.available_work before importing operands. */
    (void)initial;
    mesh_context_destroy(trial);
}
```

With `MESH_WORK_GUARANTEED`, the planner checks a whole-run capacity estimate and execution reserves it again after planning. With `MESH_WORK_INCREMENTAL`, a compiled plan can consume work and later refuse a phase. Some kernels still require one indivisible reservation. Neither policy automatically retries a failed call. Context ownership, memory limits, numerical guarantees and output limits still apply.

Use `mesh_context_work_diagnostic_v2` immediately after a call. The snapshot requires no allocation. A work refusal reports the requested amount and the available balance for the failed step. An overrun inside an accepted allowance reports a broken proof and `MESH_INTERNAL`. Save the input, build and plan explanation for investigation. Avoid retrying the same plan under a larger limit as a remedy for a broken proof.

Direct and scoped work sum to consumption. Opaque callback charges are a subset. Released work counts unused capacity returned to the context. It may exceed the configured limit over repeated runs. A release never removes a prior charge. Use `issued_work_overflow` and `released_work_overflow` before interpreting cumulative diagnostics.

The [v2 specification and status](../development/resource-accounting-v2.md) describe outstanding pricing and proof work. No conversion factor relates v1 and v2 work. Retain separate baselines for each policy and route.

## Admission and observed memory

A pinned call still builds a plan. The planner estimates temporary storage
and retained results before running each kernel. It checks the maximum
overlapping storage against the space left after resident inputs and plan
objects. During execution Mesh checks each allocation against the context
limit. A successful run may use less than its admission estimate.

For example, sparse matrix composition can reserve slots for entries that
cancel. A tensor contraction may use much smaller integers than its bound
allows. To investigate a refusal, compare otherwise identical requests
in fresh contexts and vary one limit at a time. Keep the input representation
and requested output unchanged. A low observed peak on one input cannot
establish a safe bound for every input of that shape.

## What a failed run leaves behind

A failed `mesh_plan_run` leaves caller output slots unchanged. The same rule
applies to the result of a single routed or pinned call. Before a retry,
take another usage snapshot and inspect these counters separately.

| Counter | Effect of a failed plan run |
| --- | --- |
| `charged_work` | Work already charged remains spent, including checks before a rejection. |
| `emitted_bytes` | The run restores the pre-run count. Prior successful emissions still count. |
| `live_bytes` | Temporary values and staged references are released. Caller-owned inputs and the plan remain live. |
| `peak_bytes` | The high-water mark can increase even if all temporary allocations are released. |

A later export is a separate call. An export refusal does not undo the
successful calculation. Release the result when finished or retry with a
smaller supported region. Releasing a blob frees its storage without refunding
a successful emission.

A work unit is a library accounting quantity. Do not convert it to seconds using a fixed ratio.

[Default limits](../reference/types/configuration.md) · [Measurement protocol](../performance/methodology.md)
