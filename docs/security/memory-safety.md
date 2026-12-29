# Memory safety contract

This is the engineering contract for Mesh's C11 runtime. It specifies what
implementations and reviews must establish. It does not certify every
specialist or make arbitrary native code safe. See the [threat model](threat-model.md)
for the caller's part of the contract and [ownership inventory](ownership.md)
for the paths responsible for enforcing it.

## Before reading or allocating

1. Check required arguments, context identity, supported kinds, arity,
   descriptor size and count/pointer relationships before consuming their
   contents. Validate indices and offsets against the actual extent. For a
   range starting at `start`, require `start <= length` and then
   `count <= length - start`. A representation's logical size may be
   much larger than its physical buffers.
2. Establish that every count, conversion, stride, header, terminator,
   alignment gap and product fits its destination type before forming a
   pointer or allocating. Prefer `mesh_api_add_size` and `mesh_api_mul_size`
   or document the dominating bound. Check before narrowing to `size_t`.
   Preserve the operation's documented refusal status.
3. Charge or reserve under the active work model. Check extra live bytes
   against remaining capacity before requesting storage. A successful
   allocation and its accounting entry travel together. Free with the
   original owner, base address and physical byte count. A resource
   refusal and an allocator failure have different meanings.
4. Use the execution or context allocator. For a typed temporary assign
   `mesh_api_alloc_storage` to a fresh pointer and inspect its status.
   For a genuine `void *` slot, `mesh_api_alloc` is also available.
   Never cast a typed pointer's address to `void **`. An allocation of
   zero bytes can succeed with a null pointer. Skip dereferences, pointer
   arithmetic and library copies on absent storage.

## During construction

- Establish the active union member, ownership counters and a destructible
  state before any later failure. Keep initialized counts for partial
  arrays. A zeroed byte block alone does not establish every C object
  representation. Initialize typed fields before reading them.
- Ensure each region in a packed buffer starts at the alignment required
  by its element type. Use types compatible with the stored object. Use
  `memcpy` into an aligned local for byte-oriented exports. Only copy
  non-overlapping ranges with `memcpy`.
- Work with private results until validation and all fallible work,
  including accounting, succeed. Each retained object needs its own
  reference. Check reference increments for overflow. Release partially
  acquired references on every refusal.
- Bound automatic storage and recursion. Use checked, accounted workspaces
  for input-sized data. Count the combined call depth of nested searches,
  including operands. A heap budget cannot prevent stack exhaustion.
- No mutable context state may be accessed concurrently. Callback scopes,
  borrowed views and request storage must stay within their specified
  lifetimes. See [trust boundaries](trust-boundaries.md).

## Publication and cleanup

On success transfer exactly the references specified by the API. A plan
may return the same handle more than once. Each output position owns a
reference. On failure preserve caller result slots, unwind temporary
allocations and references, and close reservations in reverse order.
Diagnostics, high-water marks and consumed work may change. A context may
still be out of budget after cleanup. See [retry accounting](../guides/resource-budgets.md#what-a-failed-run-leaves-behind).

Use [verification](verification.md) when changing these paths. Report a
suspected vulnerability through the [private process](../../SECURITY.md).
