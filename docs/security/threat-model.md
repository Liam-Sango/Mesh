# Runtime threat model

Mesh runs in the application's address space. Protect caller memory, result
integrity and the availability of the embedding process. An application
might translate file, network or user data into an operation request.
Assume those data can contain inconsistent shapes, extreme sizes, invalid
indices, unsupported numeric values or expensive combinations.

| Boundary | Responsibility |
| --- | --- |
| External data to C objects | The host checks the wire encoding and actual lengths before constructing live, correctly typed objects. Never treat a serialized pointer or native descriptor image as a valid object. |
| C objects to Mesh | Mesh checks the operation's documented structural, domain and resource constraints. The host supplies valid memory and truthful extents for all referenced objects. |
| Plan to kernel | The implementation checks preconditions and admissible bounds, then uses only owned or borrowed storage with a valid lifetime. |
| Extension to runtime | Native callbacks are trusted. Mesh checks declared envelopes and completion before publication. It cannot isolate direct reads, writes, allocation or side effects performed by callback code. |
| Result to host | Use the actual result format, size, domain and guarantee. Release each acquired reference or blob through its owner. |

## Preconditions on the host

Use live handles from their originating context. Keep input objects and
transitive arrays readable, initialized, correctly aligned and stable for
the documented borrow. Supply terminated strings wherever the interface
takes a C string. Provide writable output slots of the specified size.
Keep inputs, outputs and library storage disjoint unless the operation
explicitly permits overlap. A non-null pointer or a matching descriptor
size cannot establish the validity of nested pointers.

Set explicit limits for the workload. Include external resident storage
where applicable. The [resource budget](../guides/resource-budgets.md)
measures the library's accounting model. Process memory also includes
allocator overhead, stacks, external code and other contexts. Timeouts,
process isolation and aggregate limits belong to the application. Use
separate workers with independent contexts for concurrent calls.

The [memory safety contract](memory-safety.md) covers failures with these
preconditions met. Also report concerns about ambiguous or impractical
preconditions. Include the affected revision and the caller's expectations
in a [private report](../../SECURITY.md).
