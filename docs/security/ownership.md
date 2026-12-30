# Allocation and ownership inventory

This table maps the common storage paths in a source checkout. For
application-level acquisition and release pairs, see [memory management](../guides/memory-management.md).
For the individual specialist owners, use the [specialist map](../development/coverage.md).

| Storage and source | Acquisition and lifetime | Release or rollback |
| --- | --- | --- |
| Context and optional v2 ledger, `src/api/context.c` | The configured allocator creates a header with the ledger inline for v2. Its callback table is copied. User data stays borrowed. | A failed creation frees partial state. Destruction refuses outstanding handles, then clears extensions, execution and header. |
| Execution, `src/core/core.c` | Standalone executions use the C allocator. The facade passes its own allocator. Base usage includes resident bytes and the applicable execution header charge. | Destroy only at base usage. V1 standalone header accounting preserves the historical prefix charge. |
| Legacy code, program and decoder, `src/core/core.c` | Each reference-counted code owns its aligned tail. Program inputs are borrowed. Node and argument arrays belong to one run. A decoder writes into staging storage. | Release intermediate codes at last use or unwind the schedule. Drop scratch and staging on both outcomes. Only copy a successful answer. |
| API handles, `src/api/value.c` and `native.c` | The context counts handles. A successful retain changes the reference count. A tuple owns a reference to each acquired child. Native payloads use at least one physical byte even when logically empty. | At the final reference, release children or legacy code, or run native cleanup and free backing storage. Then release the handle. |
| Numeric cells, `src/core/numeric.c` and `vector.c` | Small limbs are inline. A larger integer owns its heap capacity. Numeric vectors pack axis IDs before aligned cells. | Clear each owned cell, including partially built arrays. Copying a pointer is not an independent numeric copy. |
| Blobs, `src/api/blob.c` | One allocation holds the owner, allocation size and exported bytes. Text has an additional terminator. The public byte size excludes the header and terminator. | Release the original blob once with the originating context. A struct copy shares the same allocation. |
| Adapters and calls, `src/adapters/adapters.c` and `src/api/call.c` | Stack requests borrow input arrays through synchronous dispatch. Direct calls create a temporary graph and plan. | Release the graph and plan on exit. Publish the staged handle only on success. |
| Graphs and requests, `src/planner/graph.c` and `request.c` | Nodes own copied strings, attributes and lists. The graph owns its selected output indices. | Build replacements before discarding previous storage. Release each successfully copied request on rollback. |
| Compilation, `src/planner/` | The plan owns compiled nodes, copied requests, signatures, output indices, fusion records and retained conversion paths. Frontier states and conversion search buffers are temporary. | Release temporary search state on exit. Plan destruction drops retained inputs, conversion tails, signature axes, requests and arrays. |
| Execution, `src/planner/execute.c` | Inputs are borrowed. Intermediate, converted and staged output references have separate lifetimes. | Release temporaries and roll back acquired outputs on refusal. Each published slot owns a reference, including duplicates. |
| Registry, `src/registry/extension.c` and `catalogue.c` | Stable format and operation entries own copied IDs. Descriptions use a bounded scratch pass before blob creation. | Failed registration leaves the generation unchanged. A context frees operations before formats. Each description drops its scratch. |
| Extension callbacks, `src/registry/extension.c` | The scope owns a linked list of aligned scratch blocks. Run and validation share it. | Explicit release unlinks one matching allocation. Scope exit reclaims every remaining block even after failure. |

## Storage outside the heap budget

The planner walks graph nodes in order. Conversion search in
`src/planner/routes.c` can recurse across operands. Its depth per operand
is bounded by the smallest of the configured depth, the conversion count
and `MAX_CONVERSION_STEPS`. At most `MESH_API_INPUTS * MAX_CONVERSION_STEPS`
conversion frames and `MESH_API_INPUTS + 1` operand frames can overlap.
These are frame counts. Actual stack bytes depend on the compiler, build
settings and callbacks. Check specialist recursion separately when
choosing a worker stack size.

## Packed numeric storage

Vector and symbolic payloads place numeric cells after 64-bit words.
Check both the starting offset and the stride, including on targets
where a pointer is smaller than the required cell alignment. Some numeric
cleanup paths visit cleared cells before their first arithmetic operation.
They rely on all-zero pointer bytes representing null on supported targets.
Check this assumption before porting to a new ABI.

## Inspect a change

Run `python3 tools/check_layout.py --memory` at the source root to locate
allocation, construction, retention and release sites in the current C
implementation and private headers. Compare each changed path with its
owner above. Check the size bound and each exit between acquisition and
transfer. For module-specific payloads also inspect the destructor registered
by the module and its focused tests.

The report is a lexical index of named primitives. It can include definitions
and declarations. It cannot infer ownership through function pointers,
macros or arbitrary wrappers. Update the index and this inventory when
adding a new allocation mechanism. See [verification](verification.md).
