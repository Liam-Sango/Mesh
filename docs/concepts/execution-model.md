# From host data to a result

A context owns the registry and accounting state for one sequence of
calculations. Values belong to that context. The host controls the
lifetime of each acquired handle and decides which observations to export.

| Stage | What the host supplies | What to check |
| --- | --- | --- |
| [Create](../reference/types/configuration.md) | Allocator and lifetime limits | Keep allocator state alive. Select the work model at creation. |
| [Import](../guides/importing-data.md) | Selector and typed descriptor | Check dimensions, labels and domain. Inspect the resulting stored format. |
| [Request](../guides/calling-operations.md) | Operation, ordered operands and typed attributes | Check the requested precision and whether dense output is allowed. |
| [Compile](../guides/graphs-and-plans.md) | A graph and representative inputs for reuse | Inspect conversions, exposed outputs and the plan explanation. Keep the graph if recompilation may be needed. |
| Execute | Compatible input handles and enough output slots | Check status first. Work can remain charged after a refusal. |
| [Observe](../guides/extracting-results.md) | A scalar accessor, tuple index or export target | Inspect the actual guarantee. Check the remaining output allowance. |
| [Release](../guides/memory-management.md) | Every acquired reference, including explanation blobs | Release dependants before destroying the context. |

A one-shot `mesh_call` manages its temporary plan. Explicit graphs let the
host reuse a plan and request several results at once. Asking for a
previously hidden intermediate can prevent fusion or keep storage live
longer. If a later input fails the plan's signature check, rebuild from the
graph with the new inputs. See [recovery by failure](../guides/error-recovery.md).

## Three independent decisions

A compatible input format gets a route considered. The arithmetic and
requested [numerical guarantee](../guides/precision.md) determine whether
it can deliver an acceptable answer. The context's [work policy](../guides/work-accounting.md)
and storage limits determine whether the calculation can proceed.
For example, a valid sparse matrix product may be refused because a
conservative bound on fill exceeds available storage. Relaxing an interval
tolerance would not change that bound.

Use one context serially and follow the [worker isolation guide](../guides/concurrency.md)
for concurrent requests. Store application data in a host-defined format
when it must survive a process restart. Handles and private payloads have
no portable persistence contract.
