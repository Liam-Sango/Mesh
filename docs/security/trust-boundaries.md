# Native callback and concurrency boundaries

## Contexts and workers

Confine a context and its handles to one execution stream at a time.
Reference counts, diagnostics, registration and work counters are mutable.
Use independent contexts for parallel work. Synchronize any shared
application data, including allocator state. Keep callback code loaded and
callback data live until the owning context has been destroyed. Follow
[the worker example](../guides/concurrency.md) to transfer ordinary copied
results between contexts.

Do not call back into the same context or legacy execution from an allocator,
probe, kernel, validator or decoder. In particular, do not release borrowed
handles, destroy their owner or change the registry mid-call. Return normally
with a status so the host can unwind the operation. A nonlocal exit bypasses
cleanup. These are caller obligations, not a runtime reentrancy lock.

## Allocators

Supply the complete callback set or use the defaults. Successful allocations
must provide independent storage of the requested size, with alignment
suitable for ordinary C objects, until released. Failed reallocation must
preserve the old object. Keep allocation and deallocation in the same
allocator domain. The caller must arrange any stronger alignment it needs
outside Mesh. See [memory management](../guides/memory-management.md).

## Registered extensions

Registration copies identifiers. Signature and documentation strings and
user data remain borrowed. Do not retain callback-local views, metadata
writers, output pointers or scratch. Store self-contained bytes, initialize
padding and report the exact count written. A validator must check the
payload against its metadata. For a zero-byte payload, never use the
implementation's backing sentinel as data.

Charge work and use scope scratch as described in [extensions](../guides/extensions.md).
Execution and validation share a scope. Free only a live allocation from
that scope. On a scope failure stop and propagate the status. The runtime
reclaims remaining scratch, discards incomplete values and preserves the
first recorded scope failure. It cannot detect a callback that reports a
false length while writing outside its capacity.

## Legacy descriptors

The caller owns format and operation descriptors and their parameters.
Keep format identity stable for the lifetime of all codes using it.
Plan callbacks declare work, scratch and payload sizes. Run callbacks
must honor the supplied bounds and initialize the full result. A zero-size
buffer may have a null data pointer. Decoder results are staged until the
callback succeeds. Never retain pointers to callback storage.

See the [ownership inventory](ownership.md) and [verification guide](verification.md).
