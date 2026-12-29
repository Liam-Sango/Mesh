# Worker isolation and concurrency

Use one context per worker and keep its values, graphs, plans and blobs on that worker. Share immutable application descriptions only when the host can keep them valid for each import. Import separately into each context.

## Why context boundaries matter

The current context updates accounting, diagnostic buffers and registration state. Value retain and release update a reference counter. These operations do not provide synchronization for simultaneous use of the same handle. A mathematically immutable value still participates in mutable ownership and accounting.

The portability test runs four workers with independent contexts. On Windows it uses `CreateThread`. On POSIX it uses `pthread_create`. It does not establish concurrent access to a shared context or plan. This manual makes no shared-context or callback reentrancy guarantee. Avoid recursively entering the same context from a callback. Synchronize any allocator or extension user data shared by workers.

## Launch checklist

1. Establish supported floating-point settings in each worker before requesting interval operations.
2. Give each worker its own limits. The process can consume the sum of those limits plus caller storage and overhead.
3. Register required extensions on each context before compiling plans.
4. Return ordinary copied results to the host, then release dependent objects on their owning worker.

## Pass results between workers

Extract an integer or interval into application storage. For a blob, copy
the required bytes before releasing it on the originating context. Send
only the application-owned copy through a synchronized queue. If the next
worker needs a Mesh value, construct a supported typed descriptor there.
A copied pointer or a serialized native payload does not transfer context
ownership.

For implementation review, see `src/api/context.c`, `src/api/value.c` and `tests/integration/portability_test.c`. See also [precision](precision.md).

Runnable example — [Give each worker its own context](../../examples/integration/workers.c).
