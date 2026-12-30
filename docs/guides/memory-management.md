# Memory management and ownership

Each successful acquisition has its own release obligation. A context holds the allocator, diagnostics, registration state and resource counters. Finish its dependent objects before destroying it.

| Acquisition or access | Lifetime | Cleanup |
| --- | --- | --- |
| `mesh_context_create` or `mesh_context_create_v2` | Application-owned context | `mesh_context_destroy` after all handles and blobs |
| Import, successful call, retained value | One owned reference per success | `mesh_value_release` |
| `mesh_tuple_get` | Independently acquired child, even when the tuple stays alive | Release the child once |
| Graph creation | Owns copies of requests and its output selection | `mesh_graph_release` after successful compilation or when abandoned |
| Plan compilation | Owns compiled state, requires compatible live inputs at run time | `mesh_plan_release` |
| Successful plan run | One owned reference per published output position | Release each position |
| Export, description blob or plan explanation | Owned byte buffer | `mesh_blob_release(ctx, &blob)` once |
| Diagnostic strings | Borrowed until the next mutating call | Copy before cleanup if needed |
| Registry IDs and metadata strings | Borrowed | Keep the relevant owner alive |

See [caller obligations](../security/threat-model.md) and the
[internal ownership inventory](../security/ownership.md) for the boundaries
between caller storage, borrowed views and Mesh allocations.

## Replace a value safely

Plans retain an additional reference for each inference model, checked
tree, messages or Schur input. Keep your own reference to pass the original
handle on each run. Releasing the plan drops its references. Account for
the retained storage when several plans are live.

Use a separate result pointer initialized to `NULL`. Only after success release the old reference and store the new one. Two pointers to the same value do not establish two owned references. Call `mesh_value_retain` and check its status if another owner must release independently.

## Handle partial failure

Initialize blobs with `{0}` and handles with `NULL`. Check the status after each acquisition. Copy any useful diagnostic immediately. Release acquired children, result slots, blobs, plans, graphs and input handles on the cleanup path. A nonzero handle count makes context destruction return `MESH_INVALID`. The context remains live. Release outstanding references and retry destruction. Track outstanding handles explicitly so cleanup does not depend on successful execution.

A plan may return the same value at several output positions. Each successful
position owns a reference, even when the pointer equals an input. Release
each position once. On failure none of the slots receives a new reference.
See [retry accounting](resource-budgets.md#what-a-failed-run-leaves-behind)
before attempting another call on the same context.

## Custom allocation

Leave all allocator callbacks null for the library defaults, or provide `alloc`, `realloc` and `free` together. Partial callback sets are invalid. Keep the user state alive through context destruction. Use compatible allocation, resizing and deallocation semantics across all three callbacks. An allocation failure and a resource refusal have different statuses.

[Ownership reference](../reference/errors.md) · [Host integration](application-adapter.md) · [Concurrency](concurrency.md)

Runnable example — [Track allocations across context destruction](../../examples/integration/allocator.c).
