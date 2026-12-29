# Measure work, memory and output

Record the work model and policy, configured limits, starting residency,
observed charges and refusal phase for each case. Keep imports, compilation,
execution and extraction visible as separate phases when evaluating reuse.

## Measure a running context

Take `mesh_context_usage(ctx)` snapshots at the phase boundaries. Use
differences in `charged_work` and `emitted_bytes` for completed phases.
`live_bytes` is the tracked total at the sample point, including
`resident_bytes` declared by the caller. `peak_bytes` is the high-water
mark since context creation. Use a fresh context per variant when comparing
whole-context peaks, or the benchmark's explicit incremental trial for the
prepared-call peak above input residency.

| Quantity | What it answers |
| --- | --- |
| Charged work | How much of the work allowance was spent under the recorded model and policy? |
| Work admission | How much initial free work did the same deterministic trial need to pass its gates? |
| Tracked live peak | How much context-accounted storage was concurrently live within the measurement boundary? |
| Live-byte admission | What limit was required by the preflight and allocation checks for that trial? |
| Emitted bytes | What did the API count against the output allowance? |
| Process memory | What did a separate operating-system measurement report for the application and its allocator, stack and other allocations? |

Report charges and admission thresholds independently. An upper bound used
to admit a phase can be larger than the storage or work used on the measured
input. For work, compare adjacent limits only on the same route, policy and
event stream. If the resource cap changes the route or chunking, record the
observed boundaries and choices. Work units depend on the accounting model.
Measure elapsed time with a monotonic clock.

For v2 diagnostics, use `mesh_context_work_diagnostic_v2(ctx)`. Direct
and scoped work sum to the charge. Reserved capacity is held for a phase
and its unused balance is returned. Keep consumed work, reserved headroom
and the largest phase separate in analysis. See the [budget guide](../guides/resource-budgets.md)
and [v2 development specification](../development/resource-accounting-v2.md).

## Match the measurement boundaries

| Evidence | Byte and timing scope |
| --- | --- |
| Family comparison | Mesh reports tracked context storage. A conventional reference can use a bound derived from array sizes. Read the timing type to see which setup and checks were included. |
| Isolated registration | Mesh's memory-only trial applies an incremental cap above prepared input residency. The reference checks declared active result and workspace payload. Timed batches use prepared operands and include result disposal. |
| Application lifecycle | Include the host's preparation, import, compilation, execution, decoding and cleanup as required by the application. Measure process memory separately if the limit applies to the entire process. |

A successful calibration can coexist with a fixed-budget refusal. A
memory-only refusal with an unrestricted peak below the configured cap
indicates an admission gap. It does not identify a safe tighter bound.
A single-call deadline measures completion after the call and does not
interrupt it. The timed batches answer a separate throughput question.
Output emission is separate from live result storage.

## Investigate a refusal

Record which limit rejected the request and whether the call started. A
context can already exceed a trial's total live limit before execution.
A failed run keeps previously charged work and peak history, rolls back
staged emissions and releases temporary live storage. Capture live
storage before and after the run to verify cleanup.

For a complete prepared capture, use the resource audit in
`benchmarks/registrations/README.md` to reconcile fixed, work-only and
total-live profiles. Review measured
outcomes and projections by pin, source and shape. Keep the tested limits,
status and retained outputs alongside the largest observed passing case.

[Design your workload comparison](methodology.md) · [Interpret benchmark fields](interpreting-results.md)
